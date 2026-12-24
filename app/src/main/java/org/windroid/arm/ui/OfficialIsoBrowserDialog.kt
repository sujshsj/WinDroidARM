package org.windroid.arm.ui

import android.annotation.SuppressLint
import android.graphics.Bitmap
import android.webkit.WebChromeClient
import android.webkit.WebResourceRequest
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Lock
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import org.windroid.arm.iso.OfficialMicrosoftDownloadPolicy

data class InterceptedIsoDownload(
    val url: String,
    val suggestedFileName: String,
    val contentLength: Long
)

/**
 * In-app browser locked strictly to official Microsoft HTTPS origins.
 * The user completes Microsoft's own interactive selection/verification normally;
 * as soon as they tap Microsoft's ISO download button, setDownloadListener captures
 * the official expiring link directly into WinDroid ARM's confirmation sheet (no copy-paste).
 */
@SuppressLint("SetJavaScriptEnabled")
@Composable
fun OfficialIsoBrowserDialog(
    onIsoLinkCaptured: (InterceptedIsoDownload) -> Unit,
    onDismiss: () -> Unit
) {
    var currentUrl by remember { mutableStateOf(OfficialMicrosoftDownloadPolicy.OFFICIAL_PAGE_URL) }
    var isLoading by remember { mutableStateOf(true) }
    var blockedHostMessage by remember { mutableStateOf<String?>(null) }
    var webViewRef by remember { mutableStateOf<WebView?>(null) }

    Dialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(usePlatformDefaultWidth = false)
    ) {
        Surface(
            modifier = Modifier
                .fillMaxSize()
                .padding(8.dp),
            color = Color(0xFF0E1520),
            shape = MaterialTheme.shapes.medium
        ) {
            Column(modifier = Modifier.fillMaxSize()) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Color(0xFF131B26))
                        .padding(horizontal = 12.dp, vertical = 10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Icon(Icons.Default.Lock, contentDescription = null, tint = Color(0xFF2ED5A7), modifier = Modifier.size(16.dp))
                    Spacer(Modifier.width(6.dp))
                    Column(modifier = Modifier.weight(1f)) {
                        Text("Official Microsoft Download", color = Color.White, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
                        Text(currentUrl.take(60), color = Color(0xFF91A3B8), fontSize = 10.sp, maxLines = 1)
                    }
                    IconButton(onClick = { webViewRef?.reload() }) {
                        Icon(Icons.Default.Refresh, contentDescription = "Reload", tint = Color(0xFF22B8CF))
                    }
                    IconButton(onClick = onDismiss) {
                        Icon(Icons.Default.Close, contentDescription = "Close", tint = Color.White)
                    }
                }

                if (isLoading) {
                    LinearProgressIndicator(modifier = Modifier.fillMaxWidth(), color = Color(0xFF22B8CF))
                }

                Text(
                    text = "Select your Windows 11 ARM64 edition & language below. When you tap Microsoft's Download button, WinDroid ARM will automatically catch the link and ask you to confirm the multi-GB download.",
                    color = Color(0xFFBFD4E8),
                    fontSize = 11.sp,
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Color(0xFF162435))
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                )

                blockedHostMessage?.let { msg ->
                    Text(
                        text = msg,
                        color = Color(0xFFF5B041),
                        fontSize = 11.sp,
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(Color(0xFF2B2111))
                            .padding(horizontal = 12.dp, vertical = 6.dp)
                    )
                }

                AndroidView(
                    modifier = Modifier
                        .fillMaxWidth()
                        .weight(1f),
                    factory = { ctx ->
                        WebView(ctx).apply {
                            settings.javaScriptEnabled = true
                            settings.domStorageEnabled = true
                            settings.setSupportZoom(true)
                            settings.builtInZoomControls = true
                            settings.displayZoomControls = false
                            settings.allowFileAccess = false
                            settings.allowContentAccess = false

                            webChromeClient = object : WebChromeClient() {
                                override fun onProgressChanged(view: WebView?, newProgress: Int) {
                                    isLoading = newProgress < 100
                                }
                            }

                            webViewClient = object : WebViewClient() {
                                override fun onPageStarted(view: WebView?, url: String?, favicon: Bitmap?) {
                                    if (url != null) currentUrl = url
                                    isLoading = true
                                }

                                override fun onPageFinished(view: WebView?, url: String?) {
                                    if (url != null) currentUrl = url
                                    isLoading = false
                                }

                                override fun shouldOverrideUrlLoading(view: WebView?, request: WebResourceRequest?): Boolean {
                                    val target = request?.url?.toString().orEmpty()
                                    if (OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl(target) &&
                                        OfficialMicrosoftDownloadPolicy.looksLikeIsoDownload(target, null, null)
                                    ) {
                                        val fileName = OfficialMicrosoftDownloadPolicy.extractSafeIsoFileName(target, null)
                                        onIsoLinkCaptured(InterceptedIsoDownload(target, fileName, 0L))
                                        return true
                                    }
                                    return if (OfficialMicrosoftDownloadPolicy.isAllowedBrowserUrl(target)) {
                                        blockedHostMessage = null
                                        false
                                    } else {
                                        blockedHostMessage = "Blocked navigation outside official Microsoft HTTPS domains."
                                        true
                                    }
                                }
                            }

                            setDownloadListener { url, _, contentDisposition, mimeType, contentLength ->
                                if (OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl(url) &&
                                    OfficialMicrosoftDownloadPolicy.looksLikeIsoDownload(url, contentDisposition, mimeType)
                                ) {
                                    val fileName = OfficialMicrosoftDownloadPolicy.extractSafeIsoFileName(url, contentDisposition)
                                    onIsoLinkCaptured(InterceptedIsoDownload(url, fileName, contentLength.coerceAtLeast(0L)))
                                } else {
                                    blockedHostMessage = "Ignored non-official or non-ISO download link."
                                }
                            }

                            loadUrl(OfficialMicrosoftDownloadPolicy.OFFICIAL_PAGE_URL)
                            webViewRef = this
                        }
                    },
                    onRelease = { wv ->
                        wv.stopLoading()
                        wv.destroy()
                    }
                )
            }
        }
    }
}
