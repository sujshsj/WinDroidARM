package org.windroid.arm.vm

import org.windroid.arm.nativecore.BackendSnapshot
import org.windroid.arm.nativecore.NativeBridge
import org.windroid.arm.nativecore.VmConfiguration

data class VmControlResult(
    val ok: Boolean,
    val message: String
)

object VmController {
    fun validateLocally(config: VmConfiguration, totalRamBytes: Long, isArm64: Boolean): VmControlResult {
        if (!isArm64) {
            return VmControlResult(false, "Native Windows 11 ARM64 virtualization requires an ARM64 host device.")
        }
        if (config.vcpuCount !in 1..8) {
            return VmControlResult(false, "vCPU count must be between 1 and 8.")
        }
        if (config.memoryMb < 2048L) {
            return VmControlResult(false, "Windows 11 ARM64 requires at least 2048 MB guest RAM.")
        }
        val totalRamMb = totalRamBytes / (1024L * 1024L)
        if (totalRamMb > 0 && config.memoryMb > (totalRamMb * 3L) / 4L) {
            return VmControlResult(false, "Requested RAM (${config.memoryMb} MB) exceeds 75% of host memory (${totalRamMb} MB).")
        }
        if (config.diskSizeGb !in 20L..256L) {
            return VmControlResult(false, "Virtual disk size must be between 20 GB and 256 GB.")
        }
        if (!config.enableSecureBoot || !config.enableTpm2) {
            return VmControlResult(false, "Secure Boot and TPM 2.0 cannot be disabled (policy enforced).")
        }
        return VmControlResult(true, "Configuration valid.")
    }

    fun hasAccessibleBackend(backends: List<BackendSnapshot>): Boolean =
        backends.any { it.availability == "AVAILABLE" }

    fun startVm(config: VmConfiguration): VmControlResult {
        if (!NativeBridge.isLoaded) {
            return VmControlResult(false, "Native library not loaded: ${NativeBridge.loadError}")
        }
        val res = NativeBridge.nativeStartVm(
            vcpus = config.vcpuCount,
            memoryMb = config.memoryMb,
            diskGb = config.diskSizeGb,
            isoPath = config.isoPath,
            secureBoot = config.enableSecureBoot,
            tpm2 = config.enableTpm2,
            networking = config.enableNetworking,
            displayW = config.displayWidth,
            displayH = config.displayHeight
        )
        return VmControlResult(res == "OK", res)
    }

    fun pauseVm(): VmControlResult {
        if (!NativeBridge.isLoaded) return VmControlResult(false, "Native library not loaded.")
        val res = NativeBridge.nativePauseVm()
        return VmControlResult(res == "OK", res)
    }

    fun resumeVm(): VmControlResult {
        if (!NativeBridge.isLoaded) return VmControlResult(false, "Native library not loaded.")
        val res = NativeBridge.nativeResumeVm()
        return VmControlResult(res == "OK", res)
    }

    fun shutdownVm(): VmControlResult {
        if (!NativeBridge.isLoaded) return VmControlResult(false, "Native library not loaded.")
        val res = NativeBridge.nativeShutdownVm()
        return VmControlResult(res == "OK", res)
    }
}
