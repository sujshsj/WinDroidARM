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

    external fun nativeCreateVirtualDisk(path: String, sizeGb: Long, initGpt: Boolean): String
    external fun nativeInspectVirtualDisk(path: String): String
    external fun nativeInspectUefiFirmware(path: String, computeSha256: Boolean): String
    external fun nativePrepareNvramVars(templatePath: String, destPath: String, overwrite: Boolean): String
    external fun nativeProbeTpm(swtpmSocketPath: String): String
    external fun nativeEvaluateBootPreflight(
        vcpus: Int,
        memoryMb: Long,
        diskGb: Long,
        isoPath: String,
        diskPath: String,
        uefiCodePath: String,
        uefiVarsPath: String,
        swtpmSocketPath: String,
        secureBoot: Boolean,
        tpm2: Boolean,
        networking: Boolean,
        displayW: Int,
        displayH: Int
    ): String

    external fun nativeAnalyzeIsoBoot(path: String): String
    external fun nativeValidateVirtualDisk(path: String): String
    external fun nativeGetUefiFirmwareCatalogJson(): String
    external fun nativeGetSoftwareTpmCatalogJson(): String
    external fun nativeGetVmmCapabilitiesJson(): String
}
