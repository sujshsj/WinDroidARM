package org.windroid.arm.ui

import android.app.Application
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import org.windroid.arm.device.DeviceInfoCollector
import org.windroid.arm.iso.IsoState
import org.windroid.arm.iso.IsoStatus
import org.windroid.arm.iso.WindowsIsoManager
import org.windroid.arm.nativecore.CompatProfileEntry
import org.windroid.arm.nativecore.FullDeviceReport
import org.windroid.arm.nativecore.NativeBridge
import org.windroid.arm.nativecore.NativeJsonParser
import org.windroid.arm.nativecore.VmConfiguration
import org.windroid.arm.vm.AvfRuntimeProbe
import org.windroid.arm.vm.VmController

data class MainUiState(
    val isScanning: Boolean = false,
    val nativeLoaded: Boolean = NativeBridge.isLoaded,
    val report: FullDeviceReport = FullDeviceReport(),
    val compatProfiles: List<CompatProfileEntry> = emptyList(),
    val isoStatus: IsoStatus = IsoStatus(),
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

    private val _uiState = MutableStateFlow(MainUiState())
    val uiState: StateFlow<MainUiState> = _uiState.asStateFlow()

    init {
        val existingIso = isoManager.detectExistingIso()
        _uiState.update {
            it.copy(
                isoStatus = existingIso,
                vmConfig = it.vmConfig.copy(isoPath = existingIso.filePath),
                statusBanner = if (NativeBridge.isLoaded) {
                    "Ready. Native C++20 core loaded."
                } else {
                    "Native library failed to load: ${NativeBridge.loadError}"
                }
            )
        }
        scanDevice()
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
            val logs = NativeBridge.nativeGetRecentLogs(200)
            val hasBackend = parsed?.let { VmController.hasAccessibleBackend(it.backends) } ?: false

            _uiState.update {
                it.copy(
                    isScanning = false,
                    report = parsed ?: it.report,
                    compatProfiles = profiles,
                    avfProbeSummary = avf.summary,
                    vmStateLabel = if (hasBackend) "STOPPED" else "UNAVAILABLE",
                    logsText = logs,
                    statusBanner = parsed?.compatibility?.summary ?: "Scan failed to parse native report."
                )
            }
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

    fun startConfirmedOfficialDownload(directHttpsUrl: String) {
        _uiState.update { it.copy(showDownloadDialog = false) }
        viewModelScope.launch {
            _uiState.update {
                it.copy(
                    isoStatus = it.isoStatus.copy(
                        state = IsoState.DOWNLOADING,
                        message = "Starting confirmed download from Microsoft..."
                    )
                )
            }
            val result = isoManager.downloadConfirmedIso(
                directHttpsUrl = directHttpsUrl,
                userConfirmedLargeDownload = true
            ) { done, total ->
                val pct = if (total > 0) " (${done * 100 / total}%)" else ""
                _uiState.update {
                    it.copy(
                        isoStatus = it.isoStatus.copy(
                            state = IsoState.DOWNLOADING,
                            downloadedBytes = done,
                            totalBytes = total,
                            message = "Downloading: ${done / (1024 * 1024)} MB$pct"
                        )
                    )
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

    fun pauseIsoDownload() {
        isoManager.requestPause()
    }

    fun openOfficialMicrosoftPage() {
        val intent = Intent(Intent.ACTION_VIEW, Uri.parse(WindowsIsoManager.OFFICIAL_MICROSOFT_DOWNLOAD_PAGE)).apply {
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        runCatching { getApplication<Application>().startActivity(intent) }
    }

    fun verifyIso(expectedSha256: String) {
        val path = _uiState.value.isoStatus.filePath
        _uiState.update {
            it.copy(
                showVerifyDialog = false,
                isoStatus = it.isoStatus.copy(state = IsoState.VERIFYING, message = "Computing SHA-256 and inspecting ISO-9660/UDF headers...")
            )
        }
        viewModelScope.launch {
            val result = isoManager.verifyIso(path, expectedSha256)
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
        _uiState.update { it.copy(logsText = "") }
    }

    fun setDownloadDialog(open: Boolean) = _uiState.update { it.copy(showDownloadDialog = open) }
    fun setVerifyDialog(open: Boolean) = _uiState.update { it.copy(showVerifyDialog = open) }
    fun setConfigDialog(open: Boolean) = _uiState.update { it.copy(showConfigDialog = open) }
    fun setProfilesDialog(open: Boolean) = _uiState.update { it.copy(showProfilesDialog = open) }
}
