package org.windroid.arm.iso

import android.content.Context
import android.net.Uri
import android.os.StatFs
import android.provider.OpenableColumns
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import org.windroid.arm.nativecore.NativeBridge
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.util.concurrent.atomic.AtomicBoolean

enum class IsoState {
    NONE,
    IMPORTING,
    DOWNLOADING,
    PAUSED,
    READY_UNVERIFIED,
    VERIFYING,
    VERIFIED_MATCH,
    VERIFICATION_MISMATCH,
    ERROR
}

data class IsoStatus(
    val state: IsoState = IsoState.NONE,
    val fileName: String = "",
    val filePath: String = "",
    val totalBytes: Long = 0L,
    val downloadedBytes: Long = 0L,
    val sha256Hex: String = "",
    val expectedSha256: String = "",
    val volumeId: String = "",
    val publisherId: String = "",
    val hasIso9660: Boolean = false,
    val hasUdf: Boolean = false,
    val verifiedAtUtc: String = "",
    val message: String = "No Windows 11 ARM64 ISO imported yet."
)

/**
 * Manages genuine Microsoft Windows 11 ARM64 ISO media:
 * - Official source page reference (never modified/unofficial images).
 * - Never auto-downloads multi-GB files without explicit user confirmation.
 * - Never fabricates Microsoft SHA-256 checksums; compares strictly against user-supplied authoritative hash.
 */
class WindowsIsoManager(private val context: Context) {
    private val isoDir: File by lazy {
        File(context.getExternalFilesDir(null) ?: context.filesDir, "iso").apply { mkdirs() }
    }
    private val stateStore: IsoDownloadStateStore by lazy { IsoDownloadStateStore(context) }
    private val pauseRequested = AtomicBoolean(false)

    fun isoDirectory(): File = isoDir

    fun detectExistingIso(
        saved: PersistedIsoDownload? = null,
        savedVerification: PersistedIsoVerification? = stateStore.loadVerification()
    ): IsoStatus {
        val existing = isoDir.listFiles()?.firstOrNull { it.extension.equals("iso", ignoreCase = true) && it.length() > 0 }
        val partial = isoDir.listFiles()?.firstOrNull { it.name.endsWith(".iso.part") && it.length() > 0 }
        return when {
            existing != null -> {
                if (savedVerification != null && savedVerification.matchesFile(existing.name, existing.length(), existing.lastModified())) {
                    val restoredState = when (savedVerification.stateName) {
                        IsoState.VERIFIED_MATCH.name -> IsoState.VERIFIED_MATCH
                        IsoState.VERIFICATION_MISMATCH.name -> IsoState.VERIFICATION_MISMATCH
                        else -> IsoState.READY_UNVERIFIED
                    }
                    IsoStatus(
                        state = restoredState,
                        fileName = existing.name,
                        filePath = existing.absolutePath,
                        totalBytes = existing.length(),
                        downloadedBytes = existing.length(),
                        sha256Hex = savedVerification.sha256Hex,
                        expectedSha256 = savedVerification.expectedSha256,
                        volumeId = savedVerification.volumeId,
                        publisherId = savedVerification.publisherId,
                        hasIso9660 = savedVerification.hasIso9660,
                        hasUdf = savedVerification.hasUdf,
                        verifiedAtUtc = savedVerification.verifiedAtUtc,
                        message = when (restoredState) {
                            IsoState.VERIFIED_MATCH -> "Restored verified ISO SHA-256 match (${savedVerification.verifiedAtUtc})."
                            IsoState.VERIFICATION_MISMATCH -> "WARNING: Persisted SHA-256 mismatch! Re-verify or re-download."
                            else -> "Restored computed SHA-256 (${savedVerification.verifiedAtUtc}). Enter Microsoft's hash to compare."
                        }
                    )
                } else {
                    IsoStatus(
                        state = IsoState.READY_UNVERIFIED,
                        fileName = existing.name,
                        filePath = existing.absolutePath,
                        totalBytes = existing.length(),
                        downloadedBytes = existing.length(),
                        message = "Existing ISO detected. Run Verify ISO to compute and save SHA-256."
                    )
                }
            }
            partial != null -> IsoStatus(
                state = IsoState.PAUSED,
                fileName = partial.name.removeSuffix(".part"),
                filePath = partial.absolutePath,
                totalBytes = if (saved?.fileName == partial.name.removeSuffix(".part")) saved.totalBytes else 0L,
                downloadedBytes = partial.length(),
                message = if (saved != null && saved.userConfirmed && saved.url.isNotBlank()) {
                    "Paused download found (${partial.length() / (1024 * 1024)} MB). Tap Resume Download to continue."
                } else {
                    "Partial ISO download found (${partial.length() / (1024 * 1024)} MB). Open official page to resume."
                }
            )
            else -> IsoStatus()
        }
    }

    fun hasEnoughStorageForIso(requiredBytes: Long = MIN_ISO_SPACE_BYTES): Boolean {
        val statFs = StatFs(isoDir.absolutePath)
        return statFs.availableBytes >= requiredBytes
    }

    fun availableStorageBytes(): Long = StatFs(isoDir.absolutePath).availableBytes

    suspend fun importFromUri(uri: Uri, onProgress: (Long, Long) -> Unit): IsoStatus = withContext(Dispatchers.IO) {
        if (!hasEnoughStorageForIso(MIN_IMPORT_FREE_BYTES)) {
            return@withContext IsoStatus(
                state = IsoState.ERROR,
                message = "Insufficient storage (need at least 6 GiB free to import Windows 11 ARM64 ISO)."
            )
        }
        val displayName = resolveDisplayName(uri)
        if (!displayName.lowercase().endsWith(".iso")) {
            return@withContext IsoStatus(
                state = IsoState.ERROR,
                message = "Selected file ($displayName) is not an .iso optical image."
            )
        }
        val safeName = displayName.replace(Regex("[^A-Za-z0-9._-]"), "_")
        val dest = File(isoDir, safeName)
        val tmp = File(isoDir, "$safeName.part")
        var expectedSize = 0L
        context.contentResolver.query(uri, arrayOf(OpenableColumns.SIZE), null, null, null)?.use { c ->
            if (c.moveToFirst() && !c.isNull(0)) expectedSize = c.getLong(0)
        }
        try {
            var copied = 0L
            context.contentResolver.openInputStream(uri)?.use { input ->
                FileOutputStream(tmp).use { output ->
                    val buf = ByteArray(1024 * 1024)
                    while (true) {
                        val n = input.read(buf)
                        if (n <= 0) break
                        output.write(buf, 0, n)
                        copied += n
                        onProgress(copied, expectedSize)
                    }
                }
            } ?: return@withContext IsoStatus(state = IsoState.ERROR, message = "Could not open selected ISO stream.")

            if (dest.exists()) dest.delete()
            if (!tmp.renameTo(dest)) {
                return@withContext IsoStatus(state = IsoState.ERROR, message = "Failed finalizing imported ISO file.")
            }
            IsoStatus(
                state = IsoState.READY_UNVERIFIED,
                fileName = dest.name,
                filePath = dest.absolutePath,
                totalBytes = dest.length(),
                downloadedBytes = dest.length(),
                message = "Imported $safeName. Run Verify ISO before use."
            )
        } catch (t: Throwable) {
            tmp.delete()
            IsoStatus(state = IsoState.ERROR, message = "ISO import failed: ${t.message}")
        }
    }

    /**
     * Resumable HTTPS downloader for a user-confirmed official Microsoft direct ISO URL.
     * Note: Microsoft's download page generates time-limited HTTPS links after interactive selection.
     */
    suspend fun downloadConfirmedIso(
        directHttpsUrl: String,
        targetFileName: String = "Win11_ARM64_Official.iso",
        userConfirmedLargeDownload: Boolean,
        onProgress: (Long, Long) -> Unit
    ): IsoStatus = withContext(Dispatchers.IO) {
        if (!userConfirmedLargeDownload) {
            return@withContext IsoStatus(
                state = IsoState.ERROR,
                message = "Explicit user confirmation is required before downloading multi-GB ISO media."
            )
        }
        if (!OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl(directHttpsUrl)) {
            return@withContext IsoStatus(
                state = IsoState.ERROR,
                message = "Blocked non-Microsoft download host. WinDroid ARM allows only official Microsoft HTTPS sources."
            )
        }
        if (!hasEnoughStorageForIso(MIN_ISO_SPACE_BYTES)) {
            return@withContext IsoStatus(
                state = IsoState.ERROR,
                message = "Insufficient storage (need at least 8 GiB free before downloading Windows 11 ARM64 ISO)."
            )
        }

        pauseRequested.set(false)
        val safeName = targetFileName.replace(Regex("[^A-Za-z0-9._-]"), "_")
        val partFile = File(isoDir, "$safeName.part")
        val finalFile = File(isoDir, safeName)
        var existingBytes = if (partFile.exists()) partFile.length() else 0L

        val parsed = URL(directHttpsUrl)
        var conn: HttpURLConnection? = null
        try {
            conn = (parsed.openConnection() as HttpURLConnection).apply {
                instanceFollowRedirects = true
                connectTimeout = 20_000
                readTimeout = 30_000
                if (existingBytes > 0L) {
                    setRequestProperty("Range", "bytes=$existingBytes-")
                }
            }
            val code = conn.responseCode
            if (code == 416) {
                existingBytes = 0L
                partFile.delete()
                return@withContext IsoStatus(state = IsoState.ERROR, message = "Range mismatch; retry download from start.")
            }
            if (code !in 200..299) {
                return@withContext IsoStatus(
                    state = IsoState.ERROR,
                    message = "Microsoft server returned HTTP $code. Official links expire after 24 hours."
                )
            }
            val isResume = (code == HttpURLConnection.HTTP_PARTIAL && existingBytes > 0L)
            if (!isResume) existingBytes = 0L
            val contentLength = conn.contentLengthLong.coerceAtLeast(0L)
            val totalExpected = if (contentLength > 0L) existingBytes + contentLength else 0L

            var downloaded = existingBytes
            conn.inputStream.use { input ->
                FileOutputStream(partFile, isResume).use { output ->
                    val buf = ByteArray(256 * 1024)
                    while (!pauseRequested.get()) {
                        val n = input.read(buf)
                        if (n <= 0) break
                        output.write(buf, 0, n)
                        downloaded += n
                        onProgress(downloaded, totalExpected)
                    }
                }
            }

            if (pauseRequested.get()) {
                return@withContext IsoStatus(
                    state = IsoState.PAUSED,
                    fileName = safeName,
                    filePath = partFile.absolutePath,
                    totalBytes = totalExpected,
                    downloadedBytes = downloaded,
                    message = "Download paused at ${downloaded / (1024 * 1024)} MB."
                )
            }
            if (finalFile.exists()) finalFile.delete()
            if (!partFile.renameTo(finalFile)) {
                return@withContext IsoStatus(state = IsoState.ERROR, message = "Failed finalizing ISO file.")
            }
            IsoStatus(
                state = IsoState.READY_UNVERIFIED,
                fileName = safeName,
                filePath = finalFile.absolutePath,
                totalBytes = finalFile.length(),
                downloadedBytes = finalFile.length(),
                message = "Download complete. Verify SHA-256 against Microsoft's published hash."
            )
        } catch (t: Throwable) {
            IsoStatus(
                state = IsoState.PAUSED,
                fileName = safeName,
                filePath = partFile.absolutePath,
                downloadedBytes = if (partFile.exists()) partFile.length() else 0L,
                message = "Download interrupted (${t.message}). You can resume."
            )
        } finally {
            conn?.disconnect()
        }
    }

    fun requestPause() {
        pauseRequested.set(true)
    }

    suspend fun verifyIso(
        filePath: String,
        expectedSha256: String,
        onProgress: (Long, Long) -> Unit = { _, _ -> }
    ): IsoStatus = withContext(Dispatchers.IO) {
        val file = File(filePath)
        if (!file.exists() || file.length() == 0L) {
            return@withContext IsoStatus(state = IsoState.ERROR, message = "ISO file not found: $filePath")
        }

        val normalizedExpected = expectedSha256.trim().lowercase()
        if (normalizedExpected.isNotEmpty() && !SHA256_HEX_REGEX.matches(normalizedExpected)) {
            return@withContext IsoStatus(
                state = IsoState.ERROR,
                fileName = file.name,
                filePath = file.absolutePath,
                totalBytes = file.length(),
                downloadedBytes = file.length(),
                message = "Expected SHA-256 must be exactly 64 hexadecimal characters (0-9, a-f)."
            )
        }

        var volumeId = ""
        var publisherId = ""
        var hasIso9660 = false
        var hasUdf = false

        // Fast ISO-9660/UDF metadata probe without blocking on SHA-256 inside JNI.
        if (NativeBridge.isLoaded) {
            val raw = NativeBridge.nativeInspectIso(file.absolutePath, false)
            val obj = runCatching { JSONObject(raw) }.getOrNull()
            if (obj != null && !obj.has("error")) {
                volumeId = obj.optString("volumeId")
                publisherId = obj.optString("publisherId")
                hasIso9660 = obj.optBoolean("hasIso9660Signature")
                hasUdf = obj.optBoolean("hasUdfSignature")
            }
        }

        // Stream SHA-256 in Kotlin so large 8+ GiB ISOs report live progress continuously.
        val shaHex = computeJvmSha256(file, onProgress)
        val nowUtc = java.text.SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", java.util.Locale.US).apply {
            timeZone = java.util.TimeZone.getTimeZone("UTC")
        }.format(java.util.Date())

        val (state, msg) = when {
            normalizedExpected.isEmpty() ->
                IsoState.READY_UNVERIFIED to "SHA-256 saved ($nowUtc). Enter Microsoft's published hash to verify integrity."
            shaHex.equals(normalizedExpected, ignoreCase = true) ->
                IsoState.VERIFIED_MATCH to "SHA-256 matches the provided authoritative checksum (saved $nowUtc)."
            else ->
                IsoState.VERIFICATION_MISMATCH to "SHA-256 mismatch! Do not use this ISO."
        }

        stateStore.saveVerification(
            PersistedIsoVerification(
                fileName = file.name,
                fileSizeBytes = file.length(),
                fileLastModifiedMs = file.lastModified(),
                sha256Hex = shaHex,
                expectedSha256 = normalizedExpected,
                stateName = state.name,
                volumeId = volumeId,
                publisherId = publisherId,
                hasIso9660 = hasIso9660,
                hasUdf = hasUdf,
                verifiedAtUtc = nowUtc
            )
        )

        IsoStatus(
            state = state,
            fileName = file.name,
            filePath = file.absolutePath,
            totalBytes = file.length(),
            downloadedBytes = file.length(),
            sha256Hex = shaHex,
            expectedSha256 = normalizedExpected,
            volumeId = volumeId,
            publisherId = publisherId,
            hasIso9660 = hasIso9660,
            hasUdf = hasUdf,
            verifiedAtUtc = nowUtc,
            message = msg
        )
    }

    fun deleteIso(filePath: String): Boolean = runCatching {
        val f = File(filePath)
        val ok = if (f.canonicalPath.startsWith(isoDir.canonicalPath)) f.delete() else false
        if (ok) stateStore.clearVerification()
        ok
    }.getOrDefault(false)

    private fun computeJvmSha256(file: File, onProgress: (Long, Long) -> Unit): String {
        val total = file.length()
        val md = MessageDigest.getInstance("SHA-256")
        var done = 0L
        var lastReport = 0L
        val reportInterval = 64L * 1024L * 1024L
        FileInputStream(file).use { fis ->
            val buf = ByteArray(2 * 1024 * 1024)
            while (true) {
                val n = fis.read(buf)
                if (n <= 0) break
                md.update(buf, 0, n)
                done += n
                if (done - lastReport >= reportInterval || done == total) {
                    lastReport = done
                    onProgress(done, total)
                }
            }
        }
        return md.digest().joinToString("") { "%02x".format(it) }
    }

    private fun resolveDisplayName(uri: Uri): String {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) return c.getString(0) ?: "imported.iso"
        }
        return uri.lastPathSegment?.substringAfterLast('/') ?: "imported.iso"
    }

    companion object {
        const val OFFICIAL_MICROSOFT_DOWNLOAD_PAGE = "https://www.microsoft.com/software-download/windows11arm64"
        const val MIN_ISO_SPACE_BYTES = 8L * 1024L * 1024L * 1024L
        const val MIN_IMPORT_FREE_BYTES = 6L * 1024L * 1024L * 1024L
        private val SHA256_HEX_REGEX = Regex("^[0-9a-f]{64}$")
        fun isValidSha256Hex(value: String): Boolean = SHA256_HEX_REGEX.matches(value.trim().lowercase())
    }
}
