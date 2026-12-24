package org.windroid.arm.device

import android.app.ActivityManager
import android.content.Context
import android.os.Build
import android.os.Environment
import android.os.StatFs
import org.windroid.arm.vm.AvfRuntimeProbe

data class AndroidDeviceFacts(
    val storagePath: String,
    val manufacturer: String,
    val model: String,
    val socName: String,
    val board: String,
    val primaryAbi: String,
    val androidRelease: String,
    val sdkInt: Int,
    val totalRamBytes: Long,
    val availRamBytes: Long,
    val totalStorageBytes: Long,
    val availStorageBytes: Long,
    val avfManagePerm: Boolean,
    val avfCustomPerm: Boolean
)

class DeviceInfoCollector(private val context: Context) {
    fun collect(): AndroidDeviceFacts {
        val am = context.getSystemService(Context.ACTIVITY_SERVICE) as? ActivityManager
        val memInfo = ActivityManager.MemoryInfo()
        am?.getMemoryInfo(memInfo)

        val storageDir = context.getExternalFilesDir(null) ?: context.filesDir ?: Environment.getDataDirectory()
        val statFs = StatFs(storageDir.absolutePath)
        val totalStorage = statFs.totalBytes
        val availStorage = statFs.availableBytes

        val soc = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            Build.SOC_MODEL.takeIf { it.isNotBlank() && it != Build.UNKNOWN } ?: Build.HARDWARE
        } else {
            Build.HARDWARE
        }

        val avfProbe = AvfRuntimeProbe.probe(context)

        return AndroidDeviceFacts(
            storagePath = storageDir.absolutePath,
            manufacturer = Build.MANUFACTURER ?: "Unknown",
            model = Build.MODEL ?: "Unknown",
            socName = soc ?: "Unknown",
            board = Build.BOARD ?: "",
            primaryAbi = Build.SUPPORTED_ABIS.firstOrNull() ?: "unknown",
            androidRelease = Build.VERSION.RELEASE ?: "Unknown",
            sdkInt = Build.VERSION.SDK_INT,
            totalRamBytes = memInfo.totalMem,
            availRamBytes = memInfo.availMem,
            totalStorageBytes = totalStorage,
            availStorageBytes = availStorage,
            avfManagePerm = avfProbe.hasManagePermission,
            avfCustomPerm = avfProbe.hasCustomVmPermission
        )
    }
}
