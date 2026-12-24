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

data class PersistedIsoVerification(
    val fileName: String = "",
    val fileSizeBytes: Long = 0L,
    val fileLastModifiedMs: Long = 0L,
    val sha256Hex: String = "",
    val expectedSha256: String = "",
    val stateName: String = "",
    val volumeId: String = "",
    val publisherId: String = "",
    val hasIso9660: Boolean = false,
    val hasUdf: Boolean = false,
    val verifiedAtUtc: String = ""
) {
    fun matchesFile(name: String, sizeBytes: Long, lastModifiedMs: Long): Boolean =
        fileName == name && fileSizeBytes == sizeBytes && fileLastModifiedMs == lastModifiedMs && sha256Hex.length == 64
}

/**
 * Persists resumable download metadata AND completed ISO SHA-256 verification results
 * in app-private SharedPreferences so state survives app restarts safely.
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

    fun saveVerification(v: PersistedIsoVerification) {
        prefs.edit()
            .putString(KEY_V_FILE_NAME, v.fileName)
            .putLong(KEY_V_SIZE, v.fileSizeBytes)
            .putLong(KEY_V_MTIME, v.fileLastModifiedMs)
            .putString(KEY_V_SHA256, v.sha256Hex)
            .putString(KEY_V_EXPECTED, v.expectedSha256)
            .putString(KEY_V_STATE, v.stateName)
            .putString(KEY_V_VOLUME, v.volumeId)
            .putString(KEY_V_PUBLISHER, v.publisherId)
            .putBoolean(KEY_V_ISO9660, v.hasIso9660)
            .putBoolean(KEY_V_UDF, v.hasUdf)
            .putString(KEY_V_TIMESTAMP, v.verifiedAtUtc)
            .apply()
    }

    fun loadVerification(): PersistedIsoVerification? {
        val name = prefs.getString(KEY_V_FILE_NAME, null).orEmpty()
        val sha = prefs.getString(KEY_V_SHA256, null).orEmpty()
        if (name.isBlank() || sha.length != 64) return null
        return PersistedIsoVerification(
            fileName = name,
            fileSizeBytes = prefs.getLong(KEY_V_SIZE, 0L),
            fileLastModifiedMs = prefs.getLong(KEY_V_MTIME, 0L),
            sha256Hex = sha,
            expectedSha256 = prefs.getString(KEY_V_EXPECTED, null).orEmpty(),
            stateName = prefs.getString(KEY_V_STATE, null).orEmpty(),
            volumeId = prefs.getString(KEY_V_VOLUME, null).orEmpty(),
            publisherId = prefs.getString(KEY_V_PUBLISHER, null).orEmpty(),
            hasIso9660 = prefs.getBoolean(KEY_V_ISO9660, false),
            hasUdf = prefs.getBoolean(KEY_V_UDF, false),
            verifiedAtUtc = prefs.getString(KEY_V_TIMESTAMP, null).orEmpty()
        )
    }

    fun clearVerification() {
        prefs.edit()
            .remove(KEY_V_FILE_NAME)
            .remove(KEY_V_SIZE)
            .remove(KEY_V_MTIME)
            .remove(KEY_V_SHA256)
            .remove(KEY_V_EXPECTED)
            .remove(KEY_V_STATE)
            .remove(KEY_V_VOLUME)
            .remove(KEY_V_PUBLISHER)
            .remove(KEY_V_ISO9660)
            .remove(KEY_V_UDF)
            .remove(KEY_V_TIMESTAMP)
            .apply()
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
        private const val KEY_V_FILE_NAME = "v_file_name"
        private const val KEY_V_SIZE = "v_file_size"
        private const val KEY_V_MTIME = "v_file_mtime"
        private const val KEY_V_SHA256 = "v_sha256"
        private const val KEY_V_EXPECTED = "v_expected_sha256"
        private const val KEY_V_STATE = "v_state"
        private const val KEY_V_VOLUME = "v_volume_id"
        private const val KEY_V_PUBLISHER = "v_publisher_id"
        private const val KEY_V_ISO9660 = "v_has_iso9660"
        private const val KEY_V_UDF = "v_has_udf"
        private const val KEY_V_TIMESTAMP = "v_verified_at_utc"
    }
}
