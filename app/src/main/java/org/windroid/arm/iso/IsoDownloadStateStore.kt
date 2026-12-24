package org.windroid.arm.iso

import android.content.Context

data class PersistedIsoDownload(
    val url: String = "",
    val fileName: String = "",
    val filePath: String = "",
    val totalBytes: Long = 0L,
    val downloadedBytes: Long = 0L,
    val etag: String = "",
    val userConfirmed: Boolean = false
)

/**
 * Persists resumable download metadata in app-private SharedPreferences so paused or
 * interrupted official ISO downloads can be resumed after app restarts.
 */
class IsoDownloadStateStore(context: Context) {
    private val prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)

    fun save(state: PersistedIsoDownload) {
        prefs.edit()
            .putString(KEY_URL, state.url)
            .putString(KEY_FILE_NAME, state.fileName)
            .putString(KEY_FILE_PATH, state.filePath)
            .putLong(KEY_TOTAL_BYTES, state.totalBytes)
            .putLong(KEY_DOWNLOADED_BYTES, state.downloadedBytes)
            .putString(KEY_ETAG, state.etag)
            .putBoolean(KEY_USER_CONFIRMED, state.userConfirmed)
            .apply()
    }

    fun load(): PersistedIsoDownload? {
        val url = prefs.getString(KEY_URL, null).orEmpty()
        val fileName = prefs.getString(KEY_FILE_NAME, null).orEmpty()
        val filePath = prefs.getString(KEY_FILE_PATH, null).orEmpty()
        if (url.isBlank() || fileName.isBlank()) return null
        return PersistedIsoDownload(
            url = url,
            fileName = fileName,
            filePath = filePath,
            totalBytes = prefs.getLong(KEY_TOTAL_BYTES, 0L),
            downloadedBytes = prefs.getLong(KEY_DOWNLOADED_BYTES, 0L),
            etag = prefs.getString(KEY_ETAG, null).orEmpty(),
            userConfirmed = prefs.getBoolean(KEY_USER_CONFIRMED, false)
        )
    }

    fun clear() {
        prefs.edit().clear().apply()
    }

    companion object {
        private const val PREFS_NAME = "windroid_iso_download_state"
        private const val KEY_URL = "url"
        private const val KEY_FILE_NAME = "file_name"
        private const val KEY_FILE_PATH = "file_path"
        private const val KEY_TOTAL_BYTES = "total_bytes"
        private const val KEY_DOWNLOADED_BYTES = "downloaded_bytes"
        private const val KEY_ETAG = "etag"
        private const val KEY_USER_CONFIRMED = "user_confirmed"
    }
}
