package org.windroid.arm.diagnostics

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Process
import androidx.core.content.FileProvider
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.windroid.arm.BuildConfig
import org.windroid.arm.iso.IsoStatus
import org.windroid.arm.nativecore.FullDeviceReport
import org.windroid.arm.nativecore.NativeBridge
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.TimeZone
import java.util.concurrent.TimeUnit

data class LogExportResult(
    val ok: Boolean,
    val fileName: String = "",
    val byteCount: Long = 0L,
    val message: String = "",
    val cachedFile: File? = null
)

/**
 * Exports native WinDroid C++20 logs, structured hardware/Vulkan/virtualization diagnostics,
 * and this app's own Android logcat entries (non-root, --pid=myPid) to a shareable/saveable file.
 * Runs asynchronously on Dispatchers.IO without interrupting downloads, UI, or graphics threads.
 */
object LogExportManager {

    private const val LOGS_DIR = "logs"
    private const val MAX_SAVED_LOGS = 5
    private const val MAX_LOGCAT_LINES = 1500
    private val URL_QUERY_REGEX = Regex("""(https?://[^\s?]+)\?[^\s"'<>]+""")

    fun redactSensitiveUrls(input: String): String =
        URL_QUERY_REGEX.replace(input) { match -> "${match.groupValues[1]}?[REDACTED]" }

    fun suggestedFileName(now: Date = Date()): String {
        val fmt = SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).apply {
            timeZone = TimeZone.getTimeZone("UTC")
        }
        return "windroid-arm-logcat-${fmt.format(now)}.txt"
    }

    fun formatDiagnosticReport(
        report: FullDeviceReport,
        avfSummary: String,
        vmStateLabel: String,
        graphicsStatus: String,
        isoStatus: IsoStatus,
        nativeLogs: String,
        appLogcat: String,
        preflight: org.windroid.arm.nativecore.BootPreflightReportSnapshot? = null,
        isoBootAnalysis: org.windroid.arm.nativecore.IsoBootAnalysisSnapshot? = null,
        gptValidation: org.windroid.arm.nativecore.GptValidationSnapshot? = null,
        appVersion: String = BuildConfig.VERSION_NAME,
        now: Date = Date()
    ): String {
        val isoFmt = SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.US).apply {
            timeZone = TimeZone.getTimeZone("UTC")
        }
        val hw = report.hardware
        val gpu = report.gpu
        val c = report.compatibility
        val perf = report.performance

        val sb = StringBuilder(8192)
        sb.appendLine("====================================================")
        sb.appendLine("WinDroid ARM Diagnostic & Logcat Export")
        sb.appendLine("Timestamp (UTC): ${isoFmt.format(now)}")
        sb.appendLine("App Version: $appVersion")
        sb.appendLine("====================================================")
        sb.appendLine()

        sb.appendLine("[DEVICE]")
        sb.appendLine("Manufacturer: ${hw.manufacturer}")
        sb.appendLine("Model: ${hw.model}")
        sb.appendLine("SoC: ${hw.socName} (${hw.chipsetVendor})")
        sb.appendLine("CPU Arch: ${hw.cpuArchitecture} | isArm64=${hw.isArm64} | cores=${hw.cpuCoreCount}")
        sb.appendLine("Android: ${hw.androidVersion} (API ${hw.apiLevel})")
        sb.appendLine("Kernel: ${hw.kernelVersion}")
        sb.appendLine("RAM: avail=${hw.availableRamBytes} / total=${hw.totalRamBytes}")
        sb.appendLine("Storage: avail=${hw.availableStorageBytes} / total=${hw.totalStorageBytes}")
        sb.appendLine("Hypervisor Nodes: /dev/kvm=${hw.hasDevKvm}(errno=${hw.devKvmErrno}) /dev/gunyah=${hw.hasDevGunyah}(errno=${hw.devGunyahErrno}) /dev/gzvm=${hw.hasDevGzvm}(errno=${hw.devGzvmErrno})")
        sb.appendLine("Hypervisor Props: version='${hw.hypervisorProperty}' vmSupported=${hw.hypervisorVmSupported}")
        sb.appendLine("AVF APEX=${hw.avfApexPresent} managePerm=${hw.avfManagePermission} customPerm=${hw.avfCustomVmPermission}")
        if (avfSummary.isNotBlank()) sb.appendLine("AVF Probe: $avfSummary")
        if (hw.limitations.isNotEmpty()) {
            sb.appendLine("Limitations:")
            hw.limitations.forEach { sb.appendLine("  - $it") }
        }
        sb.appendLine()

        sb.appendLine("[GPU & VULKAN (M0 HOST)]")
        sb.appendLine("Loaded=${gpu.vulkanLibraryLoaded} Supported=${gpu.vulkanSupported}")
        sb.appendLine("Device: ${gpu.deviceName} (${gpu.vendorName}) Type=${gpu.deviceType}")
        sb.appendLine("API: inst=${gpu.instanceApiVersion} dev=${gpu.deviceApiVersion} maxImage2D=${gpu.maxImageDimension2D}")
        sb.appendLine("ExtCount=${gpu.extensionCount} graphicsQueue=${gpu.hasGraphicsQueue} swapchain=${gpu.hasSwapchainExtension} androidSurface=${gpu.hasAndroidSurfaceExtension} AHB=${gpu.hasAhbExternalMemory}")
        if (gpu.errorDetail.isNotBlank()) sb.appendLine("ErrorDetail: ${gpu.errorDetail}")
        sb.appendLine("SurfaceStatus: $graphicsStatus")
        sb.appendLine()

        sb.appendLine("[COMPATIBILITY]")
        sb.appendLine("Profile: ${c.matchedFamily} (${c.matchedProfileId})")
        sb.appendLine("HostHardware=${c.hostHardwareStatus} HostGraphics=${c.hostGraphicsStatus} Virt=${c.virtualizationStatus}")
        sb.appendLine("WindowsBoot=${c.windowsBootStatus} GuestGpuAccel=${c.guestGpuAccelStatus}")
        sb.appendLine("RecommendedBackend=${c.recommendedBackend} VMState=$vmStateLabel")
        sb.appendLine("Summary: ${c.summary}")
        if (c.blockers.isNotEmpty()) {
            sb.appendLine("Blockers:")
            c.blockers.forEach { sb.appendLine("  - $it") }
        }
        sb.appendLine()

        if (preflight != null && preflight.gates.isNotEmpty()) {
            sb.appendLine("[WINDOWS 11 ARM64 BOOT PRE-FLIGHT]")
            sb.appendLine("Verdict: ${preflight.overallVerdict} (${preflight.passedCount}/${preflight.totalCount} PASS)")
            preflight.gates.forEach { g ->
                sb.appendLine("  [${g.status}] ${g.title}: ${g.evidence}")
                if (g.remediation.isNotBlank()) sb.appendLine("      Next: ${g.remediation}")
            }
            sb.appendLine()
        }

        if (isoBootAnalysis != null && isoBootAnalysis.error.isBlank()) {
            sb.appendLine("[ISO BOOT STRUCTURE (READ-ONLY, NO BYPASS)]")
            sb.appendLine("ElTorito=${isoBootAnalysis.hasElToritoBootRecord} CatalogValid=${isoBootAnalysis.bootCatalogValid} Uefi0xEF=${isoBootAnalysis.hasUefiBootEntry} UdfAVDP=${isoBootAnalysis.hasUdfAvdp}")
            sb.appendLine("BOOTAA64.EFI=${isoBootAnalysis.foundEfiBootAa64} PE32+=${isoBootAnalysis.pe32PlusValid} Machine=0x${isoBootAnalysis.peMachine.toString(16)} Subsystem=${isoBootAnalysis.peSubsystem} Signed=${isoBootAnalysis.hasAuthenticodeTable} (${isoBootAnalysis.authenticodeSizeBytes} bytes)")
            sb.appendLine("GenuineArm64UefiIso=${isoBootAnalysis.genuineArm64UefiIso} CanRunWithoutHypervisor=${isoBootAnalysis.canRunDirectlyWithoutHypervisor}")
            sb.appendLine("Summary: ${isoBootAnalysis.summary}")
            sb.appendLine()
        }

        if (gptValidation != null && gptValidation.summary.isNotBlank()) {
            sb.appendLine("[GPT VIRTUAL DISK VALIDATION]")
            sb.appendLine("AllChecksPassed=${gptValidation.allChecksPassed} Partitions=${gptValidation.partitionCount} GUID=${gptValidation.diskGuid}")
            sb.appendLine("MBR=${gptValidation.protectiveMbrValid} PrimaryHdr=${gptValidation.primaryHeaderValid} BackupHdr=${gptValidation.backupHeaderValid} MirrorSym=${gptValidation.headerMirrorSymmetric}")
            sb.appendLine("PrimaryCRC=${gptValidation.primaryEntriesCrcValid} BackupCRC=${gptValidation.backupEntriesCrcValid} ArraysMatch=${gptValidation.entryArraysMatch} NonOverlap=${gptValidation.partitionsNonOverlapping}")
            sb.appendLine("ESP=${gptValidation.hasEfiSystemPartition} MSR=${gptValidation.hasMsReservedPartition} BasicData=${gptValidation.hasBasicDataPartition}")
            sb.appendLine("Summary: ${gptValidation.summary}")
            gptValidation.errors.forEach { sb.appendLine("  - $it") }
            sb.appendLine()
        }

        sb.appendLine("[VIRTUALIZATION BACKENDS]")
        report.backends.forEach { b ->
            sb.appendLine("- ${b.name} [${b.type}]: ${b.availability} (${b.capabilityStatus})")
            sb.appendLine("    Reason: ${b.reason}")
            if (b.missingPrerequisites.isNotEmpty()) {
                sb.appendLine("    Missing: ${b.missingPrerequisites.joinToString("; ")}")
            }
        }
        sb.appendLine()

        sb.appendLine("[ISO STATUS]")
        sb.appendLine("State=${isoStatus.state} File=${isoStatus.fileName} Bytes=${isoStatus.downloadedBytes}/${isoStatus.totalBytes}")
        if (isoStatus.volumeId.isNotBlank()) sb.appendLine("Volume=${isoStatus.volumeId} Publisher=${isoStatus.publisherId}")
        if (isoStatus.sha256Hex.isNotBlank()) sb.appendLine("SHA256=${isoStatus.sha256Hex}")
        if (isoStatus.verifiedAtUtc.isNotBlank()) sb.appendLine("VerifiedAtUtc=${isoStatus.verifiedAtUtc}")
        sb.appendLine("Message: ${redactSensitiveUrls(isoStatus.message)}")
        sb.appendLine()

        sb.appendLine("[PERFORMANCE]")
        sb.appendLine("Thermal=${perf.thermalState} RecVcpu=${perf.recommendedVcpuCount} CapFps=${perf.targetFpsCap}")
        sb.appendLine("FramesPresented=${perf.framesPresented} Dropped=${perf.framesDropped} AvgMs=${perf.avgFrameTimeMs} P95Ms=${perf.p95FrameTimeMs} MeasuredFps=${perf.measuredFps}")
        sb.appendLine()

        sb.appendLine("[NATIVE C++20 RING BUFFER LOGS]")
        sb.appendLine(redactSensitiveUrls(nativeLogs).ifBlank { "(empty)" })
        sb.appendLine()

        sb.appendLine("[ANDROID LOGCAT (THIS APP PID ONLY — NON-ROOT)]")
        sb.appendLine(redactSensitiveUrls(appLogcat).ifBlank { "(no logcat lines captured)" })

        return sb.toString()
    }

    fun captureAppLogcat(): String {
        val pid = Process.myPid().toString()
        return try {
            val proc = ProcessBuilder("logcat", "-d", "-v", "threadtime", "-t", "500", "--pid=$pid")
                .redirectErrorStream(true)
                .start()
            val collector = StringBuilder()
            val readerThread = Thread {
                runCatching {
                    proc.inputStream.bufferedReader().useLines { seq ->
                        var count = 0
                        for (line in seq) {
                            if (count >= MAX_LOGCAT_LINES) break
                            collector.appendLine(line)
                            count++
                        }
                    }
                }
            }.apply { isDaemon = true; start() }
            val finished = proc.waitFor(3, TimeUnit.SECONDS)
            if (!finished) {
                proc.destroyForcibly()
            }
            readerThread.join(500)
            val text = collector.toString().trim()
            when {
                text.isNotEmpty() -> text
                !finished -> "(logcat still restricted/timed out on Android ${android.os.Build.VERSION.RELEASE}; native ring-buffer logs above are complete)"
                else -> "(no logcat lines emitted for PID $pid)"
            }
        } catch (t: Throwable) {
            "(logcat unavailable without root/permission: ${t.javaClass.simpleName}: ${t.message})"
        }
    }

    suspend fun buildAndCacheExport(
        context: Context,
        report: FullDeviceReport,
        avfSummary: String,
        vmStateLabel: String,
        graphicsStatus: String,
        isoStatus: IsoStatus,
        fallbackLogs: String,
        preflight: org.windroid.arm.nativecore.BootPreflightReportSnapshot? = null,
        isoBootAnalysis: org.windroid.arm.nativecore.IsoBootAnalysisSnapshot? = null,
        gptValidation: org.windroid.arm.nativecore.GptValidationSnapshot? = null
    ): LogExportResult = withContext(Dispatchers.IO) {
        try {
            val nativeLogs = if (NativeBridge.isLoaded) NativeBridge.nativeGetRecentLogs(500) else fallbackLogs
            val logcat = captureAppLogcat()
            val content = formatDiagnosticReport(
                report = report,
                avfSummary = avfSummary,
                vmStateLabel = vmStateLabel,
                graphicsStatus = graphicsStatus,
                isoStatus = isoStatus,
                nativeLogs = nativeLogs,
                appLogcat = logcat,
                preflight = preflight,
                isoBootAnalysis = isoBootAnalysis,
                gptValidation = gptValidation
            )
            val dir = File(context.filesDir, LOGS_DIR).apply { mkdirs() }
            rotateOldLogs(dir)
            val fileName = suggestedFileName()
            val outFile = File(dir, fileName)
            outFile.writeText(content, Charsets.UTF_8)
            LogExportResult(
                ok = true,
                fileName = fileName,
                byteCount = outFile.length(),
                message = "Saved diagnostic report ($fileName, ${outFile.length()} bytes).",
                cachedFile = outFile
            )
        } catch (t: Throwable) {
            LogExportResult(ok = false, message = "Log export failed: ${t.message}")
        }
    }

    suspend fun writeExportToUri(
        context: Context,
        targetUri: Uri,
        report: FullDeviceReport,
        avfSummary: String,
        vmStateLabel: String,
        graphicsStatus: String,
        isoStatus: IsoStatus,
        fallbackLogs: String,
        preflight: org.windroid.arm.nativecore.BootPreflightReportSnapshot? = null,
        isoBootAnalysis: org.windroid.arm.nativecore.IsoBootAnalysisSnapshot? = null,
        gptValidation: org.windroid.arm.nativecore.GptValidationSnapshot? = null
    ): LogExportResult = withContext(Dispatchers.IO) {
        val cached = buildAndCacheExport(context, report, avfSummary, vmStateLabel, graphicsStatus, isoStatus, fallbackLogs, preflight, isoBootAnalysis, gptValidation)
        if (!cached.ok || cached.cachedFile == null) return@withContext cached
        return@withContext try {
            context.contentResolver.openOutputStream(targetUri)?.use { out ->
                cached.cachedFile.inputStream().use { input -> input.copyTo(out) }
            } ?: return@withContext LogExportResult(ok = false, message = "Unable to open destination file stream.")
            cached.copy(message = "Exported ${cached.fileName} (${cached.byteCount} bytes).")
        } catch (t: Throwable) {
            LogExportResult(ok = false, message = "Failed saving log file: ${t.message}")
        }
    }

    fun createShareIntent(context: Context, file: File): Intent {
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", file)
        return Intent(Intent.ACTION_SEND).apply {
            type = "text/plain"
            putExtra(Intent.EXTRA_SUBJECT, "WinDroid ARM Diagnostic Log (${file.name})")
            putExtra(Intent.EXTRA_STREAM, uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
    }

    private fun rotateOldLogs(dir: File) {
        val files = dir.listFiles { f -> f.isFile && f.name.endsWith(".txt") }
            ?.sortedByDescending { it.lastModified() }
            ?: return
        if (files.size >= MAX_SAVED_LOGS) {
            files.drop(MAX_SAVED_LOGS - 1).forEach { it.delete() }
        }
    }
}
