package org.windroid.arm.iso

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import org.windroid.arm.MainActivity
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Foreground dataSync service that downloads a user-confirmed official Microsoft Windows 11 ARM64
 * ISO in the background with HTTP Range resume, bounded backoff retries on transient network drops,
 * live notification controls (Pause / Cancel), and automatic post-download ISO-9660 + SHA-256 check.
 */
class IsoDownloadService : Service() {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private var downloadJob: Job? = null
    private val pauseRequested = AtomicBoolean(false)
    private val cancelRequested = AtomicBoolean(false)

    private lateinit var store: IsoDownloadStateStore
    private lateinit var isoManager: WindowsIsoManager
    private lateinit var notificationManager: NotificationManager

    override fun onCreate() {
        super.onCreate()
        store = IsoDownloadStateStore(this)
        isoManager = WindowsIsoManager(this)
        notificationManager = getSystemService(NotificationManager::class.java)
        ensureChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_PAUSE -> {
                pauseRequested.set(true)
                return START_NOT_STICKY
            }
            ACTION_CANCEL -> {
                cancelRequested.set(true)
                pauseRequested.set(true)
                return START_NOT_STICKY
            }
            ACTION_RESUME -> {
                val saved = store.load()
                if (saved != null && saved.userConfirmed && saved.url.isNotBlank()) {
                    startTransfer(saved.url, saved.fileName, userConfirmed = true)
                } else {
                    _statusFlow.value = IsoStatus(
                        state = IsoState.ERROR,
                        message = "No confirmed official download link saved. Open Microsoft download page to get a fresh link."
                    )
                    stopSelf()
                }
            }
            ACTION_START -> {
                val url = intent.getStringExtra(EXTRA_URL).orEmpty()
                val fileName = intent.getStringExtra(EXTRA_FILE_NAME)
                    ?: OfficialMicrosoftDownloadPolicy.extractSafeIsoFileName(url, null)
                val confirmed = intent.getBooleanExtra(EXTRA_CONFIRMED, false)
                startTransfer(url, fileName, confirmed)
            }
        }
        return START_NOT_STICKY
    }

    override fun onTimeout(startId: Int, fgsType: Int) {
        // Android 15 dataSync foreground service timeout: pause cleanly and preserve .part file.
        pauseRequested.set(true)
    }

    override fun onDestroy() {
        pauseRequested.set(true)
        scope.cancel()
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun startTransfer(rawUrl: String, requestedName: String, userConfirmed: Boolean) {
        if (downloadJob?.isActive == true) return

        if (!userConfirmed) {
            _statusFlow.value = IsoStatus(
                state = IsoState.ERROR,
                message = "Explicit user confirmation is required before starting a multi-GB ISO download."
            )
            stopSelf()
            return
        }
        if (!OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl(rawUrl)) {
            _statusFlow.value = IsoStatus(
                state = IsoState.ERROR,
                message = "Blocked non-Microsoft URL. Only official Microsoft HTTPS links are allowed."
            )
            stopSelf()
            return
        }
        if (!isoManager.hasEnoughStorageForIso(WindowsIsoManager.MIN_ISO_SPACE_BYTES)) {
            _statusFlow.value = IsoStatus(
                state = IsoState.ERROR,
                message = "Insufficient storage (need at least 8 GiB free before downloading Windows 11 ARM64 ISO)."
            )
            stopSelf()
            return
        }

        val safeName = OfficialMicrosoftDownloadPolicy.extractSafeIsoFileName(rawUrl, requestedName)
        pauseRequested.set(false)
        cancelRequested.set(false)

        val initialNotif = buildNotification("Preparing official ISO download…", safeName, 0, true)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(NOTIF_ID, initialNotif, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC)
        } else {
            startForeground(NOTIF_ID, initialNotif)
        }

        downloadJob = scope.launch {
            runResumableDownload(rawUrl, safeName)
            stopForeground(STOP_FOREGROUND_DETACH)
            stopSelf()
        }
    }

    private suspend fun runResumableDownload(rawUrl: String, safeName: String, redirectDepth: Int = 0) {
        if (redirectDepth > MAX_REDIRECTS) {
            _statusFlow.value = IsoStatus(
                state = IsoState.ERROR,
                fileName = safeName,
                message = "Too many redirects (>$MAX_REDIRECTS); aborted."
            )
            updateNotification("Download failed", "Too many redirects", 0, false, ongoing = false)
            return
        }
        val isoDir = isoManager.isoDirectory()
        val partFile = File(isoDir, "$safeName.part")
        val finalFile = File(isoDir, safeName)
        val saved = store.load()
        var currentEtag = if (saved?.fileName == safeName) saved.etag else ""
        var totalExpected = if (saved?.fileName == safeName) saved.totalBytes else 0L

        var attempt = 0
        while (attempt < MAX_TRANSIENT_RETRIES && !pauseRequested.get()) {
            var existingBytes = if (partFile.exists()) partFile.length() else 0L
            store.save(
                PersistedIsoDownload(
                    url = rawUrl,
                    fileName = safeName,
                    filePath = partFile.absolutePath,
                    totalBytes = totalExpected,
                    downloadedBytes = existingBytes,
                    etag = currentEtag,
                    userConfirmed = true
                )
            )

            var conn: HttpURLConnection? = null
            try {
                val parsed = URL(rawUrl)
                if (!OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl(parsed.toString())) {
                    _statusFlow.value = IsoStatus(
                        state = IsoState.ERROR,
                        fileName = safeName,
                        message = "Redirected to non-Microsoft host; aborted for security."
                    )
                    updateNotification("Download blocked", "Non-Microsoft host detected", 0, false, ongoing = false)
                    return
                }

                conn = (parsed.openConnection() as HttpURLConnection).apply {
                    instanceFollowRedirects = false // Validate every redirect host manually.
                    connectTimeout = 20_000
                    readTimeout = 30_000
                    setRequestProperty("User-Agent", "WinDroidARM/0.1")
                    if (existingBytes > 0L) {
                        setRequestProperty("Range", "bytes=$existingBytes-")
                        if (currentEtag.isNotBlank()) {
                            setRequestProperty("If-Range", currentEtag)
                        }
                    }
                }

                val code = conn.responseCode
                if (code in 301..308) {
                    val loc = conn.getHeaderField("Location").orEmpty()
                    val resolved = runCatching { URL(parsed, loc).toString() }.getOrDefault("")
                    if (resolved.isBlank() || !OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl(resolved)) {
                        _statusFlow.value = IsoStatus(
                            state = IsoState.ERROR,
                            fileName = safeName,
                            message = "Blocked redirect to non-Microsoft host."
                        )
                        updateNotification("Download blocked", "Unsafe redirect rejected", 0, false, ongoing = false)
                        return
                    }
                    conn.disconnect()
                    return runResumableDownload(resolved, safeName, redirectDepth + 1)
                }

                if (code == HttpURLConnection.HTTP_FORBIDDEN || code == 410) {
                    _statusFlow.value = IsoStatus(
                        state = IsoState.PAUSED,
                        fileName = safeName,
                        filePath = partFile.absolutePath,
                        totalBytes = totalExpected,
                        downloadedBytes = existingBytes,
                        message = "Microsoft download link expired (HTTP $code). Open the official page again to refresh the link and resume."
                    )
                    updateNotification("Link expired", "Re-open official Microsoft page to resume", 0, false, ongoing = false)
                    return
                }

                if (code == 416) {
                    // Range invalid — restart cleanly only if remote size disagrees.
                    partFile.delete()
                    existingBytes = 0L
                    currentEtag = ""
                    attempt++
                    delay(1000L)
                    continue
                }

                if (code !in 200..299) {
                    throw IllegalStateException("HTTP $code")
                }

                val isResume = (code == HttpURLConnection.HTTP_PARTIAL && existingBytes > 0L)
                if (!isResume) {
                    existingBytes = 0L
                }
                val newEtag = conn.getHeaderField("ETag").orEmpty()
                if (newEtag.isNotBlank()) currentEtag = newEtag
                val contentLen = conn.contentLengthLong.coerceAtLeast(0L)
                totalExpected = when {
                    isResume && contentLen > 0L -> existingBytes + contentLen
                    !isResume && contentLen > 0L -> contentLen
                    else -> totalExpected
                }

                var downloaded = existingBytes
                var lastUpdateMs = 0L
                val startMs = System.currentTimeMillis()
                val startBytes = downloaded

                conn.inputStream.use { input ->
                    FileOutputStream(partFile, isResume).use { output ->
                        val buf = ByteArray(256 * 1024)
                        while (!pauseRequested.get()) {
                            val read = input.read(buf)
                            if (read <= 0) break
                            output.write(buf, 0, read)
                            downloaded += read

                            val now = System.currentTimeMillis()
                            if (now - lastUpdateMs >= 400L) {
                                lastUpdateMs = now
                                val elapsedSec = ((now - startMs) / 1000.0).coerceAtLeast(0.1)
                                val speedMb = ((downloaded - startBytes) / (1024.0 * 1024.0)) / elapsedSec
                                val pct = if (totalExpected > 0L) ((downloaded * 100L) / totalExpected).toInt().coerceIn(0, 100) else 0
                                val msg = buildString {
                                    append("Downloading: ${downloaded / (1024L * 1024L)} MB")
                                    if (totalExpected > 0L) append(" / ${totalExpected / (1024L * 1024L)} MB ($pct%)")
                                    append(" • %.1f MB/s".format(speedMb))
                                }
                                _statusFlow.value = IsoStatus(
                                    state = IsoState.DOWNLOADING,
                                    fileName = safeName,
                                    filePath = partFile.absolutePath,
                                    totalBytes = totalExpected,
                                    downloadedBytes = downloaded,
                                    message = msg
                                )
                                store.save(
                                    PersistedIsoDownload(
                                        url = rawUrl,
                                        fileName = safeName,
                                        filePath = partFile.absolutePath,
                                        totalBytes = totalExpected,
                                        downloadedBytes = downloaded,
                                        etag = currentEtag,
                                        userConfirmed = true
                                    )
                                )
                                updateNotification(
                                    if (totalExpected > 0L) "Downloading Windows 11 ISO ($pct%)" else "Downloading Windows 11 ISO",
                                    msg,
                                    pct,
                                    indeterminate = totalExpected <= 0L
                                )
                            }
                        }
                    }
                }

                if (cancelRequested.get()) {
                    partFile.delete()
                    store.clear()
                    _statusFlow.value = IsoStatus(
                        state = IsoState.NONE,
                        message = "Download cancelled and partial file removed."
                    )
                    notificationManager.cancel(NOTIF_ID)
                    return
                }

                if (pauseRequested.get()) {
                    store.save(
                        PersistedIsoDownload(
                            url = rawUrl,
                            fileName = safeName,
                            filePath = partFile.absolutePath,
                            totalBytes = totalExpected,
                            downloadedBytes = downloaded,
                            etag = currentEtag,
                            userConfirmed = true
                        )
                    )
                    val pct = if (totalExpected > 0L) ((downloaded * 100L) / totalExpected).toInt().coerceIn(0, 100) else 0
                    _statusFlow.value = IsoStatus(
                        state = IsoState.PAUSED,
                        fileName = safeName,
                        filePath = partFile.absolutePath,
                        totalBytes = totalExpected,
                        downloadedBytes = downloaded,
                        message = "Paused at ${downloaded / (1024L * 1024L)} MB. Tap Resume to continue."
                    )
                    updateNotification("Download paused", "${downloaded / (1024L * 1024L)} MB saved", pct, false, ongoing = false)
                    return
                }

                if (totalExpected > 0L && downloaded < totalExpected) {
                    throw IllegalStateException("Connection ended early ($downloaded / $totalExpected bytes)")
                }

                if (finalFile.exists()) finalFile.delete()
                if (!partFile.renameTo(finalFile)) {
                    _statusFlow.value = IsoStatus(state = IsoState.ERROR, message = "Failed finalizing ISO file.")
                    return
                }
                store.clear()

                // Automatically inspect ISO-9660/UDF headers and compute SHA-256 via C++20 IsoVerifier.
                _statusFlow.value = IsoStatus(
                    state = IsoState.VERIFYING,
                    fileName = safeName,
                    filePath = finalFile.absolutePath,
                    totalBytes = finalFile.length(),
                    downloadedBytes = finalFile.length(),
                    message = "Download complete! Automatically inspecting ISO headers and computing SHA-256…"
                )
                updateNotification("Verifying downloaded ISO…", safeName, 100, indeterminate = true)

                val verified = isoManager.verifyIso(finalFile.absolutePath, expectedSha256 = "")
                _statusFlow.value = verified
                updateNotification(
                    "ISO ready",
                    "SHA-256 computed. Compare against Microsoft's published hash before use.",
                    100,
                    indeterminate = false,
                    ongoing = false
                )
                return
            } catch (t: Throwable) {
                attempt++
                if (pauseRequested.get()) return
                if (attempt >= MAX_TRANSIENT_RETRIES) {
                    val savedBytes = if (partFile.exists()) partFile.length() else 0L
                    _statusFlow.value = IsoStatus(
                        state = IsoState.PAUSED,
                        fileName = safeName,
                        filePath = partFile.absolutePath,
                        totalBytes = totalExpected,
                        downloadedBytes = savedBytes,
                        message = "Download paused after $attempt retries (${t.message}). Saved ${savedBytes / (1024L * 1024L)} MB — tap Resume to continue."
                    )
                    updateNotification("Download interrupted", "Tap Resume in WinDroid ARM", 0, false, ongoing = false)
                    return
                }
                val backoffMs = (1500L shl (attempt - 1)).coerceAtMost(12_000L)
                _statusFlow.value = IsoStatus(
                    state = IsoState.DOWNLOADING,
                    fileName = safeName,
                    filePath = partFile.absolutePath,
                    totalBytes = totalExpected,
                    downloadedBytes = if (partFile.exists()) partFile.length() else 0L,
                    message = "Network hiccup (${t.message}). Auto-retrying ($attempt/$MAX_TRANSIENT_RETRIES) in ${backoffMs / 1000}s…"
                )
                delay(backoffMs)
            } finally {
                conn?.disconnect()
            }
        }
    }

    private fun ensureChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val ch = NotificationChannel(
                CHANNEL_ID,
                "Official ISO Downloads",
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = "Shows progress for user-confirmed official Windows 11 ARM64 ISO downloads."
            }
            notificationManager.createNotificationChannel(ch)
        }
    }

    private fun buildNotification(
        title: String,
        content: String,
        progress: Int,
        indeterminate: Boolean,
        ongoing: Boolean = true
    ): Notification {
        val openIntent = PendingIntent.getActivity(
            this,
            0,
            Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        val pauseIntent = PendingIntent.getService(
            this,
            1,
            Intent(this, IsoDownloadService::class.java).setAction(ACTION_PAUSE),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        val cancelIntent = PendingIntent.getService(
            this,
            2,
            Intent(this, IsoDownloadService::class.java).setAction(ACTION_CANCEL),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )

        val builder = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            Notification.Builder(this, CHANNEL_ID)
        } else {
            @Suppress("DEPRECATION")
            Notification.Builder(this)
        }

        builder
            .setContentTitle(title)
            .setContentText(content)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentIntent(openIntent)
            .setOngoing(ongoing)
            .setOnlyAlertOnce(true)

        if (ongoing) {
            builder.setProgress(100, progress, indeterminate)
            builder.addAction(Notification.Action.Builder(null, "Pause", pauseIntent).build())
            builder.addAction(Notification.Action.Builder(null, "Cancel", cancelIntent).build())
        }
        return builder.build()
    }

    private fun updateNotification(
        title: String,
        content: String,
        progress: Int,
        indeterminate: Boolean,
        ongoing: Boolean = true
    ) {
        notificationManager.notify(NOTIF_ID, buildNotification(title, content, progress, indeterminate, ongoing))
    }

    companion object {
        const val ACTION_START = "org.windroid.arm.iso.START"
        const val ACTION_PAUSE = "org.windroid.arm.iso.PAUSE"
        const val ACTION_RESUME = "org.windroid.arm.iso.RESUME"
        const val ACTION_CANCEL = "org.windroid.arm.iso.CANCEL"
        const val EXTRA_URL = "extra_url"
        const val EXTRA_FILE_NAME = "extra_file_name"
        const val EXTRA_CONFIRMED = "extra_confirmed"

        private const val CHANNEL_ID = "windroid_iso_downloads"
        private const val NOTIF_ID = 2001
        private const val MAX_TRANSIENT_RETRIES = 4
        private const val MAX_REDIRECTS = 5

        private val _statusFlow = MutableStateFlow<IsoStatus?>(null)
        val statusFlow: StateFlow<IsoStatus?> = _statusFlow.asStateFlow()
    }
}
