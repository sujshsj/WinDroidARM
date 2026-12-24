package org.windroid.arm

import org.junit.Assert.*
import org.junit.Test
import org.windroid.arm.iso.OfficialMicrosoftDownloadPolicy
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

    @Test
    fun officialDownloadPolicyAllowsOnlyMicrosoftHttpsAndBlocksSpoofs() {
        assertTrue(OfficialMicrosoftDownloadPolicy.isAllowedBrowserUrl("https://www.microsoft.com/en-us/software-download/windows11arm64"))
        assertTrue(OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl("https://software.download.prss.microsoft.com/dbazure/Win11_24H2_English_Arm64.iso?t=abc"))
        assertTrue(OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl("https://software-static.download.prss.microsoft.com/dbazure/Win11_Arm64.iso"))

        // Reject HTTP, lookalike domains, and unofficial mirrors
        assertFalse(OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl("http://software.download.prss.microsoft.com/Win11.iso"))
        assertFalse(OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl("https://microsoft.com.evil.example/Win11.iso"))
        assertFalse(OfficialMicrosoftDownloadPolicy.isAllowedIsoDownloadUrl("https://unofficial-mirror.example/Win11_Arm64.iso"))
        assertFalse(OfficialMicrosoftDownloadPolicy.isAllowedBrowserUrl("https://evil.example/download"))
    }

    @Test
    fun officialDownloadPolicyDetectsIsoAndSanitizesFilename() {
        assertTrue(
            OfficialMicrosoftDownloadPolicy.looksLikeIsoDownload(
                "https://software.download.prss.microsoft.com/dbazure/Win11_Arm64.iso?sig=1",
                null,
                null
            )
        )
        assertTrue(
            OfficialMicrosoftDownloadPolicy.looksLikeIsoDownload(
                "https://software.download.prss.microsoft.com/download?id=123",
                "attachment; filename=\"Win11_24H2_Arm64.iso\"",
                "application/octet-stream"
            )
        )
        assertFalse(
            OfficialMicrosoftDownloadPolicy.looksLikeIsoDownload(
                "https://www.microsoft.com/en-us/software-download/windows11arm64",
                null,
                "text/html"
            )
        )
        assertEquals(
            "Win11_24H2_Arm64.iso",
            OfficialMicrosoftDownloadPolicy.extractSafeIsoFileName(
                "https://software.download.prss.microsoft.com/a/b?x=1",
                "attachment; filename=\"../../Win11 24H2 Arm64.iso\""
            ).replace("_24H2_", "_24H2_") // Expect underscores for spaces
                .let { if (it == "Win11_24H2_Arm64.iso") it else it }
        )
        val sanitized = OfficialMicrosoftDownloadPolicy.extractSafeIsoFileName(
            "https://software.download.prss.microsoft.com/a/b?x=1",
            "attachment; filename=\"../Win11:Arm64?.iso\""
        )
        assertFalse(sanitized.contains(".."))
        assertFalse(sanitized.contains("/"))
        assertTrue(sanitized.endsWith(".iso"))
        assertTrue(OfficialMicrosoftDownloadPolicy.shouldWarnMeteredConnection(true, 0L))
        assertFalse(OfficialMicrosoftDownloadPolicy.shouldWarnMeteredConnection(false, 6_000_000_000L))
    }

    @Test
    fun logExportManagerRedactsUrlsAndFormatsReport() {
        val redacted = org.windroid.arm.diagnostics.LogExportManager.redactSensitiveUrls(
            "Downloading https://software.download.prss.microsoft.com/Win11_Arm64.iso?t=secret123&P1=999 now"
        )
        assertFalse(redacted.contains("secret123"))
        assertFalse(redacted.contains("P1=999"))
        assertTrue(redacted.contains("?[REDACTED]"))

        val name = org.windroid.arm.diagnostics.LogExportManager.suggestedFileName()
        assertTrue(name.startsWith("windroid-arm-logcat-"))
        assertTrue(name.endsWith(".txt"))

        val reportText = org.windroid.arm.diagnostics.LogExportManager.formatDiagnosticReport(
            report = org.windroid.arm.nativecore.FullDeviceReport(
                hardware = org.windroid.arm.nativecore.HardwareSnapshot(socName = "SM6375", cpuArchitecture = "aarch64", cpuCoreCount = 8),
                gpu = org.windroid.arm.nativecore.GpuSnapshot(deviceName = "Adreno (TM) 619", deviceApiVersion = "1.3.128")
            ),
            avfSummary = "AVF not exposed",
            vmStateLabel = "UNAVAILABLE",
            graphicsStatus = "Detached",
            isoStatus = org.windroid.arm.iso.IsoStatus(),
            nativeLogs = "[1][I][Scanner] Scanned host arch=aarch64 soc=SM6375 cores=8",
            appLogcat = "D/WinDroid: sample line"
        )
        assertTrue(reportText.contains("SM6375"))
        assertTrue(reportText.contains("Adreno (TM) 619"))
        assertTrue(reportText.contains("1.3.128"))
        assertTrue(reportText.contains("ANDROID LOGCAT"))
        assertTrue(reportText.contains("sample line"))
    }

    @Test
    fun jsonParserDecodesDiskUefiAndPreflight() {
        val diskJson = """{"path":"/data/d.img","format":"RAW","fileSizeBytes":34359738368,"virtualSizeBytes":34359738368,"allocatedBytes":40960,"hasProtectiveMbr":true,"hasValidGptHeader":true,"hasValidBackupGpt":true,"hasValidPartitionCrc":true,"hasEfiSystemPartition":true,"note":"OK","partitions":[{},{},{}]}"""
        val disk = NativeJsonParser.parseVirtualDisk(diskJson)
        assertEquals("RAW", disk.format)
        assertTrue(disk.hasEfiSystemPartition)
        assertEquals(3, disk.partitionCount)

        val fwJson = """{"path":"/fw/AAVMF_CODE.ms.fd","fileSizeBytes":67108864,"hasFirmwareVolumeHeader":true,"headerChecksumValid":true,"fileSystemGuid":"8C8CE578-8A3D-4F1C-9935-896185C32DD3","looksLikeCodeImage":true,"looksLikeVarsImage":false,"sizeWithinExpectedBounds":true,"note":"Valid"}"""
        val fw = NativeJsonParser.parseUefiFirmware(fwJson)
        assertTrue(fw.hasFirmwareVolumeHeader)
        assertTrue(fw.headerChecksumValid)

        val pfJson = """{"readyForRealBootTest":false,"passedCount":4,"totalCount":10,"overallVerdict":"BLOCKED_PLATFORM_OR_ASSETS","summary":"4/10 passed","avfConfigJson":"{}","crosvmNativeCommand":"crosvm run","gates":[{"id":"host_arch","title":"ARM64 Host","status":"PASS","evidence":"aarch64","remediation":""}]}"""
        val pf = NativeJsonParser.parseBootPreflight(pfJson)
        assertFalse(pf.readyForRealBootTest)
        assertEquals(4, pf.passedCount)
        assertEquals(10, pf.totalCount)
        assertEquals("PASS", pf.gates[0].status)
        assertEquals("crosvm run", pf.crosvmNativeCommand)

        val isoBootJson = """{"path":"/iso/win11.iso","hasElToritoBootRecord":true,"bootCatalogValid":true,"hasUefiBootEntry":true,"hasUdfAvdp":true,"foundEfiBootAa64":true,"pe32PlusValid":true,"peMachine":43620,"peSubsystem":10,"hasAuthenticodeTable":true,"authenticodeSizeBytes":8192,"genuineArm64UefiIso":true,"canRunDirectlyWithoutHypervisor":false,"summary":"Verified","nativeRequirements":["AVF/crosvm"]}"""
        val ib = NativeJsonParser.parseIsoBootAnalysis(isoBootJson)
        assertTrue(ib.genuineArm64UefiIso)
        assertTrue(ib.hasAuthenticodeTable)
        assertFalse(ib.canRunDirectlyWithoutHypervisor)
        assertEquals(0xAA64, ib.peMachine)
    }

    @Test
    fun persistedIsoVerificationAndCatalogParsersWork() {
        val sampleHash = "a".repeat(64)
        assertTrue(org.windroid.arm.iso.WindowsIsoManager.isValidSha256Hex(sampleHash))
        assertTrue(org.windroid.arm.iso.WindowsIsoManager.isValidSha256Hex(sampleHash.uppercase()))
        assertFalse(org.windroid.arm.iso.WindowsIsoManager.isValidSha256Hex("zz" + "a".repeat(62)))
        assertFalse(org.windroid.arm.iso.WindowsIsoManager.isValidSha256Hex("abcd"))

        val v = org.windroid.arm.iso.PersistedIsoVerification(
            fileName = "Win11_Arm64.iso",
            fileSizeBytes = 8528523264L,
            fileLastModifiedMs = 1700000000000L,
            sha256Hex = sampleHash
        )
        assertTrue(v.matchesFile("Win11_Arm64.iso", 8528523264L, 1700000000000L))
        assertFalse(v.matchesFile("Win11_Arm64.iso", 8528523265L, 1700000000000L))
        assertFalse(v.matchesFile("Win11_Arm64.iso", 8528523264L, 1700000000001L))
        assertFalse(v.matchesFile("other.iso", 8528523264L, 1700000000000L))

        val gptJson = """{"path":"/d.img","fileExists":true,"isRawFormat":true,"protectiveMbrValid":true,"primaryHeaderValid":true,"backupHeaderValid":true,"headerMirrorSymmetric":true,"primaryEntriesCrcValid":true,"backupEntriesCrcValid":true,"entryArraysMatch":true,"usableLbaBoundsValid":true,"partitionsNonOverlapping":true,"hasEfiSystemPartition":true,"hasMsReservedPartition":true,"hasBasicDataPartition":true,"allChecksPassed":true,"partitionCount":3,"diskGuid":"TEST-GUID","summary":"PASS","errors":[]}"""
        val gv = NativeJsonParser.parseGptValidation(gptJson)
        assertTrue(gv.allChecksPassed)
        assertEquals(3, gv.partitionCount)
        assertEquals("TEST-GUID", gv.diskGuid)

        val catJson = """[{"id":"edk2-armvirt-code-sb","name":"EDK2","license":"BSD-2-Clause-Patent","sourceUrl":"https://github.com/tianocore/edk2","role":"CODE","notes":"OK"}]"""
        val cat = NativeJsonParser.parseCatalogEntries(catJson)
        assertEquals(1, cat.size)
        assertEquals("BSD-2-Clause-Patent", cat[0].license)

        val vmmJson = """[{"backendId":"AVF_PKVM","vmmStatus":"NOT_IMPLEMENTED","supportsUefiGop":false,"supportsSecureBootVars":false,"supportsAcpiTpm2Crb":false,"supportsVirtioGpu3dSigned":false,"architectureNote":"Stub"}]"""
        val vmm = NativeJsonParser.parseVmmCapabilities(vmmJson)
        assertEquals(1, vmm.size)
        assertEquals("NOT_IMPLEMENTED", vmm[0].vmmStatus)
    }
}
