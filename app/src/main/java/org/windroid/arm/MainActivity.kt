package org.windroid.arm

import android.Manifest
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.core.content.ContextCompat
import org.windroid.arm.diagnostics.LogExportManager
import org.windroid.arm.ui.DashboardScreen
import org.windroid.arm.ui.MainViewModel

class MainActivity : ComponentActivity() {
    private val viewModel: MainViewModel by viewModels()

    private val isoPicker = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            viewModel.importIso(uri)
        }
    }

    private val logExportLauncher = registerForActivityResult(
        ActivityResultContracts.CreateDocument("text/plain")
    ) { uri ->
        if (uri != null) {
            viewModel.exportLogsToUri(uri)
        }
    }

    private val uefiCodePicker = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            viewModel.importUefiFirmware(uri, isVarsTemplate = false)
        }
    }

    private val uefiVarsPicker = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            viewModel.importUefiFirmware(uri, isVarsTemplate = true)
        }
    }

    private val notificationPermLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { /* Download still runs even if user declines notifications. */ }

    private fun requestNotificationPermissionIfNeeded() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
            ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            notificationPermLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
    }

    private fun copyTextToClipboard(label: String, text: String) {
        val cm = getSystemService(Context.CLIPBOARD_SERVICE) as? ClipboardManager ?: return
        cm.setPrimaryClip(ClipData.newPlainText(label, text))
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            MaterialTheme(colorScheme = darkColorScheme()) {
                val state by viewModel.uiState.collectAsState()
                DashboardScreen(
                    state = state,
                    onScan = viewModel::scanDevice,
                    onCheckCompatibility = viewModel::checkCompatibility,
                    onImportIso = { isoPicker.launch(arrayOf("*/*")) },
                    onOpenOfficialBrowser = viewModel::openOfficialDownloadBrowser,
                    onIsoLinkCaptured = viewModel::onOfficialIsoLinkCaptured,
                    onDismissBrowser = { viewModel.setOfficialBrowser(false) },
                    onOpenDownloadDialog = { viewModel.setDownloadDialog(true) },
                    onOpenOfficialPage = viewModel::openOfficialMicrosoftPage,
                    onConfirmDownload = { url, fileName ->
                        requestNotificationPermissionIfNeeded()
                        viewModel.startConfirmedOfficialDownload(url, fileName)
                    },
                    onPauseDownload = viewModel::pauseIsoDownload,
                    onResumeDownload = {
                        requestNotificationPermissionIfNeeded()
                        viewModel.resumeIsoDownload()
                    },
                    onCancelDownload = viewModel::cancelIsoDownload,
                    onOpenVerifyDialog = { viewModel.setVerifyDialog(true) },
                    onVerifyIso = viewModel::verifyIso,
                    onOpenConfigDialog = { viewModel.setConfigDialog(true) },
                    onSaveConfig = viewModel::updateVmConfig,
                    onStartVm = viewModel::startWindowsVm,
                    onPauseVm = viewModel::pauseWindowsVm,
                    onResumeVm = viewModel::resumeWindowsVm,
                    onShutdownVm = viewModel::shutdownWindowsVm,
                    onToggleSurface = viewModel::toggleSurfacePreview,
                    onGraphicsStatus = viewModel::onGraphicsStatus,
                    onRefreshLogs = viewModel::refreshLogs,
                    onExportLogs = { logExportLauncher.launch(LogExportManager.suggestedFileName()) },
                    onShareLogs = {
                        viewModel.prepareShareLogFile { shareIntent ->
                            startActivity(Intent.createChooser(shareIntent, "Share WinDroid ARM Logcat"))
                        }
                    },
                    onCopyLogs = {
                        viewModel.getRedactedLogsSnapshot { text ->
                            copyTextToClipboard("WinDroid ARM Diagnostics", text)
                        }
                    },
                    onClearLogs = viewModel::clearLogs,
                    onRunPreflight = viewModel::runBootPreflightTest,
                    onAnalyzeIsoBoot = viewModel::analyzeIsoBootStructure,
                    onCreateGptDisk = viewModel::createSparseGptDisk,
                    onValidateGptDisk = viewModel::validateGptDisk,
                    onImportUefiCode = { uefiCodePicker.launch(arrayOf("*/*")) },
                    onImportUefiVars = { uefiVarsPicker.launch(arrayOf("*/*")) },
                    onOpenLaunchSpec = { viewModel.setLaunchSpecDialog(true) },
                    onDismissLaunchSpec = { viewModel.setLaunchSpecDialog(false) },
                    onOpenCatalog = { viewModel.setCatalogDialog(true) },
                    onDismissCatalog = { viewModel.setCatalogDialog(false) },
                    onCopyText = { label, text -> copyTextToClipboard(label, text) },
                    onDismissDownload = { viewModel.setDownloadDialog(false) },
                    onDismissVerify = { viewModel.setVerifyDialog(false) },
                    onDismissConfig = { viewModel.setConfigDialog(false) },
                    onDismissProfiles = { viewModel.setProfilesDialog(false) }
                )
            }
        }
    }
}
