package org.windroid.arm

import org.junit.Assert.*
import org.junit.Test
import org.windroid.arm.nativecore.BackendSnapshot
import org.windroid.arm.nativecore.NativeJsonParser
import org.windroid.arm.nativecore.VmConfiguration
import org.windroid.arm.vm.VmController

class VmAndIsoUnitTest {
    @Test
    fun validateVmConfigEnforcesArm64AndSecurityPolicy() {
        val cfg = VmConfiguration(vcpuCount = 2, memoryMb = 4096, diskSizeGb = 32)
        val ok = VmController.validateLocally(cfg, 12L * 1024 * 1024 * 1024, isArm64 = true)
        assertTrue(ok.ok)

        val nonArm = VmController.validateLocally(cfg, 12L * 1024 * 1024 * 1024, isArm64 = false)
        assertFalse(nonArm.ok)

        val noSb = VmController.validateLocally(cfg.copy(enableSecureBoot = false), 12L * 1024 * 1024 * 1024, isArm64 = true)
        assertFalse(noSb.ok)

        val noTpm = VmController.validateLocally(cfg.copy(enableTpm2 = false), 12L * 1024 * 1024 * 1024, isArm64 = true)
        assertFalse(noTpm.ok)

        val overRam = VmController.validateLocally(cfg.copy(memoryMb = 10240), 12L * 1024 * 1024 * 1024, isArm64 = true)
        assertFalse(overRam.ok)
    }

    @Test
    fun hasAccessibleBackendRequiresExplicitAvailable() {
        val none = listOf(
            BackendSnapshot(type = "AVF_PKVM", availability = "HARDWARE_ONLY_NO_PERMISSION"),
            BackendSnapshot(type = "USERSPACE_ARM64", availability = "NOT_IMPLEMENTED")
        )
        assertFalse(VmController.hasAccessibleBackend(none))

        val one = none + BackendSnapshot(type = "DIRECT_KVM", availability = "AVAILABLE")
        assertTrue(VmController.hasAccessibleBackend(one))
    }

    @Test
    fun jsonParserDecodesNativeFullReport() {
        val json = """
            {
              "hardware": {"manufacturer":"Test","model":"ARMPhone","socName":"SM8650","chipsetVendor":"Qualcomm","cpuArchitecture":"arm64-v8a","isArm64":true,"cpuCoreCount":8,"totalRamBytes":12884901888,"availableRamBytes":6442450944,"totalStorageBytes":100000000000,"availableStorageBytes":50000000000},
              "gpu": {"vulkanLibraryLoaded":true,"vulkanSupported":true,"instanceApiVersion":"1.3.0","deviceApiVersion":"1.3.275","deviceName":"Adreno 750","vendorName":"Qualcomm (Adreno)","deviceType":"INTEGRATED_GPU","hasGraphicsQueue":true,"hasSwapchainExtension":true,"extensionCount":120},
              "compatibility": {"hostHardwareStatus":"HARDWARE_CAPABLE","hostGraphicsStatus":"BACKEND_ACCESSIBLE","virtualizationStatus":"HARDWARE_CAPABLE","windowsBootStatus":"UNKNOWN","guestGpuAccelStatus":"UNKNOWN","recommendedBackend":"NONE","matchedProfileId":"qualcomm-snapdragon-8gen-avf","matchedFamily":"Qualcomm Snapdragon","summary":"Blocked","blockers":["No permission"],"recommendations":[],"evidence":[]},
              "backends": [{"type":"AVF_PKVM","name":"AVF","availability":"HARDWARE_ONLY_NO_PERMISSION","capabilityStatus":"HARDWARE_CAPABLE","reason":"Missing permission","missingPrerequisites":["MANAGE_VIRTUAL_MACHINE"]}],
              "performance": {"framesPresented":0,"framesDropped":0,"avgFrameTimeMs":0.0,"p95FrameTimeMs":0.0,"measuredFps":0.0,"targetFpsCap":60,"thermalState":"NORMAL","recommendedVcpuCount":6}
            }
        """.trimIndent()
        val parsed = NativeJsonParser.parseFullReport(json)
        assertTrue(parsed.hardware.isArm64)
        assertEquals("SM8650", parsed.hardware.socName)
        assertEquals("UNKNOWN", parsed.compatibility.windowsBootStatus)
        assertEquals("UNKNOWN", parsed.compatibility.guestGpuAccelStatus)
        assertEquals(1, parsed.backends.size)
        assertEquals("HARDWARE_ONLY_NO_PERMISSION", parsed.backends[0].availability)
    }
}
