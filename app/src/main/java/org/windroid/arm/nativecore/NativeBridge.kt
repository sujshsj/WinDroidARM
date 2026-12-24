package org.windroid.arm.nativecore

import android.view.Surface

object NativeBridge {
    val isLoaded: Boolean
    val loadError: String?

    init {
        var loaded = false
        var err: String? = null
        try {
            System.loadLibrary("windroid_jni")
            loaded = true
        } catch (t: Throwable) {
            err = "${t.javaClass.simpleName}: ${t.message}"
        }
        isLoaded = loaded
        loadError = err
    }

    external fun nativeScanAndEvaluate(
        storagePath: String,
        manufacturer: String,
        model: String,
        socName: String,
        board: String,
        primaryAbi: String,
        androidRelease: String,
        sdkInt: Int,
        totalRamBytes: Long,
        availRamBytes: Long,
        totalStorageBytes: Long,
        availStorageBytes: Long,
        avfManagePerm: Boolean,
        avfCustomPerm: Boolean
    ): String

    external fun nativeGetFullReportJson(): String
    external fun nativeGetCompatProfilesJson(): String

    external fun nativeInitGraphics(validation: Boolean): String
    external fun nativeAttachSurface(surface: Surface, width: Int, height: Int): String
    external fun nativeResizeSurface(width: Int, height: Int): String
    external fun nativeDetachSurface()
    external fun nativeRenderFrame(): String
    external fun nativeShutdownGraphics()

    external fun nativeStartVm(
        vcpus: Int,
        memoryMb: Long,
        diskGb: Long,
        isoPath: String,
        secureBoot: Boolean,
        tpm2: Boolean,
        networking: Boolean,
        displayW: Int,
        displayH: Int
    ): String

    external fun nativePauseVm(): String
    external fun nativeResumeVm(): String
    external fun nativeShutdownVm(): String

    external fun nativePushInput(
        type: Int,
        code: Int,
        x: Float,
        y: Float,
        modifiers: Int,
        tsMs: Long
    ): Boolean

    external fun nativeSetThermalState(level: Int)
    external fun nativeInspectIso(path: String, computeSha256: Boolean): String
    external fun nativeGetRecentLogs(maxEntries: Int): String
    external fun nativeClearLogs()
}
