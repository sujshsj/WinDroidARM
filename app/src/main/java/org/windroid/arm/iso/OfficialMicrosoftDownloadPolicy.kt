package org.windroid.arm.iso

import java.net.URI

/**
 * Strict security and policy checks for Windows 11 ARM64 ISO downloads.
 * Only official Microsoft HTTPS origins are permitted; never uses unofficial mirrors.
 */
object OfficialMicrosoftDownloadPolicy {
    const val OFFICIAL_PAGE_URL = "https://www.microsoft.com/en-us/software-download/windows11arm64"

    private val ALLOWED_EXACT_HOSTS = setOf(
        "microsoft.com",
        "www.microsoft.com",
        "software.download.prss.microsoft.com",
        "software-static.download.prss.microsoft.com",
        "software-download.microsoft.com",
        "login.microsoftonline.com"
    )

    private val ALLOWED_SUFFIXES = listOf(
        ".microsoft.com",
        ".microsoftonline.com",
        ".msftauth.net",
        ".msftconnecttest.com"
    )

    // Hosts strictly allowed to serve the final multi-GB .iso binary payload.
    private val ALLOWED_ISO_DOWNLOAD_SUFFIXES = listOf(
        ".microsoft.com",
        ".microsoftonline.com"
    )

    fun isAllowedBrowserUrl(rawUrl: String): Boolean {
        val uri = runCatching { URI(rawUrl.trim()) }.getOrNull() ?: return false
        if (!"https".equals(uri.scheme, ignoreCase = true)) return false
        val host = uri.host?.lowercase() ?: return false
        if (host in ALLOWED_EXACT_HOSTS) return true
        return ALLOWED_SUFFIXES.any { host.endsWith(it) }
    }

    fun isAllowedIsoDownloadUrl(rawUrl: String): Boolean {
        val uri = runCatching { URI(rawUrl.trim()) }.getOrNull() ?: return false
        if (!"https".equals(uri.scheme, ignoreCase = true)) return false
        val host = uri.host?.lowercase() ?: return false
        if (host == "software.download.prss.microsoft.com" ||
            host == "software-static.download.prss.microsoft.com" ||
            host == "software-download.microsoft.com"
        ) {
            return true
        }
        return ALLOWED_ISO_DOWNLOAD_SUFFIXES.any { host.endsWith(it) }
    }

    fun looksLikeIsoDownload(rawUrl: String, contentDisposition: String?, mimeType: String?): Boolean {
        val uri = runCatching { URI(rawUrl.trim()) }.getOrNull()
        val path = uri?.path?.lowercase().orEmpty()
        val disp = contentDisposition?.lowercase().orEmpty()
        val mime = mimeType?.lowercase().orEmpty()
        return path.endsWith(".iso") ||
            disp.contains(".iso") ||
            mime.contains("iso9660") ||
            mime.contains("x-iso-image") ||
            mime.contains("cd-image")
    }

    fun extractSafeIsoFileName(rawUrl: String, contentDisposition: String?): String {
        val fromDisp = contentDisposition?.let { cd ->
            Regex("""filename\*?=(?:UTF-8'')?"?([^";\r\n]+)"?""", RegexOption.IGNORE_CASE)
                .find(cd)?.groupValues?.getOrNull(1)
        }
        val fromPath = runCatching {
            URI(rawUrl.trim()).path?.substringAfterLast('/')
        }.getOrNull()

        val rawCandidate = listOfNotNull(fromDisp, fromPath)
            .firstOrNull { it.isNotBlank() && it.lowercase().endsWith(".iso") }
            ?: "Win11_ARM64_Official.iso"

        val sanitized = rawCandidate
            .substringAfterLast('/')
            .substringAfterLast('\\')
            .replace(Regex("[^A-Za-z0-9._-]"), "_")
            .trim('.', '_')
        return when {
            sanitized.isBlank() -> "Win11_ARM64_Official.iso"
            sanitized.lowercase().endsWith(".iso") -> sanitized
            else -> "$sanitized.iso"
        }
    }

    fun shouldWarnMeteredConnection(isMetered: Boolean, totalBytes: Long): Boolean {
        return isMetered && (totalBytes == 0L || totalBytes >= 500L * 1024L * 1024L)
    }
}
