package org.windroid.arm.ui

import android.app.Application
import android.content.Intent
import android.net.ConnectivityManager
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import androidx.core.content.ContextCompat
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.filterNotNull
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import org.windroid.arm.device.DeviceInfoCollector
import org.windroid.arm.diagnostics.LogExportManager
import org.windroid.arm.iso.IsoDownloadService
import org.windroid.arm.iso.IsoDownloadStateStore
import org.windroid.arm.iso.IsoState
import org.windroid.arm.iso.IsoStatus
import org.windroid.arm.iso.OfficialMicrosoftDownloadPolicy
import org.windroid.arm.iso.WindowsIsoManager
import org.windroid.arm.nativecore.BootPreflightReportSnapshot
import org.windroid.arm.nativecore.CatalogEntrySnapshot
import org.windroid.arm.nativecore.CompatProfileEntry
import org.windroid.arm.nativecore.FullDeviceReport
import org.windroid.arm.nativecore.GptValidationSnapshot
import org.windroid.arm.nativecore.IsoBootAnalysisSnapshot
import org.windroid.arm.nativecore.NativeBridge
import org.windroid.arm.nativecore.NativeJsonParser
import org.windroid.arm.nativecore.UefiFirmwareSnapshot
import org.windroid.arm.nativecore.VirtualDiskSnapshot
import org.windroid.arm.nativecore.VmConfiguration
import org.windroid.arm.nativecore.VmmCapabilitySnapshot
import org.windroid.arm.vm.AvfRuntimeProbe
import org.windroid.arm.vm.VmController
import org.windroid.arm.vm.VmWorkspaceManager

data class MainUiState(
    val isScanning: Boolean = false,
    val isExportingLogs: Boolean = false,
    val isPreparingAsset: Boolean = false,
    val lastExportMessage: String = "",
    val nativeLoaded: Boolean = NativeBridge.isLoaded,
    val report: FullDeviceReport = FullDeviceReport(),
    val compatProfiles: List<CompatProfileEntry> = emptyList(),
    val uefiCatalog: List<CatalogEntrySnapshot> = emptyList(),
    val tpmCatalog: List<CatalogEntrySnapshot> = emptyList(),
    val vmmCapabilities: List<VmmCapabilitySnapshot> = emptyList(),
    val isoStatus: IsoStatus = IsoStatus(),
    val isoBootAnalysis: IsoBootAnalysisSnapshot? = null,
    val virtualDisk: VirtualDiskSnapshot? = null,
    val gptValidation: GptValidationSnapshot? = null,
    val uefiCode: UefiFirmwareSnapshot? = null,
    val uefiVars: UefiFirmwareSnapshot? = null,
    val swtpmSocketPath: String = "",
    val bootPreflight: BootPreflightReportSnapshot = BootPreflightReportSnapshot(),
    val showLaunchSpecDialog: Boolean = false,
    val showCatalogDialog: Boolean = false,
    val canResumeSavedDownload: Boolean = false,
    val isMeteredNetwork: Boolean = false,
    val availableIsoStorageBytes: Long = 0L,
    val pendingInterceptedIso: InterceptedIsoDownload? = null,
    val showOfficialBrowser: Boolean = false,
    val vmConfig: VmConfiguration = VmConfiguration(),
    val vmStateLabel: String = "UNAVAILABLE",
    val graphicsStatus: String = "M0 Vulkan surface detached",
    val showSurfacePreview: Boolean = false,
    val showDownloadDialog: Boolean = false,
    val showVerifyDialog: Boolean = false,
    val showConfigDialog: Boolean = false,
    val showProfilesDialog: Boolean = false,
    val logsText: String = "",
    val statusBanner: String = "",
    val avfProbeSummary: String = ""
)

class MainViewModel(application: Application) : AndroidViewModel(application) {
    private val collector = DeviceInfoCollector(application)
    private val isoManager = WindowsIsoManager(application)
    private val downloadStore = IsoDownloadStateStore(application)
    private val workspace = VmWorkspaceManager(application)

    private val _uiState = MutableStateFlow(MainUiState())
    val uiState: StateFlow<MainUiState> = _uiState.asStateFlow()

    init {
        val savedDownload = downloadStore.load()
        val existingIso = isoManager.detectExistingIso(savedDownload)
        val existingDisk = workspace.findExistingDisk()
        val existingCode = workspace.findExistingUefiCode()
        val existingVars = workspace.findExistingUefiVars()
        _uiState.update {
            it.copy(
                isoStatus = existingIso,
                virtualDisk = existingDisk,
                uefiCode = existingCode,
                uefiVars = existingVars,
                canResumeSavedDownload = savedDownload != null && savedDownload.userConfirmed && savedDownload.url.isNotBlank() && existingIso.state == IsoState.PAUSED,
                availableIsoStorageBytes = isoManager.availableStorageBytes(),
                isMeteredNetwork = isActiveNetworkMetered(),
                vmConfig = it.vmConfig.copy(isoPath = if (existingIso.state != IsoState.PAUSED) existingIso.filePath else ""),
                statusBanner = if (NativeBridge.isLoaded) {
                    "Ready. Native C++20 core loaded."
                } else {
                    "Native library failed to load: ${NativeBridge.loadError}"
                }
            )
        }
        observeDownloadService()
        scanDevice()
    }

    private fun observeDownloadService() {
        viewModelScope.launch {
            IsoDownloadService.statusFlow.filterNotNull().collect { liveStatus ->
                val saved = downloadStore.load()
                _uiState.update {
                    it.copy(
                        isoStatus = liveStatus,
                        canResumeSavedDownload = saved != null && saved.userConfirmed && saved.url.isNotBlank() && liveStatus.state == IsoState.PAUSED,
                        vmConfig = if (liveStatus.state == IsoState.READY_UNVERIFIED ||
                            liveStatus.state == IsoState.VERIFIED_MATCH
                        ) {
                            it.vmConfig.copy(isoPath = liveStatus.filePath)
                        } else {
                            it.vmConfig
                        },
                        statusBanner = liveStatus.message
                    )
                }
            }
        }
    }

    private fun isActiveNetworkMetered(): Boolean {
        val cm = getApplication<Application>().getSystemService(ConnectivityManager::class.java) ?: return false
        return cm.isActiveNetworkMetered
    }

    fun scanDevice() {
        viewModelScope.launch(Dispatchers.IO) {
            _uiState.update { it.copy(isScanning = true) }
            val facts = collector.collect()
            val avf = AvfRuntimeProbe.probe(getApplication())
            updateThermalState()

            if (!NativeBridge.isLoaded) {
                _uiState.update {
                    it.copy(
                        isScanning = false,
                        avfProbeSummary = avf.summary,
                        availableIsoStorageBytes = isoManager.availableStorageBytes(),
                        isMeteredNetwork = isActiveNetworkMetered(),
                        statusBanner = "Native core unavailable: ${NativeBridge.loadError}"
                    )
                }
                return@launch
            }

            val raw = NativeBridge.nativeScanAndEvaluate(
                storagePath = facts.storagePath,
                manufacturer = facts.manufacturer,
                model = facts.model,
                socName = facts.socName,
                board = facts.board,
                primaryAbi = facts.primaryAbi,
                androidRelease = facts.androidRelease,
                sdkInt = facts.sdkInt,
                totalRamBytes = facts.totalRamBytes,
                availRamBytes = facts.availRamBytes,
                totalStorageBytes = facts.totalStorageBytes,
                availStorageBytes = facts.availStorageBytes,
                avfManagePerm = facts.avfManagePerm,
                avfCustomPerm = facts.avfCustomPerm
            )
            val parsed = runCatching { NativeJsonParser.parseFullReport(raw) }.getOrNull()
            val profilesRaw = NativeBridge.nativeGetCompatProfilesJson()
            val profiles = runCatching { NativeJsonParser.parseCompatProfiles(profilesRaw) }.getOrDefault(emptyList())
            val uefiCat = runCatching { NativeJsonParser.parseCatalogEntries(NativeBridge.nativeGetUefiFirmwareCatalogJson()) }.getOrDefault(emptyList())
            val tpmCat = runCatching { NativeJsonParser.parseCatalogEntries(NativeBridge.nativeGetSoftwareTpmCatalogJson()) }.getOrDefault(emptyList())
            val vmmCaps = runCatching { NativeJsonParser.parseVmmCapabilities(NativeBridge.nativeGetVmmCapabilitiesJson()) }.getOrDefault(emptyList())
            val logs = NativeBridge.nativeGetRecentLogs(200)
            val hasBackend = parsed?.let { VmController.hasAccessibleBackend(it.backends) } ?: false

            _uiState.update {
                it.copy(
                    isScanning = false,
                    report = parsed ?: it.report,
                    compatProfiles = profiles,
                    uefiCatalog = uefiCat,
                    tpmCatalog = tpmCat,
                    vmmCapabilities = vmmCaps,
                    avfProbeSummary = avf.summary,
                    availableIsoStorageBytes = isoManager.availableStorageBytes(),
                    isMeteredNetwork = isActiveNetworkMetered(),
                    vmStateLabel = if (hasBackend) "STOPPED" else "UNAVAILABLE",
                    logsText = logs,
                    statusBanner = parsed?.compatibility?.summary ?: "Scan failed to parse native report."
                )
            }
            runBootPreflightTest()
        }
    }

    private fun updateThermalState() {
        if (!NativeBridge.isLoaded || Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) return
        val pm = getApplication<Application>().getSystemService(PowerManager::class.java) ?: return
        val level = when (pm.currentThermalStatus) {
            PowerManager.THERMAL_STATUS_NONE -> 0
            PowerManager.THERMAL_STATUS_LIGHT -> 1
            PowerManager.THERMAL_STATUS_MODERATE -> 2
            PowerManager.THERMAL_STATUS_SEVERE -> 3
            else -> 4
        }
        NativeBridge.nativeSetThermalState(level)
    }

    fun checkCompatibility() {
        scanDevice()
        _uiState.update { it.copy(showProfilesDialog = true) }
    }

    fun importIso(uri: Uri) {
        viewModelScope.launch {
            _uiState.update {
                it.copy(isoStatus = it.isoStatus.copy(state = IsoState.IMPORTING, message = "Importing ISO..."))
            }
            val result = isoManager.importFromUri(uri) { done, total ->
                val pct = if (total > 0) " (${(done * 100 / total)}%)" else " (${done / (1024 * 1024)} MB)"
                _uiState.update {
                    it.copy(isoStatus = it.isoStatus.copy(downloadedBytes = done, totalBytes = total, message = "Importing ISO$pct..."))
                }
            }
            _uiState.update {
                it.copy(
                    isoStatus = result,
                    vmConfig = it.vmConfig.copy(isoPath = result.filePath),
                    statusBanner = result.message
                )
            }
        }
    }

    fun openOfficialDownloadBrowser() {
        _uiState.update {
            it.copy(
                showDownloadDialog = false,
                showOfficialBrowser = true,
                availableIsoStorageBytes = isoManager.availableStorageBytes(),
                isMeteredNetwork = isActiveNetworkMetered()
            )
        }
    }

    fun onOfficialIsoLinkCaptured(captured: InterceptedIsoDownload) {
        _uiState.update {
            it.copy(
                showOfficialBrowser = false,
                pendingInterceptedIso = captured,
                showDownloadDialog = true,
                availableIsoStorageBytes = isoManager.availableStorageBytes(),
                isMeteredNetwork = isActiveNetworkMetered(),
                statusBanner = "Official Microsoft ISO link captured! Confirm below to start background download."
            )
        }
    }

    fun startConfirmedOfficialDownload(directHttpsUrl: String, fileNameOverride: String? = null) {
        val safeName = fileNameOverride?.takeIf { it.isNotBlank() }
            ?: OfficialMicrosoftDownloadPolicy.extractSafeIsoFileName(directHttpsUrl, null)
        _uiState.update {
            it.copy(
                showDownloadDialog = false,
                pendingInterceptedIso = null,
                isoStatus = it.isoStatus.copy(
                    state = IsoState.DOWNLOADING,
                    fileName = safeName,
                    message = "Starting background download from Microsoft…"
                ),
                statusBanner = "Background official ISO download started ($safeName)."
            )
        }
        val app = getApplication<Application>()
        val intent = Intent(app, IsoDownloadService::class.java).apply {
            action = IsoDownloadService.ACTION_START
            putExtra(IsoDownloadService.EXTRA_URL, directHttpsUrl)
            putExtra(IsoDownloadService.EXTRA_FILE_NAME, safeName)
            putExtra(IsoDownloadService.EXTRA_CONFIRMED, true)
        }
        ContextCompat.startForegroundService(app, intent)
    }

    fun pauseIsoDownload() {
        val app = getApplication<Application>()
        app.startService(Intent(app, IsoDownloadService::class.java).setAction(IsoDownloadService.ACTION_PAUSE))
    }

    fun resumeIsoDownload() {
        val app = getApplication<Application>()
        val intent = Intent(app, IsoDownloadService::class.java).setAction(IsoDownloadService.ACTION_RESUME)
        ContextCompat.startForegroundService(app, intent)
    }

    fun cancelIsoDownload() {
        val app = getApplication<Application>()
        app.startService(Intent(app, IsoDownloadService::class.java).setAction(IsoDownloadService.ACTION_CANCEL))
        downloadStore.clear()
        _uiState.update {
            it.copy(
                canResumeSavedDownload = false,
                isoStatus = IsoStatus(),
                statusBanner = "ISO download cancelled."
            )
        }
    }

    fun openOfficialMicrosoftPage() {
        val intent = Intent(Intent.ACTION_VIEW, Uri.parse(OfficialMicrosoftDownloadPolicy.OFFICIAL_PAGE_URL)).apply {
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        runCatching { getApplication<Application>().startActivity(intent) }
    }

    fun verifyIso(expectedSha256: String) {
        val path = _uiState.value.isoStatus.filePath
        _uiState.update {
            it.copy(
                showVerifyDialog = false,
                isoStatus = it.isoStatus.copy(state = IsoState.VERIFYING, message = "Inspecting ISO-9660/UDF headers and computing SHA-256 (0%)…")
            )
        }
        viewModelScope.launch {
            val result = isoManager.verifyIso(path, expectedSha256) { done, total ->
                val pct = if (total > 0) ((done * 100L) / total).toInt().coerceIn(0, 100) else 0
                val doneMb = done / (1024L * 1024L)
                val totalMb = total / (1024L * 1024L)
                _uiState.update {
                    it.copy(
                        isoStatus = it.isoStatus.copy(
                            state = IsoState.VERIFYING,
                            message = "Computing SHA-256 ($pct%) — $doneMb / $totalMb MiB…"
                        )
                    )
                }
            }
            _uiState.update { it.copy(isoStatus = result, statusBanner = result.message) }
        }
    }

    fun updateVmConfig(config: VmConfiguration) {
        val hw = _uiState.value.report.hardware
        val valid = VmController.validateLocally(config, hw.totalRamBytes, hw.isArm64)
        _uiState.update {
            it.copy(
                vmConfig = config,
                showConfigDialog = false,
                statusBanner = if (valid.ok) "VM configuration updated." else "Config warning: ${valid.message}"
            )
        }
    }

    fun startWindowsVm() {
        viewModelScope.launch(Dispatchers.IO) {
            val res = VmController.startVm(_uiState.value.vmConfig)
            val logs = if (NativeBridge.isLoaded) NativeBridge.nativeGetRecentLogs(200) else ""
            _uiState.update {
                it.copy(
                    vmStateLabel = if (res.ok) "RUNNING" else "UNAVAILABLE",
                    statusBanner = res.message,
                    logsText = logs
                )
            }
        }
    }

    fun pauseWindowsVm() {
        val res = VmController.pauseVm()
        _uiState.update { it.copy(statusBanner = res.message) }
    }

    fun resumeWindowsVm() {
        val res = VmController.resumeVm()
        _uiState.update { it.copy(statusBanner = res.message) }
    }

    fun shutdownWindowsVm() {
        val res = VmController.shutdownVm()
        _uiState.update {
            it.copy(
                vmStateLabel = if (VmController.hasAccessibleBackend(it.report.backends)) "STOPPED" else "UNAVAILABLE",
                statusBanner = res.message
            )
        }
    }

    fun toggleSurfacePreview(show: Boolean) {
        _uiState.update { it.copy(showSurfacePreview = show) }
    }

    fun onGraphicsStatus(status: String) {
        _uiState.update {
            it.copy(
                graphicsStatus = status,
                logsText = if (NativeBridge.isLoaded) NativeBridge.nativeGetRecentLogs(200) else it.logsText
            )
        }
    }

    fun refreshLogs() {
        if (!NativeBridge.isLoaded) return
        _uiState.update { it.copy(logsText = NativeBridge.nativeGetRecentLogs(200)) }
    }

    fun clearLogs() {
        if (NativeBridge.isLoaded) NativeBridge.nativeClearLogs()
        _uiState.update { it.copy(logsText = "", lastExportMessage = "") }
    }

    fun exportLogsToUri(targetUri: Uri) {
        val snap = _uiState.value
        viewModelScope.launch {
            _uiState.update { it.copy(isExportingLogs = true, lastExportMessage = "Collecting app logcat and saving file…") }
            val result = LogExportManager.writeExportToUri(
                context = getApplication(),
                targetUri = targetUri,
                report = snap.report,
                avfSummary = snap.avfProbeSummary,
                vmStateLabel = snap.vmStateLabel,
                graphicsStatus = snap.graphicsStatus,
                isoStatus = snap.isoStatus,
                fallbackLogs = snap.logsText,
                preflight = snap.bootPreflight,
                isoBootAnalysis = snap.isoBootAnalysis,
                gptValidation = snap.gptValidation
            )
            _uiState.update {
                it.copy(
                    isExportingLogs = false,
                    lastExportMessage = result.message,
                    statusBanner = result.message
                )
            }
        }
    }

    fun prepareShareLogFile(onReady: (Intent) -> Unit) {
        val snap = _uiState.value
        viewModelScope.launch {
            _uiState.update { it.copy(isExportingLogs = true, lastExportMessage = "Preparing diagnostic logcat file for sharing…") }
            val result = LogExportManager.buildAndCacheExport(
                context = getApplication(),
                report = snap.report,
                avfSummary = snap.avfProbeSummary,
                vmStateLabel = snap.vmStateLabel,
                graphicsStatus = snap.graphicsStatus,
                isoStatus = snap.isoStatus,
                fallbackLogs = snap.logsText,
                preflight = snap.bootPreflight,
                isoBootAnalysis = snap.isoBootAnalysis,
                gptValidation = snap.gptValidation
            )
            _uiState.update {
                it.copy(
                    isExportingLogs = false,
                    lastExportMessage = result.message,
                    statusBanner = result.message
                )
            }
            if (result.ok && result.cachedFile != null) {
                val shareIntent = LogExportManager.createShareIntent(getApplication(), result.cachedFile)
                onReady(shareIntent)
            }
        }
    }

    fun getRedactedLogsSnapshot(onReady: (String) -> Unit) {
        val snap = _uiState.value
        viewModelScope.launch(Dispatchers.IO) {
            val nativeLogs = if (NativeBridge.isLoaded) NativeBridge.nativeGetRecentLogs(500) else snap.logsText
            val logcat = LogExportManager.captureAppLogcat()
            val text = LogExportManager.formatDiagnosticReport(
                report = snap.report,
                avfSummary = snap.avfProbeSummary,
                vmStateLabel = snap.vmStateLabel,
                graphicsStatus = snap.graphicsStatus,
                isoStatus = snap.isoStatus,
                nativeLogs = nativeLogs,
                appLogcat = logcat,
                preflight = snap.bootPreflight,
                isoBootAnalysis = snap.isoBootAnalysis,
                gptValidation = snap.gptValidation
            )
            _uiState.update {
                it.copy(
                    lastExportMessage = "Copied diagnostic report + app logcat to clipboard (${text.length} chars).",
                    statusBanner = "Copied diagnostic report + app logcat to clipboard."
                )
            }
            launch(Dispatchers.Main) { onReady(text) }
        }
    }

    fun createSparseGptDisk() {
        val diskGb = _uiState.value.vmConfig.diskSizeGb.coerceIn(20L, 256L)
        viewModelScope.launch {
            _uiState.update { it.copy(isPreparingAsset = true, statusBanner = "Creating ${diskGb} GiB sparse GPT disk image…") }
            val result = workspace.createSparseGptDisk(diskGb)
            _uiState.update {
                it.copy(
                    isPreparingAsset = false,
                    virtualDisk = if (result.error.isBlank()) result else it.virtualDisk,
                    gptValidation = null,
                    statusBanner = if (result.error.isBlank()) {
                        "Created sparse GPT disk (${diskGb} GiB virtual, ${result.allocatedBytes / 1024} KiB on disk)."
                    } else {
                        "Disk creation failed: ${result.error}"
                    }
                )
            }
            if (result.error.isBlank()) {
                validateGptDisk()
            } else {
                runBootPreflightTest()
            }
        }
    }

    fun validateGptDisk() {
        val diskPath = _uiState.value.virtualDisk?.path.orEmpty()
        if (diskPath.isBlank()) {
            _uiState.update { it.copy(statusBanner = "Create a GPT disk first before validating.") }
            return
        }
        viewModelScope.launch {
            _uiState.update { it.copy(isPreparingAsset = true, statusBanner = "Validating GPT headers, CRCs, mirror symmetry, and partitions…") }
            val valResult = workspace.validateGptDisk(diskPath)
            _uiState.update {
                it.copy(
                    isPreparingAsset = false,
                    gptValidation = valResult,
                    statusBanner = valResult.summary
                )
            }
            runBootPreflightTest()
        }
    }

    fun setCatalogDialog(open: Boolean) = _uiState.update { it.copy(showCatalogDialog = open) }

    fun importUefiFirmware(uri: Uri, isVarsTemplate: Boolean) {
        viewModelScope.launch {
            val label = if (isVarsTemplate) "UEFI NVRAM VARS" else "UEFI CODE"
            _uiState.update { it.copy(isPreparingAsset = true, statusBanner = "Importing and validating $label firmware…") }
            val result = workspace.importFirmware(uri, isVarsTemplate)
            _uiState.update {
                it.copy(
                    isPreparingAsset = false,
                    uefiCode = if (!isVarsTemplate && result.error.isBlank()) result else it.uefiCode,
                    uefiVars = if (isVarsTemplate && result.error.isBlank()) result else it.uefiVars,
                    statusBanner = if (result.error.isBlank()) "$label validated: ${result.note}" else "$label rejected: ${result.error}"
                )
            }
            runBootPreflightTest()
        }
    }

    fun runBootPreflightTest() {
        if (!NativeBridge.isLoaded) return
        val snap = _uiState.value
        viewModelScope.launch(Dispatchers.IO) {
            val raw = NativeBridge.nativeEvaluateBootPreflight(
                vcpus = snap.vmConfig.vcpuCount,
                memoryMb = snap.vmConfig.memoryMb,
                diskGb = snap.vmConfig.diskSizeGb,
                isoPath = snap.isoStatus.filePath.takeIf { snap.isoStatus.state != IsoState.PAUSED }.orEmpty(),
                diskPath = snap.virtualDisk?.path.orEmpty(),
                uefiCodePath = snap.uefiCode?.path.orEmpty(),
                uefiVarsPath = snap.uefiVars?.path.orEmpty(),
                swtpmSocketPath = snap.swtpmSocketPath,
                secureBoot = snap.vmConfig.enableSecureBoot,
                tpm2 = snap.vmConfig.enableTpm2,
                networking = snap.vmConfig.enableNetworking,
                displayW = snap.vmConfig.displayWidth,
                displayH = snap.vmConfig.displayHeight
            )
            val parsed = runCatching { NativeJsonParser.parseBootPreflight(raw) }.getOrNull()
            if (parsed != null) {
                _uiState.update {
                    it.copy(
                        bootPreflight = parsed,
                        statusBanner = parsed.summary
                    )
                }
            }
        }
    }

    fun setLaunchSpecDialog(open: Boolean) = _uiState.update { it.copy(showLaunchSpecDialog = open) }

    fun analyzeIsoBootStructure() {
        val path = _uiState.value.isoStatus.filePath
        if (path.isBlank() || !NativeBridge.isLoaded) return
        viewModelScope.launch(Dispatchers.IO) {
            _uiState.update { it.copy(isPreparingAsset = true, statusBanner = "Inspecting ISO El Torito / UDF / PE32+ ARM64 headers (read-only)…") }
            val raw = NativeBridge.nativeAnalyzeIsoBoot(path)
            val parsed = runCatching { NativeJsonParser.parseIsoBootAnalysis(raw) }.getOrNull()
            _uiState.update {
                it.copy(
                    isPreparingAsset = false,
                    isoBootAnalysis = parsed,
                    statusBanner = parsed?.let { a -> if (a.error.isBlank()) a.summary else "ISO analysis error: ${a.error}" }
                        ?: "Failed to parse ISO boot analysis."
                )
            }
            runBootPreflightTest()
        }
    }

    fun setDownloadDialog(open: Boolean) = _uiState.update {
        it.copy(
            showDownloadDialog = open,
            pendingInterceptedIso = if (!open) null else it.pendingInterceptedIso,
            availableIsoStorageBytes = isoManager.availableStorageBytes(),
            isMeteredNetwork = isActiveNetworkMetered()
        )
    }

    fun setOfficialBrowser(open: Boolean) = _uiState.update { it.copy(showOfficialBrowser = open) }
    fun setVerifyDialog(open: Boolean) = _uiState.update { it.copy(showVerifyDialog = open) }
    fun setConfigDialog(open: Boolean) = _uiState.update { it.copy(showConfigDialog = open) }
    fun setProfilesDialog(open: Boolean) = _uiState.update { it.copy(showProfilesDialog = open) }
}
