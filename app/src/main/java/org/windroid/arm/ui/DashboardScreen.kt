package org.windroid.arm.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.FactCheck
import androidx.compose.material.icons.filled.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import org.windroid.arm.graphics.VulkanSurfaceHost
import org.windroid.arm.iso.IsoState
import org.windroid.arm.iso.WindowsIsoManager
import org.windroid.arm.nativecore.BackendSnapshot
import org.windroid.arm.nativecore.VmConfiguration
import org.windroid.arm.vm.VmController
import kotlin.math.roundToInt

private val BgPrimary = Color(0xFF0B1018)
private val CardBg = Color(0xFF131B26)
private val CardBorder = Color(0xFF233044)
private val AccentCyan = Color(0xFF22B8CF)
private val GoodGreen = Color(0xFF2ED5A7)
private val WarnAmber = Color(0xFFF5B041)
private val BadRed = Color(0xFFEF6C6C)
private val MutedText = Color(0xFF91A3B8)

private fun statusColor(status: String): Color = when (status) {
    "AVAILABLE", "BACKEND_ACCESSIBLE", "VM_BOOT_TESTED", "WINDOWS_BOOT_TESTED", "GPU_ACCELERATION_TESTED", "VERIFIED_MATCH", "RUNNING", "PASS", "READY_FOR_BOOT_TEST" -> GoodGreen
    "HARDWARE_CAPABLE", "HARDWARE_ONLY_NO_PERMISSION", "DETECTED", "MISSING_PREREQUISITES", "READY_UNVERIFIED", "WARN", "NOT_CONFIGURED", "NOT_RUN" -> WarnAmber
    "ERROR", "VERIFICATION_MISMATCH", "FAIL", "BLOCKED", "BLOCKED_PLATFORM_OR_ASSETS" -> BadRed
    else -> MutedText
}

private fun formatBytes(bytes: Long): String {
    if (bytes <= 0L) return "Unknown"
    val gib = bytes.toDouble() / (1024.0 * 1024.0 * 1024.0)
    return if (gib >= 1.0) "%.1f GiB".format(gib) else "${bytes / (1024L * 1024L)} MiB"
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DashboardScreen(
    state: MainUiState,
    onScan: () -> Unit,
    onCheckCompatibility: () -> Unit,
    onImportIso: () -> Unit,
    onOpenOfficialBrowser: () -> Unit,
    onIsoLinkCaptured: (InterceptedIsoDownload) -> Unit,
    onDismissBrowser: () -> Unit,
    onOpenDownloadDialog: () -> Unit,
    onOpenOfficialPage: () -> Unit,
    onConfirmDownload: (String, String?) -> Unit,
    onPauseDownload: () -> Unit,
    onResumeDownload: () -> Unit,
    onCancelDownload: () -> Unit,
    onOpenVerifyDialog: () -> Unit,
    onVerifyIso: (String) -> Unit,
    onOpenConfigDialog: () -> Unit,
    onSaveConfig: (VmConfiguration) -> Unit,
    onStartVm: () -> Unit,
    onPauseVm: () -> Unit,
    onResumeVm: () -> Unit,
    onShutdownVm: () -> Unit,
    onToggleSurface: (Boolean) -> Unit,
    onGraphicsStatus: (String) -> Unit,
    onRefreshLogs: () -> Unit,
    onExportLogs: () -> Unit,
    onShareLogs: () -> Unit,
    onCopyLogs: () -> Unit,
    onClearLogs: () -> Unit,
    onRunPreflight: () -> Unit,
    onAnalyzeIsoBoot: () -> Unit,
    onCreateGptDisk: () -> Unit,
    onValidateGptDisk: () -> Unit,
    onImportUefiCode: () -> Unit,
    onImportUefiVars: () -> Unit,
    onOpenLaunchSpec: () -> Unit,
    onDismissLaunchSpec: () -> Unit,
    onOpenCatalog: () -> Unit,
    onDismissCatalog: () -> Unit,
    onCopyText: (String, String) -> Unit,
    onDismissDownload: () -> Unit,
    onDismissVerify: () -> Unit,
    onDismissConfig: () -> Unit,
    onDismissProfiles: () -> Unit
) {
    val hasAccessibleBackend = VmController.hasAccessibleBackend(state.report.backends)
    val vmRunning = state.vmStateLabel == "RUNNING"
    val vmPaused = state.vmStateLabel == "PAUSED"
    val canStartVm = hasAccessibleBackend && state.isoStatus.filePath.isNotBlank() && !vmRunning

    Scaffold(
        containerColor = BgPrimary,
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text("WinDroid ARM", fontWeight = FontWeight.Bold, color = Color.White, fontSize = 20.sp)
                        Text("Native ARM64 Windows 11 Hypervisor Host (0.4.0-m3)", color = MutedText, fontSize = 11.sp)
                    }
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = Color(0xFF0E1520)),
                actions = {
                    StatusChip(state.vmStateLabel)
                    Spacer(Modifier.width(12.dp))
                }
            )
        }
    ) { padding ->
        LazyColumn(
            modifier = Modifier
                .fillMaxSize()
                .padding(padding)
                .padding(horizontal = 14.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
            contentPadding = PaddingValues(vertical = 14.dp)
        ) {
            if (state.statusBanner.isNotBlank()) {
                item {
                    Card(
                        colors = CardDefaults.cardColors(containerColor = Color(0xFF162435)),
                        border = BorderStroke(1.dp, AccentCyan.copy(alpha = 0.45f))
                    ) {
                        Text(
                            text = state.statusBanner,
                            modifier = Modifier.padding(12.dp),
                            color = Color(0xFFD8E6F3),
                            fontSize = 13.sp
                        )
                    }
                }
            }

            // Main Control Bar (10 required controls; accurately disabled when unavailable)
            item {
                SectionCard(title = "Controls") {
                    Row(
                        modifier = Modifier.horizontalScroll(rememberScrollState()),
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        ActionBtn("Scan Device", Icons.Default.Refresh, enabled = !state.isScanning, onClick = onScan)
                        ActionBtn("Check Compatibility", Icons.AutoMirrored.Filled.FactCheck, enabled = state.nativeLoaded, onClick = onCheckCompatibility)
                        ActionBtn("Import Windows ISO", Icons.Default.FolderOpen, enabled = true, onClick = onImportIso)
                        ActionBtn("Download Official ISO", Icons.Default.Download, enabled = state.isoStatus.state != IsoState.DOWNLOADING, onClick = onOpenOfficialBrowser)
                        ActionBtn("Verify ISO", Icons.Default.VerifiedUser, enabled = state.isoStatus.filePath.isNotBlank() && state.isoStatus.state != IsoState.DOWNLOADING && state.isoStatus.state != IsoState.PAUSED, onClick = onOpenVerifyDialog)
                        ActionBtn("Configure VM", Icons.Default.Tune, enabled = true, onClick = onOpenConfigDialog)
                    }
                    Spacer(Modifier.height(8.dp))
                    Row(
                        modifier = Modifier.horizontalScroll(rememberScrollState()),
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        Button(
                            onClick = onStartVm,
                            enabled = canStartVm,
                            colors = ButtonDefaults.buttonColors(containerColor = AccentCyan, disabledContainerColor = Color(0xFF202B3A))
                        ) {
                            Icon(Icons.Default.PlayArrow, null, Modifier.size(16.dp))
                            Spacer(Modifier.width(4.dp))
                            Text("Start Windows", fontSize = 12.sp)
                        }
                        ActionBtn("Pause Windows", Icons.Default.Pause, enabled = vmRunning, onClick = onPauseVm)
                        ActionBtn("Resume Windows", Icons.Default.PlayArrow, enabled = vmPaused, onClick = onResumeVm)
                        ActionBtn("Shutdown Windows", Icons.Default.PowerSettingsNew, enabled = vmRunning || vmPaused, onClick = onShutdownVm)
                    }
                    if (!hasAccessibleBackend) {
                        Spacer(Modifier.height(6.dp))
                        Text(
                            text = "Start Windows is disabled because no ARM64 hypervisor backend with UEFI Secure Boot + TPM 2.0 is accessible to this APK. See Virtualization Availability below.",
                            color = WarnAmber,
                            fontSize = 11.sp
                        )
                    }
                }
            }

            // 1. Device Information
            item {
                val hw = state.report.hardware
                SectionCard("1. Device Information") {
                    InfoRow("Device", "${hw.manufacturer} ${hw.model}".trim().ifBlank { "Scanning..." })
                    InfoRow("SoC / Vendor", "${hw.socName.ifBlank { "Unknown" }} (${hw.chipsetVendor})")
                    InfoRow("CPU Architecture", "${hw.cpuArchitecture.ifBlank { "Unknown" }} • ${hw.cpuCoreCount} cores")
                    InfoRow("ARM64 Native Host", if (hw.isArm64) "Yes" else "No")
                    InfoRow("Android / API", "${hw.androidVersion.ifBlank { "Unknown" }} (API ${hw.apiLevel})")
                    InfoRow("Kernel", hw.kernelVersion.ifBlank { "Unknown" })
                }
            }

            // 7. Memory & Storage Telemetry
            item {
                val hw = state.report.hardware
                val perf = state.report.performance
                SectionCard("2. Memory, Storage & Performance") {
                    InfoRow("RAM (Available / Total)", "${formatBytes(hw.availableRamBytes)} / ${formatBytes(hw.totalRamBytes)}")
                    InfoRow("Storage (Free / Total)", "${formatBytes(hw.availableStorageBytes)} / ${formatBytes(hw.totalStorageBytes)}")
                    InfoRow("Thermal State", "${perf.thermalState} • Rec vCPU: ${perf.recommendedVcpuCount}")
                    InfoRow(
                        "Measured Host FPS",
                        if (perf.framesPresented > 0) "%.1f FPS (p95 %.1f ms, %d frames)".format(perf.measuredFps, perf.p95FrameTimeMs, perf.framesPresented)
                        else "Not measured yet (start M0 surface)"
                    )
                }
            }

            // 2 & 8. GPU & Graphics Status (M0 Vulkan Surface)
            item {
                val gpu = state.report.gpu
                SectionCard("3. GPU & Host Graphics (M0 Vulkan)") {
                    InfoRow("GPU", "${gpu.deviceName} (${gpu.vendorName})")
                    InfoRow("Device Type", gpu.deviceType)
                    InfoRow("Vulkan API", "Inst ${gpu.instanceApiVersion} / Dev ${gpu.deviceApiVersion}")
                    InfoRow("Extensions", "${gpu.extensionCount} • Swapchain=${gpu.hasSwapchainExtension} • AHB=${gpu.hasAhbExternalMemory}")
                    InfoRow("M0 Surface", state.graphicsStatus)
                    Spacer(Modifier.height(6.dp))
                    Text(
                        "Host Vulkan presentation is strictly separate from Windows guest WDDM 3D acceleration (currently UNKNOWN).",
                        color = MutedText,
                        fontSize = 11.sp
                    )
                    Spacer(Modifier.height(8.dp))
                    OutlinedButton(
                        onClick = { onToggleSurface(!state.showSurfacePreview) },
                        border = BorderStroke(1.dp, AccentCyan)
                    ) {
                        Text(if (state.showSurfacePreview) "Hide M0 Vulkan Diagnostic Surface" else "Attach M0 Vulkan Diagnostic Surface", color = AccentCyan, fontSize = 12.sp)
                    }
                    if (state.showSurfacePreview) {
                        Spacer(Modifier.height(8.dp))
                        var hostRef by remember { mutableStateOf<VulkanSurfaceHost?>(null) }
                        DisposableEffect(Unit) {
                            onDispose { hostRef?.release() }
                        }
                        Box(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(180.dp)
                                .background(Color.Black, RoundedCornerShape(8.dp))
                        ) {
                            AndroidView(
                                modifier = Modifier.fillMaxSize(),
                                factory = { ctx ->
                                    VulkanSurfaceHost(ctx, onGraphicsStatus).also { hostRef = it }
                                }
                            )
                            Text(
                                "M0 HOST VULKAN DIAGNOSTIC (NOT WINDOWS)",
                                color = Color.White.copy(alpha = 0.7f),
                                fontSize = 10.sp,
                                modifier = Modifier
                                    .align(Alignment.BottomStart)
                                    .background(Color.Black.copy(alpha = 0.6f))
                                    .padding(horizontal = 8.dp, vertical = 4.dp)
                            )
                        }
                    }
                }
            }

            // 4. Compatibility Status (Strict 7-tier capability separation)
            item {
                val c = state.report.compatibility
                SectionCard("4. Compatibility Status") {
                    InfoRow("Profile Match", "${c.matchedFamily.ifBlank { "Pending" }} (${c.matchedProfileId})")
                    StatusRow("Host Hardware", c.hostHardwareStatus)
                    StatusRow("Host Graphics (M0)", c.hostGraphicsStatus)
                    StatusRow("Virtualization Access", c.virtualizationStatus)
                    StatusRow("Windows 11 Boot", c.windowsBootStatus)
                    StatusRow("Guest 3D Accel", c.guestGpuAccelStatus)
                    if (c.blockers.isNotEmpty()) {
                        Spacer(Modifier.height(8.dp))
                        Text("Blockers:", color = BadRed, fontWeight = FontWeight.SemiBold, fontSize = 12.sp)
                        c.blockers.forEach { b ->
                            Text("• $b", color = Color(0xFFF2C6C6), fontSize = 11.sp, modifier = Modifier.padding(top = 2.dp))
                        }
                    }
                }
            }

            // 3. Virtualization Availability
            item {
                SectionCard("5. Virtualization Backends") {
                    if (state.avfProbeSummary.isNotBlank()) {
                        Text(state.avfProbeSummary, color = MutedText, fontSize = 11.sp)
                        Spacer(Modifier.height(8.dp))
                    }
                    state.report.backends.forEachIndexed { idx, b ->
                        BackendRow(b)
                        if (idx < state.report.backends.lastIndex) {
                            HorizontalDivider(color = CardBorder, modifier = Modifier.padding(vertical = 8.dp))
                        }
                    }
                }
            }

            // 5. Windows ISO Status
            item {
                val iso = state.isoStatus
                SectionCard("6. Windows 11 ARM64 ISO") {
                    StatusRow("Status", iso.state.name)
                    InfoRow("Official Source", WindowsIsoManager.OFFICIAL_MICROSOFT_DOWNLOAD_PAGE)
                    if (iso.fileName.isNotBlank()) {
                        InfoRow("File", iso.fileName)
                        InfoRow("Size / Downloaded", "${formatBytes(iso.downloadedBytes)} / ${formatBytes(iso.totalBytes)}")
                    }
                    if (iso.volumeId.isNotBlank()) {
                        InfoRow("ISO Volume / Pub", "${iso.volumeId} (${iso.publisherId})")
                    }
                    if (iso.sha256Hex.isNotBlank()) {
                        InfoRow("SHA-256", iso.sha256Hex.take(24) + "…")
                    }
                    Text(iso.message, color = MutedText, fontSize = 11.sp, modifier = Modifier.padding(top = 4.dp))
                    if (iso.state == IsoState.DOWNLOADING) {
                        Spacer(Modifier.height(8.dp))
                        val progress = if (iso.totalBytes > 0L) (iso.downloadedBytes.toFloat() / iso.totalBytes.toFloat()).coerceIn(0f, 1f) else 0f
                        LinearProgressIndicator(progress = { progress }, modifier = Modifier.fillMaxWidth(), color = AccentCyan)
                        Spacer(Modifier.height(6.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            ActionBtn("Pause Download", Icons.Default.Pause, enabled = true, onClick = onPauseDownload)
                            ActionBtn("Cancel", Icons.Default.Close, enabled = true, onClick = onCancelDownload)
                        }
                    } else if (iso.state == IsoState.PAUSED) {
                        Spacer(Modifier.height(8.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            if (state.canResumeSavedDownload) {
                                ActionBtn("Resume Download", Icons.Default.PlayArrow, enabled = true, onClick = onResumeDownload)
                            } else {
                                ActionBtn("Refresh Official Link", Icons.Default.OpenInBrowser, enabled = true, onClick = onOpenOfficialBrowser)
                            }
                            ActionBtn("Cancel", Icons.Default.DeleteOutline, enabled = true, onClick = onCancelDownload)
                        }
                    } else if (iso.state == IsoState.NONE) {
                        Spacer(Modifier.height(8.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            ActionBtn("Open Official Portal", Icons.Default.OpenInBrowser, enabled = true, onClick = onOpenOfficialBrowser)
                            ActionBtn("Paste Official Link", Icons.Default.Link, enabled = true, onClick = onOpenDownloadDialog)
                        }
                    }
                }
            }

            // 6. Active VM Config summary
            item {
                val cfg = state.vmConfig
                SectionCard("7. VM Configuration") {
                    InfoRow("vCPUs / Guest RAM", "${cfg.vcpuCount} cores / ${cfg.memoryMb} MiB")
                    InfoRow("Virtual Disk", "${cfg.diskSizeGb} GiB")
                    InfoRow("Display", "${cfg.displayWidth}×${cfg.displayHeight} (2D path prioritized)")
                    InfoRow("Security Policy", "Secure Boot ON • TPM 2.0 ON (locked)")
                    InfoRow("Networking", if (cfg.enableNetworking) "Enabled" else "Disabled")
                }
            }

            // 9. Error & Event Logs + Logcat Export
            item {
                SectionCard("8. Native Logs & Logcat Export") {
                    Row(
                        modifier = Modifier.horizontalScroll(rememberScrollState()),
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        ActionBtn("Export Log File", Icons.Default.SaveAlt, enabled = !state.isExportingLogs, onClick = onExportLogs)
                        ActionBtn("Share Logcat", Icons.Default.Share, enabled = !state.isExportingLogs, onClick = onShareLogs)
                        ActionBtn("Copy", Icons.Default.ContentCopy, enabled = !state.isExportingLogs, onClick = onCopyLogs)
                        ActionBtn("Refresh", Icons.Default.Refresh, enabled = state.nativeLoaded, onClick = onRefreshLogs)
                        ActionBtn("Clear", Icons.Default.DeleteOutline, enabled = state.logsText.isNotBlank(), onClick = onClearLogs)
                    }
                    if (state.isExportingLogs) {
                        Spacer(Modifier.height(6.dp))
                        LinearProgressIndicator(modifier = Modifier.fillMaxWidth(), color = AccentCyan)
                    }
                    if (state.lastExportMessage.isNotBlank()) {
                        Spacer(Modifier.height(6.dp))
                        Text(state.lastExportMessage, color = GoodGreen, fontSize = 11.sp)
                    }
                    Spacer(Modifier.height(8.dp))
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .heightIn(min = 90.dp, max = 220.dp)
                            .background(Color(0xFF070B11), RoundedCornerShape(8.dp))
                            .padding(8.dp)
                            .verticalScroll(rememberScrollState())
                            .horizontalScroll(rememberScrollState())
                    ) {
                        Text(
                            text = state.logsText.ifBlank { "No log entries recorded yet." },
                            color = Color(0xFFB7C9DF),
                            fontFamily = FontFamily.Monospace,
                            fontSize = 10.sp
                        )
                    }
                }
            }

            // 10. Windows 11 ARM64 Boot Pre-Flight & Asset Verification
            item {
                val pf = state.bootPreflight
                SectionCard("9. Windows 11 Boot Pre-Flight & Test") {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text("Verdict (${pf.passedCount}/${pf.totalCount.coerceAtLeast(10)})", color = MutedText, fontSize = 12.sp)
                        StatusChip(pf.overallVerdict)
                    }
                    Spacer(Modifier.height(4.dp))
                    Text(pf.summary, color = Color(0xFFD8E6F3), fontSize = 11.sp)
                    Spacer(Modifier.height(8.dp))
                    Row(
                        modifier = Modifier.horizontalScroll(rememberScrollState()),
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        ActionBtn("Run Boot Pre-Flight Test", Icons.Default.PlayArrow, enabled = state.nativeLoaded && !state.isPreparingAsset, onClick = onRunPreflight)
                        ActionBtn("Analyze ISO Boot (Read-Only)", Icons.Default.Search, enabled = state.nativeLoaded && !state.isPreparingAsset && state.isoStatus.filePath.isNotBlank() && state.isoStatus.state != IsoState.PAUSED, onClick = onAnalyzeIsoBoot)
                        ActionBtn("Create GPT Disk", Icons.Default.Storage, enabled = state.nativeLoaded && !state.isPreparingAsset, onClick = onCreateGptDisk)
                        ActionBtn("Validate GPT Disk", Icons.AutoMirrored.Filled.FactCheck, enabled = state.nativeLoaded && !state.isPreparingAsset && state.virtualDisk != null, onClick = onValidateGptDisk)
                        ActionBtn("Import UEFI Code", Icons.Default.Memory, enabled = !state.isPreparingAsset, onClick = onImportUefiCode)
                        ActionBtn("Import NVRAM Vars", Icons.Default.Security, enabled = !state.isPreparingAsset, onClick = onImportUefiVars)
                        ActionBtn("UEFI/TPM Licenses", Icons.Default.Info, enabled = state.uefiCatalog.isNotEmpty() || state.tpmCatalog.isNotEmpty(), onClick = onOpenCatalog)
                        ActionBtn("View AVF/crosvm Spec", Icons.Default.Code, enabled = pf.avfConfigJson.isNotBlank(), onClick = onOpenLaunchSpec)
                    }
                    state.isoBootAnalysis?.let { isoB ->
                        if (isoB.error.isBlank()) {
                            Spacer(Modifier.height(6.dp))
                            InfoRow(
                                "ISO Boot Structure",
                                "ElTorito=${isoB.hasElToritoBootRecord} • UEFI(0xEF)=${isoB.hasUefiBootEntry} • UDF=${isoB.hasUdfAvdp}"
                            )
                            InfoRow(
                                "BOOTAA64.EFI",
                                if (isoB.foundEfiBootAa64) {
                                    "PE32+ 0x${isoB.peMachine.toString(16).uppercase()} subsys=${isoB.peSubsystem} • Signed=${isoB.hasAuthenticodeTable}"
                                } else {
                                    "Not found inside El Torito image"
                                }
                            )
                            Text(isoB.summary, color = MutedText, fontSize = 10.sp)
                        }
                    }
                    if (state.isPreparingAsset) {
                        Spacer(Modifier.height(6.dp))
                        LinearProgressIndicator(modifier = Modifier.fillMaxWidth(), color = AccentCyan)
                    }
                    state.virtualDisk?.let { d ->
                        if (d.error.isBlank()) {
                            Spacer(Modifier.height(6.dp))
                            InfoRow(
                                "Virtual Disk",
                                "${d.format} ${formatBytes(d.virtualSizeBytes)} (${formatBytes(d.allocatedBytes)} used, GPT=${d.hasValidGptHeader}, ESP=${d.hasEfiSystemPartition})"
                            )
                        }
                    }
                    state.gptValidation?.let { gv ->
                        if (gv.summary.isNotBlank()) {
                            InfoRow(
                                "GPT Validation",
                                if (gv.allChecksPassed) {
                                    "PASS (${gv.partitionCount} parts, MBR/CRCs/Mirror/ESP/MSR/Data OK)"
                                } else {
                                    gv.summary
                                }
                            )
                        }
                    }
                    state.uefiCode?.let { fw ->
                        if (fw.error.isBlank()) {
                            InfoRow("UEFI CODE", "_FVH=${fw.hasFirmwareVolumeHeader}, CRC=${fw.headerChecksumValid} (${formatBytes(fw.fileSizeBytes)})")
                        }
                    }
                    state.uefiVars?.let { v ->
                        if (v.error.isBlank()) {
                            InfoRow("UEFI VARS", "_FVH=${v.hasFirmwareVolumeHeader}, CRC=${v.headerChecksumValid} (${formatBytes(v.fileSizeBytes)})")
                        }
                    }
                    if (pf.gates.isNotEmpty()) {
                        Spacer(Modifier.height(8.dp))
                        HorizontalDivider(color = CardBorder)
                        Spacer(Modifier.height(6.dp))
                        pf.gates.forEach { g ->
                            Column(modifier = Modifier.padding(vertical = 3.dp)) {
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Text(g.title, color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.Medium, modifier = Modifier.weight(1f))
                                    StatusChip(g.status)
                                }
                                Text(g.evidence, color = MutedText, fontSize = 10.sp)
                                if (g.remediation.isNotBlank() && g.status != "PASS") {
                                    Text("Next: ${g.remediation}", color = WarnAmber.copy(alpha = 0.9f), fontSize = 10.sp)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (state.showLaunchSpecDialog) {
        LaunchSpecDialog(
            avfConfigJson = state.bootPreflight.avfConfigJson,
            crosvmCommand = state.bootPreflight.crosvmNativeCommand,
            onCopy = onCopyText,
            onDismiss = onDismissLaunchSpec
        )
    }

    if (state.showCatalogDialog) {
        CatalogLicensesDialog(
            uefiCatalog = state.uefiCatalog,
            tpmCatalog = state.tpmCatalog,
            vmmCapabilities = state.vmmCapabilities,
            onDismiss = onDismissCatalog
        )
    }

    if (state.showOfficialBrowser) {
        OfficialIsoBrowserDialog(
            onIsoLinkCaptured = onIsoLinkCaptured,
            onDismiss = onDismissBrowser
        )
    }
    if (state.showDownloadDialog) {
        DownloadIsoDialog(
            intercepted = state.pendingInterceptedIso,
            availableStorageBytes = state.availableIsoStorageBytes,
            isMeteredNetwork = state.isMeteredNetwork,
            onOpenOfficialBrowser = onOpenOfficialBrowser,
            onOpenOfficialPage = onOpenOfficialPage,
            onConfirmDownload = onConfirmDownload,
            onDismiss = onDismissDownload
        )
    }
    if (state.showVerifyDialog) {
        VerifyIsoDialog(
            currentExpected = state.isoStatus.expectedSha256,
            onVerify = onVerifyIso,
            onDismiss = onDismissVerify
        )
    }
    if (state.showConfigDialog) {
        VmConfigDialog(
            initial = state.vmConfig,
            hostRamBytes = state.report.hardware.totalRamBytes,
            onSave = onSaveConfig,
            onDismiss = onDismissConfig
        )
    }
    if (state.showProfilesDialog) {
        CompatProfilesDialog(
            profiles = state.compatProfiles,
            onDismiss = onDismissProfiles
        )
    }
}

@Composable
private fun SectionCard(title: String, content: @Composable ColumnScope.() -> Unit) {
    Card(
        modifier = Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = CardBg),
        border = BorderStroke(1.dp, CardBorder),
        shape = RoundedCornerShape(12.dp)
    ) {
        Column(modifier = Modifier.padding(14.dp)) {
            Text(title, color = Color.White, fontWeight = FontWeight.SemiBold, fontSize = 15.sp)
            Spacer(Modifier.height(8.dp))
            content()
        }
    }
}

@Composable
private fun InfoRow(label: String, value: String) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 2.dp),
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        Text(label, color = MutedText, fontSize = 12.sp, modifier = Modifier.weight(0.45f))
        Text(value, color = Color.White, fontSize = 12.sp, modifier = Modifier.weight(0.55f))
    }
}

@Composable
private fun StatusRow(label: String, status: String) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 3.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(label, color = MutedText, fontSize = 12.sp)
        StatusChip(status)
    }
}

@Composable
private fun StatusChip(status: String) {
    val c = statusColor(status)
    Surface(
        color = c.copy(alpha = 0.16f),
        border = BorderStroke(1.dp, c.copy(alpha = 0.55f)),
        shape = RoundedCornerShape(50)
    ) {
        Text(
            text = status,
            color = c,
            fontSize = 10.sp,
            fontWeight = FontWeight.Medium,
            modifier = Modifier.padding(horizontal = 8.dp, vertical = 3.dp)
        )
    }
}

@Composable
private fun BackendRow(b: BackendSnapshot) {
    Column(modifier = Modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(b.name, color = Color.White, fontWeight = FontWeight.Medium, fontSize = 13.sp, modifier = Modifier.weight(1f))
            StatusChip(b.availability)
        }
        Spacer(Modifier.height(3.dp))
        Text(b.reason, color = MutedText, fontSize = 11.sp)
        if (b.missingPrerequisites.isNotEmpty()) {
            Text(
                "Missing: " + b.missingPrerequisites.joinToString("; "),
                color = WarnAmber.copy(alpha = 0.9f),
                fontSize = 10.sp,
                modifier = Modifier.padding(top = 2.dp)
            )
        }
    }
}

@Composable
private fun ActionBtn(
    text: String,
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    enabled: Boolean,
    onClick: () -> Unit
) {
    OutlinedButton(
        onClick = onClick,
        enabled = enabled,
        border = BorderStroke(1.dp, if (enabled) CardBorder else Color(0xFF1A2230)),
        contentPadding = PaddingValues(horizontal = 10.dp, vertical = 6.dp)
    ) {
        Icon(icon, null, Modifier.size(15.dp), tint = if (enabled) AccentCyan else MutedText.copy(alpha = 0.4f))
        Spacer(Modifier.width(5.dp))
        Text(text, color = if (enabled) Color.White else MutedText.copy(alpha = 0.4f), fontSize = 11.sp)
    }
}

@Composable
private fun DownloadIsoDialog(
    intercepted: InterceptedIsoDownload?,
    availableStorageBytes: Long,
    isMeteredNetwork: Boolean,
    onOpenOfficialBrowser: () -> Unit,
    onOpenOfficialPage: () -> Unit,
    onConfirmDownload: (String, String?) -> Unit,
    onDismiss: () -> Unit
) {
    var directUrl by remember(intercepted) { mutableStateOf(intercepted?.url.orEmpty()) }
    var confirmedLarge by remember(intercepted) { mutableStateOf(false) }
    val sizeLabel = if (intercepted != null && intercepted.contentLength > 0L) {
        formatBytes(intercepted.contentLength)
    } else {
        "~5–7 GiB (estimated)"
    }
    val hasSpace = availableStorageBytes >= WindowsIsoManager.MIN_ISO_SPACE_BYTES
    val isAllowedUrl = org.windroid.arm.iso.OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl(directUrl)

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = {
            Text(
                if (intercepted != null) "Confirm Official ISO Download" else "Download Official Windows 11 ARM64 ISO",
                color = Color.White,
                fontSize = 16.sp
            )
        },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                if (intercepted != null) {
                    Text("Captured official Microsoft link automatically (no copy-paste needed):", color = GoodGreen, fontSize = 11.sp)
                    InfoRow("File", intercepted.suggestedFileName)
                    InfoRow("Download Size", sizeLabel)
                    InfoRow("Free Storage", "${formatBytes(availableStorageBytes)} ${if (hasSpace) "(OK)" else "(LOW)"}")
                    InfoRow("Network", if (isMeteredNetwork) "Metered / Mobile Data" else "Unmetered / Wi-Fi")
                    if (isMeteredNetwork) {
                        Text("Warning: You are on a metered/mobile data connection.", color = WarnAmber, fontSize = 11.sp)
                    }
                    if (!hasSpace) {
                        Text("Warning: Need at least 8 GiB free storage to download.", color = BadRed, fontSize = 11.sp)
                    }
                } else {
                    Text(
                        "Open Microsoft's official portal inside WinDroid ARM to pick your edition & language — the app automatically catches the download link and asks for confirmation before downloading.",
                        color = MutedText,
                        fontSize = 12.sp
                    )
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Button(onClick = onOpenOfficialBrowser, colors = ButtonDefaults.buttonColors(containerColor = AccentCyan)) {
                            Text("Open In-App Portal", fontSize = 11.sp)
                        }
                        OutlinedButton(onClick = onOpenOfficialPage, border = BorderStroke(1.dp, CardBorder)) {
                            Text("External Browser", color = Color.White, fontSize = 11.sp)
                        }
                    }
                    OutlinedTextField(
                        value = directUrl,
                        onValueChange = { directUrl = it },
                        label = { Text("Or paste official Microsoft HTTPS link") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth()
                    )
                }
                if (directUrl.isNotBlank() && !isAllowedUrl) {
                    Text("Only official Microsoft HTTPS hosts are allowed.", color = BadRed, fontSize = 11.sp)
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Checkbox(checked = confirmedLarge, onCheckedChange = { confirmedLarge = it })
                    Text("I confirm downloading this multi-GB official ISO in the background.", color = Color.White, fontSize = 11.sp)
                }
            }
        },
        confirmButton = {
            Button(
                onClick = { onConfirmDownload(directUrl.trim(), intercepted?.suggestedFileName) },
                enabled = confirmedLarge && isAllowedUrl && hasSpace
            ) { Text("Start Background Download") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

@Composable
private fun VerifyIsoDialog(
    currentExpected: String,
    onVerify: (String) -> Unit,
    onDismiss: () -> Unit
) {
    var expected by remember { mutableStateOf(currentExpected) }
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Verify ISO SHA-256", color = Color.White, fontSize = 16.sp) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(
                    "Leave blank to compute SHA-256 and inspect ISO-9660/UDF headers, or paste Microsoft's authoritative published SHA-256 checksum.",
                    color = MutedText,
                    fontSize = 12.sp
                )
                OutlinedTextField(
                    value = expected,
                    onValueChange = { expected = it },
                    label = { Text("Expected SHA-256 (64 hex chars, optional)") },
                    modifier = Modifier.fillMaxWidth()
                )
            }
        },
        confirmButton = { Button(onClick = { onVerify(expected) }) { Text("Compute & Verify") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

@Composable
private fun VmConfigDialog(
    initial: VmConfiguration,
    hostRamBytes: Long,
    onSave: (VmConfiguration) -> Unit,
    onDismiss: () -> Unit
) {
    val maxHostMb = ((hostRamBytes / (1024L * 1024L)) * 3L / 4L).coerceIn(2048L, 16384L)
    var vcpus by remember { mutableFloatStateOf(initial.vcpuCount.toFloat()) }
    var ramMb by remember { mutableFloatStateOf(initial.memoryMb.toFloat().coerceIn(2048f, maxHostMb.toFloat())) }
    var diskGb by remember { mutableFloatStateOf(initial.diskSizeGb.toFloat()) }
    var networking by remember { mutableStateOf(initial.enableNetworking) }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Configure Windows 11 ARM64 VM", color = Color.White, fontSize = 16.sp) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("vCPUs: ${vcpus.roundToInt()}", color = Color.White, fontSize = 12.sp)
                Slider(value = vcpus, onValueChange = { vcpus = it }, valueRange = 1f..8f, steps = 6)

                Text("Guest RAM: ${ramMb.roundToInt()} MiB (capped at 75% host)", color = Color.White, fontSize = 12.sp)
                Slider(value = ramMb, onValueChange = { ramMb = it }, valueRange = 2048f..maxHostMb.toFloat())

                Text("Virtual Disk: ${diskGb.roundToInt()} GiB", color = Color.White, fontSize = 12.sp)
                Slider(value = diskGb, onValueChange = { diskGb = it }, valueRange = 20f..128f)

                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween, modifier = Modifier.fillMaxWidth()) {
                    Text("Networking", color = Color.White, fontSize = 12.sp)
                    Switch(checked = networking, onCheckedChange = { networking = it })
                }
                Text("Secure Boot & TPM 2.0 are enforced ON and cannot be bypassed.", color = WarnAmber, fontSize = 11.sp)
            }
        },
        confirmButton = {
            Button(onClick = {
                onSave(
                    initial.copy(
                        vcpuCount = vcpus.roundToInt(),
                        memoryMb = ramMb.roundToInt().toLong(),
                        diskSizeGb = diskGb.roundToInt().toLong(),
                        enableNetworking = networking,
                        enableSecureBoot = true,
                        enableTpm2 = true
                    )
                )
            }) { Text("Save") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } }
    )
}

@Composable
private fun CompatProfilesDialog(
    profiles: List<org.windroid.arm.nativecore.CompatProfileEntry>,
    onDismiss: () -> Unit
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Compatibility Database (${profiles.size} families)", color = Color.White, fontSize = 16.sp) },
        text = {
            Column(
                modifier = Modifier
                    .heightIn(max = 360.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                profiles.forEach { p ->
                    Column {
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                            Text(p.family, color = Color.White, fontWeight = FontWeight.SemiBold, fontSize = 12.sp)
                            StatusChip(p.documentedStatus)
                        }
                        Text("${p.gpuFamily} • ${p.expectedHypervisor}", color = AccentCyan, fontSize = 11.sp)
                        Text(p.evidence, color = MutedText, fontSize = 10.sp)
                        Text(p.notes, color = WarnAmber.copy(alpha = 0.85f), fontSize = 10.sp)
                    }
                    HorizontalDivider(color = CardBorder)
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Close") } }
    )
}

@Composable
private fun LaunchSpecDialog(
    avfConfigJson: String,
    crosvmCommand: String,
    onCopy: (String, String) -> Unit,
    onDismiss: () -> Unit
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Native AVF / crosvm Specs (No QEMU)", color = Color.White, fontSize = 16.sp) },
        text = {
            Column(
                modifier = Modifier
                    .heightIn(max = 400.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text(
                    "No QEMU is used. WinDroid ARM targets Android's native Rust VMM (crosvm / AVF) with legitimate ARM64 UEFI Secure Boot firmware and compliant TPM 2.0.",
                    color = MutedText,
                    fontSize = 11.sp
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("AVF vm_config.json", color = AccentCyan, fontWeight = FontWeight.SemiBold, fontSize = 12.sp, modifier = Modifier.weight(1f))
                    TextButton(onClick = { onCopy("AVF Config", avfConfigJson) }) { Text("Copy JSON", fontSize = 11.sp) }
                }
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Color(0xFF070B11), RoundedCornerShape(6.dp))
                        .padding(8.dp)
                        .horizontalScroll(rememberScrollState())
                ) {
                    Text(avfConfigJson, color = Color(0xFFB7C9DF), fontFamily = FontFamily.Monospace, fontSize = 9.sp)
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("Native crosvm Command", color = AccentCyan, fontWeight = FontWeight.SemiBold, fontSize = 12.sp, modifier = Modifier.weight(1f))
                    TextButton(onClick = { onCopy("crosvm Command", crosvmCommand) }) { Text("Copy Cmd", fontSize = 11.sp) }
                }
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Color(0xFF070B11), RoundedCornerShape(6.dp))
                        .padding(8.dp)
                        .horizontalScroll(rememberScrollState())
                ) {
                    Text(crosvmCommand, color = Color(0xFFB7C9DF), fontFamily = FontFamily.Monospace, fontSize = 9.sp)
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Close") } }
    )
}

@Composable
private fun CatalogLicensesDialog(
    uefiCatalog: List<org.windroid.arm.nativecore.CatalogEntrySnapshot>,
    tpmCatalog: List<org.windroid.arm.nativecore.CatalogEntrySnapshot>,
    vmmCapabilities: List<org.windroid.arm.nativecore.VmmCapabilitySnapshot>,
    onDismiss: () -> Unit
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("UEFI, TPM 2.0 & VMM Licenses", color = Color.White, fontSize = 16.sp) },
        text = {
            Column(
                modifier = Modifier
                    .heightIn(max = 420.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text("ARM64 UEFI Firmware Catalog (Not Bundled)", color = AccentCyan, fontWeight = FontWeight.SemiBold, fontSize = 12.sp)
                uefiCatalog.forEach { e ->
                    Column(modifier = Modifier.padding(vertical = 2.dp)) {
                        Text("${e.name} [${e.roleOrStatus}]", color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.Medium)
                        Text("License: ${e.license}", color = GoodGreen, fontSize = 10.sp)
                        Text(e.notes, color = MutedText, fontSize = 10.sp)
                    }
                }
                HorizontalDivider(color = CardBorder)
                Text("Software TPM 2.0 Research Catalog", color = AccentCyan, fontWeight = FontWeight.SemiBold, fontSize = 12.sp)
                tpmCatalog.forEach { e ->
                    Column(modifier = Modifier.padding(vertical = 2.dp)) {
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                            Text(e.name, color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.Medium, modifier = Modifier.weight(1f))
                            StatusChip(e.roleOrStatus)
                        }
                        Text("License: ${e.license}", color = GoodGreen, fontSize = 10.sp)
                        Text(e.notes, color = MutedText, fontSize = 10.sp)
                    }
                }
                HorizontalDivider(color = CardBorder)
                Text("Modular VMM Backend Status", color = AccentCyan, fontWeight = FontWeight.SemiBold, fontSize = 12.sp)
                vmmCapabilities.forEach { v ->
                    Column(modifier = Modifier.padding(vertical = 2.dp)) {
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                            Text(v.backendId, color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.Medium)
                            StatusChip(v.vmmStatus)
                        }
                        Text(v.architectureNote, color = MutedText, fontSize = 10.sp)
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("Close") } }
    )
}
