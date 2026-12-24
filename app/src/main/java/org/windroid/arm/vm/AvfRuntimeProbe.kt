package org.windroid.arm.vm

import android.content.Context
import android.content.pm.PackageManager
import android.os.Build

data class AvfProbeResult(
    val apiClassPresent: Boolean,
    val systemServicePresent: Boolean,
    val hasManagePermission: Boolean,
    val hasCustomVmPermission: Boolean,
    val summary: String
)

/**
 * Safely probes Android Virtualization Framework (@SystemApi) using reflection and public
 * checkSelfPermission checks — never bypasses hidden API restrictions or security boundaries.
 */
object AvfRuntimeProbe {
    const val PERM_MANAGE_VM = "android.permission.MANAGE_VIRTUAL_MACHINE"
    const val PERM_USE_CUSTOM_VM = "android.permission.USE_CUSTOM_VIRTUAL_MACHINE"

    fun probe(context: Context): AvfProbeResult {
        val hasManage = context.checkSelfPermission(PERM_MANAGE_VM) == PackageManager.PERMISSION_GRANTED
        val hasCustom = context.checkSelfPermission(PERM_USE_CUSTOM_VM) == PackageManager.PERMISSION_GRANTED

        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
            return AvfProbeResult(
                apiClassPresent = false,
                systemServicePresent = false,
                hasManagePermission = hasManage,
                hasCustomVmPermission = hasCustom,
                summary = "Android ${Build.VERSION.RELEASE} predates AVF (requires Android 13+)."
            )
        }

        val apiClass = try {
            Class.forName("android.system.virtualmachine.VirtualMachineManager")
        } catch (_: Throwable) {
            null
        }

        val hasVirtFeature = try {
            context.packageManager.hasSystemFeature("android.software.virtualization_framework")
        } catch (_: Throwable) {
            false
        }

        val service = try {
            context.getSystemService("virtualization")
        } catch (_: Throwable) {
            null
        }

        val summary = when {
            apiClass == null -> "AVF VirtualMachineManager class not exposed on this OS image."
            !hasManage || !hasCustom ->
                "AVF API class detected (feature=$hasVirtFeature), but normal APK lacks MANAGE_VIRTUAL_MACHINE / USE_CUSTOM_VIRTUAL_MACHINE."
            service == null ->
                "AVF permissions granted, but virtualization system service is unavailable (feature=$hasVirtFeature)."
            else ->
                "AVF service reachable (feature=$hasVirtFeature). Windows 11 ARM64 still requires native UEFI Secure Boot + TPM 2.0 guest profile."
        }

        return AvfProbeResult(
            apiClassPresent = apiClass != null,
            systemServicePresent = service != null,
            hasManagePermission = hasManage,
            hasCustomVmPermission = hasCustom,
            summary = summary
        )
    }
}
