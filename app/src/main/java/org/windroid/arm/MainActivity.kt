package org.windroid.arm

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import org.windroid.arm.ui.DashboardScreen
import org.windroid.arm.ui.MainViewModel

class MainActivity : ComponentActivity() {
    private val viewModel: MainViewModel by viewModels()

    private val isoPicker = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            viewModel.importIso(uri)
        }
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
                    onOpenDownloadDialog = { viewModel.setDownloadDialog(true) },
                    onOpenOfficialPage = viewModel::openOfficialMicrosoftPage,
                    onConfirmDownload = viewModel::startConfirmedOfficialDownload,
                    onPauseDownload = viewModel::pauseIsoDownload,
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
                    onClearLogs = viewModel::clearLogs,
                    onDismissDownload = { viewModel.setDownloadDialog(false) },
                    onDismissVerify = { viewModel.setVerifyDialog(false) },
                    onDismissConfig = { viewModel.setConfigDialog(false) },
                    onDismissProfiles = { viewModel.setProfilesDialog(false) }
                )
            }
        }
    }
}
