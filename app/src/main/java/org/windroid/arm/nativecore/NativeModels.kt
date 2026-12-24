package org.windroid.arm.nativecore

import org.json.JSONArray
import org.json.JSONObject

data class HardwareSnapshot(
    val manufacturer: String = "",
    val model: String = "",
    val socName: String = "",
    val chipsetVendor: String = "",
    val cpuArchitecture: String = "",
    val isArm64: Boolean = false,
    val cpuCoreCount: Int = 0,
    val hasVirtExtensions: Boolean = false,
    val androidVersion: String = "",
    val apiLevel: Int = 0,
    val kernelVersion: String = "",
    val totalRamBytes: Long = 0,
    val availableRamBytes: Long = 0,
    val totalStorageBytes: Long = 0,
    val availableStorageBytes: Long = 0,
    val hasDevKvm: Boolean = false,
    val devKvmErrno: Int = 0,
    val hasDevGunyah: Boolean = false,
    val devGunyahErrno: Int = 0,
    val hasDevGzvm: Boolean = false,
    val devGzvmErrno: Int = 0,
    val hypervisorProperty: String = "",
    val hypervisorVmSupported: Boolean = false,
    val avfApexPresent: Boolean = false,
    val avfManagePermission: Boolean = false,
    val avfCustomVmPermission: Boolean = false,
    val limitations: List<String> = emptyList()
)

data class GpuSnapshot(
    val vulkanLibraryLoaded: Boolean = false,
    val vulkanSupported: Boolean = false,
    val instanceApiVersion: String = "0.0.0",
    val deviceApiVersion: String = "0.0.0",
    val deviceName: String = "Unknown",
    val vendorName: String = "Unknown",
    val deviceType: String = "UNKNOWN",
    val maxImageDimension2D: Int = 0,
    val hasGraphicsQueue: Boolean = false,
    val hasSwapchainExtension: Boolean = false,
    val hasAndroidSurfaceExtension: Boolean = false,
    val hasAhbExternalMemory: Boolean = false,
    val extensionCount: Int = 0,
    val errorDetail: String = ""
)

data class BackendSnapshot(
    val type: String = "NONE",
    val name: String = "",
    val availability: String = "NOT_AVAILABLE",
    val capabilityStatus: String = "UNKNOWN",
    val supportsUefi: Boolean = false,
    val supportsSecureBoot: Boolean = false,
    val supportsTpm2: Boolean = false,
    val supportsGuest3d: Boolean = false,
    val reason: String = "",
    val missingPrerequisites: List<String> = emptyList()
)

data class CompatibilitySnapshot(
    val hostHardwareStatus: String = "UNKNOWN",
    val hostGraphicsStatus: String = "UNKNOWN",
    val virtualizationStatus: String = "UNKNOWN",
    val windowsBootStatus: String = "UNKNOWN",
    val guestGpuAccelStatus: String = "UNKNOWN",
    val recommendedBackend: String = "NONE",
    val matchedProfileId: String = "",
    val matchedFamily: String = "",
    val summary: String = "",
    val meetsMinimumArm64: Boolean = false,
    val meetsMinimumRam: Boolean = false,
    val meetsMinimumStorage: Boolean = false,
    val meetsHostVulkan: Boolean = false,
    val blockers: List<String> = emptyList(),
    val recommendations: List<String> = emptyList(),
    val evidence: List<String> = emptyList()
)

data class PerformanceMetrics(
    val framesPresented: Long = 0,
    val framesDropped: Long = 0,
    val avgFrameTimeMs: Double = 0.0,
    val p95FrameTimeMs: Double = 0.0,
    val measuredFps: Double = 0.0,
    val targetFpsCap: Int = 60,
    val thermalState: String = "NORMAL",
    val recommendedVcpuCount: Int = 2
)

data class CompatProfileEntry(
    val id: String,
    val family: String,
    val socPattern: String,
    val gpuFamily: String,
    val expectedHypervisor: String,
    val documentedStatus: String,
    val evidence: String,
    val notes: String
)

data class FullDeviceReport(
    val hardware: HardwareSnapshot = HardwareSnapshot(),
    val gpu: GpuSnapshot = GpuSnapshot(),
    val compatibility: CompatibilitySnapshot = CompatibilitySnapshot(),
    val backends: List<BackendSnapshot> = emptyList(),
    val performance: PerformanceMetrics = PerformanceMetrics()
)

data class VmConfiguration(
    val vcpuCount: Int = 2,
    val memoryMb: Long = 4096L,
    val diskSizeGb: Long = 32L,
    val isoPath: String = "",
    val enableSecureBoot: Boolean = true,
    val enableTpm2: Boolean = true,
    val enableNetworking: Boolean = true,
    val displayWidth: Int = 1280,
    val displayHeight: Int = 720
)

object NativeJsonParser {
    private fun JSONArray?.toStringList(): List<String> {
        if (this == null) return emptyList()
        return List(length()) { i -> optString(i) }
    }

    fun parseFullReport(jsonStr: String): FullDeviceReport {
        val root = JSONObject(jsonStr)
        val hw = root.optJSONObject("hardware") ?: JSONObject()
        val gpu = root.optJSONObject("gpu") ?: JSONObject()
        val compat = root.optJSONObject("compatibility") ?: JSONObject()
        val perf = root.optJSONObject("performance") ?: JSONObject()
        val backendsArr = root.optJSONArray("backends") ?: JSONArray()

        val hardware = HardwareSnapshot(
            manufacturer = hw.optString("manufacturer"),
            model = hw.optString("model"),
            socName = hw.optString("socName"),
            chipsetVendor = hw.optString("chipsetVendor"),
            cpuArchitecture = hw.optString("cpuArchitecture"),
            isArm64 = hw.optBoolean("isArm64"),
            cpuCoreCount = hw.optInt("cpuCoreCount"),
            hasVirtExtensions = hw.optBoolean("hasVirtExtensions"),
            androidVersion = hw.optString("androidVersion"),
            apiLevel = hw.optInt("apiLevel"),
            kernelVersion = hw.optString("kernelVersion"),
            totalRamBytes = hw.optLong("totalRamBytes"),
            availableRamBytes = hw.optLong("availableRamBytes"),
            totalStorageBytes = hw.optLong("totalStorageBytes"),
            availableStorageBytes = hw.optLong("availableStorageBytes"),
            hasDevKvm = hw.optBoolean("hasDevKvm"),
            devKvmErrno = hw.optInt("devKvmErrno"),
            hasDevGunyah = hw.optBoolean("hasDevGunyah"),
            devGunyahErrno = hw.optInt("devGunyahErrno"),
            hasDevGzvm = hw.optBoolean("hasDevGzvm"),
            devGzvmErrno = hw.optInt("devGzvmErrno"),
            hypervisorProperty = hw.optString("hypervisorProperty"),
            hypervisorVmSupported = hw.optBoolean("hypervisorVmSupported"),
            avfApexPresent = hw.optBoolean("avfApexPresent"),
            avfManagePermission = hw.optBoolean("avfManagePermission"),
            avfCustomVmPermission = hw.optBoolean("avfCustomVmPermission"),
            limitations = hw.optJSONArray("limitations").toStringList()
        )

        val gpuSnap = GpuSnapshot(
            vulkanLibraryLoaded = gpu.optBoolean("vulkanLibraryLoaded"),
            vulkanSupported = gpu.optBoolean("vulkanSupported"),
            instanceApiVersion = gpu.optString("instanceApiVersion", "0.0.0"),
            deviceApiVersion = gpu.optString("deviceApiVersion", "0.0.0"),
            deviceName = gpu.optString("deviceName", "Unavailable"),
            vendorName = gpu.optString("vendorName", "Unknown"),
            deviceType = gpu.optString("deviceType", "UNKNOWN"),
            maxImageDimension2D = gpu.optInt("maxImageDimension2D"),
            hasGraphicsQueue = gpu.optBoolean("hasGraphicsQueue"),
            hasSwapchainExtension = gpu.optBoolean("hasSwapchainExtension"),
            hasAndroidSurfaceExtension = gpu.optBoolean("hasAndroidSurfaceExtension"),
            hasAhbExternalMemory = gpu.optBoolean("hasAhbExternalMemory"),
            extensionCount = gpu.optInt("extensionCount"),
            errorDetail = gpu.optString("errorDetail")
        )

        val compatSnap = CompatibilitySnapshot(
            hostHardwareStatus = compat.optString("hostHardwareStatus", "UNKNOWN"),
            hostGraphicsStatus = compat.optString("hostGraphicsStatus", "UNKNOWN"),
            virtualizationStatus = compat.optString("virtualizationStatus", "UNKNOWN"),
            windowsBootStatus = compat.optString("windowsBootStatus", "UNKNOWN"),
            guestGpuAccelStatus = compat.optString("guestGpuAccelStatus", "UNKNOWN"),
            recommendedBackend = compat.optString("recommendedBackend", "NONE"),
            matchedProfileId = compat.optString("matchedProfileId"),
            matchedFamily = compat.optString("matchedFamily"),
            summary = compat.optString("summary"),
            meetsMinimumArm64 = compat.optBoolean("meetsMinimumArm64"),
            meetsMinimumRam = compat.optBoolean("meetsMinimumRam"),
            meetsMinimumStorage = compat.optBoolean("meetsMinimumStorage"),
            meetsHostVulkan = compat.optBoolean("meetsHostVulkan"),
            blockers = compat.optJSONArray("blockers").toStringList(),
            recommendations = compat.optJSONArray("recommendations").toStringList(),
            evidence = compat.optJSONArray("evidence").toStringList()
        )

        val backends = List(backendsArr.length()) { i ->
            val obj = backendsArr.getJSONObject(i)
            BackendSnapshot(
                type = obj.optString("type"),
                name = obj.optString("name"),
                availability = obj.optString("availability"),
                capabilityStatus = obj.optString("capabilityStatus"),
                supportsUefi = obj.optBoolean("supportsUefi"),
                supportsSecureBoot = obj.optBoolean("supportsSecureBoot"),
                supportsTpm2 = obj.optBoolean("supportsTpm2"),
                supportsGuest3d = obj.optBoolean("supportsGuest3d"),
                reason = obj.optString("reason"),
                missingPrerequisites = obj.optJSONArray("missingPrerequisites").toStringList()
            )
        }

        val perfSnap = PerformanceMetrics(
            framesPresented = perf.optLong("framesPresented"),
            framesDropped = perf.optLong("framesDropped"),
            avgFrameTimeMs = perf.optDouble("avgFrameTimeMs", 0.0),
            p95FrameTimeMs = perf.optDouble("p95FrameTimeMs", 0.0),
            measuredFps = perf.optDouble("measuredFps", 0.0),
            targetFpsCap = perf.optInt("targetFpsCap", 60),
            thermalState = perf.optString("thermalState", "NORMAL"),
            recommendedVcpuCount = perf.optInt("recommendedVcpuCount", 2)
        )

        return FullDeviceReport(hardware, gpuSnap, compatSnap, backends, perfSnap)
    }

    fun parseCompatProfiles(jsonStr: String): List<CompatProfileEntry> {
        val arr = JSONArray(jsonStr)
        return List(arr.length()) { i ->
            val o = arr.getJSONObject(i)
            CompatProfileEntry(
                id = o.optString("id"),
                family = o.optString("family"),
                socPattern = o.optString("socPattern"),
                gpuFamily = o.optString("gpuFamily"),
                expectedHypervisor = o.optString("expectedHypervisor"),
                documentedStatus = o.optString("documentedStatus"),
                evidence = o.optString("evidence"),
                notes = o.optString("notes")
            )
        }
    }

    fun parseVirtualDisk(jsonStr: String): VirtualDiskSnapshot {
        val o = JSONObject(jsonStr)
        if (o.has("error")) {
            return VirtualDiskSnapshot(error = o.optString("error"))
        }
        return VirtualDiskSnapshot(
            path = o.optString("path"),
            format = o.optString("format", "UNKNOWN"),
            fileSizeBytes = o.optLong("fileSizeBytes"),
            virtualSizeBytes = o.optLong("virtualSizeBytes"),
            allocatedBytes = o.optLong("allocatedBytes"),
            hasProtectiveMbr = o.optBoolean("hasProtectiveMbr"),
            hasValidGptHeader = o.optBoolean("hasValidGptHeader"),
            hasValidBackupGpt = o.optBoolean("hasValidBackupGpt"),
            hasValidPartitionCrc = o.optBoolean("hasValidPartitionCrc"),
            hasEfiSystemPartition = o.optBoolean("hasEfiSystemPartition"),
            partitionCount = o.optJSONArray("partitions")?.length() ?: 0,
            note = o.optString("note")
        )
    }

    fun parseUefiFirmware(jsonStr: String): UefiFirmwareSnapshot {
        val o = JSONObject(jsonStr)
        if (o.has("error")) {
            return UefiFirmwareSnapshot(error = o.optString("error"))
        }
        return UefiFirmwareSnapshot(
            path = o.optString("path"),
            fileSizeBytes = o.optLong("fileSizeBytes"),
            hasFirmwareVolumeHeader = o.optBoolean("hasFirmwareVolumeHeader"),
            headerChecksumValid = o.optBoolean("headerChecksumValid"),
            fileSystemGuid = o.optString("fileSystemGuid"),
            looksLikeCodeImage = o.optBoolean("looksLikeCodeImage"),
            looksLikeVarsImage = o.optBoolean("looksLikeVarsImage"),
            sizeWithinExpectedBounds = o.optBoolean("sizeWithinExpectedBounds"),
            sha256Hex = o.optString("sha256Hex"),
            note = o.optString("note")
        )
    }

    fun parseBootPreflight(jsonStr: String): BootPreflightReportSnapshot {
        val o = JSONObject(jsonStr)
        val arr = o.optJSONArray("gates") ?: JSONArray()
        val gates = List(arr.length()) { i ->
            val g = arr.getJSONObject(i)
            PreflightGateSnapshot(
                id = g.optString("id"),
                title = g.optString("title"),
                status = g.optString("status", "NOT_CONFIGURED"),
                evidence = g.optString("evidence"),
                remediation = g.optString("remediation")
            )
        }
        return BootPreflightReportSnapshot(
            readyForRealBootTest = o.optBoolean("readyForRealBootTest"),
            passedCount = o.optInt("passedCount"),
            totalCount = o.optInt("totalCount"),
            overallVerdict = o.optString("overallVerdict", "BLOCKED_PLATFORM_OR_ASSETS"),
            summary = o.optString("summary"),
            gates = gates,
            avfConfigJson = o.optString("avfConfigJson"),
            crosvmNativeCommand = o.optString("crosvmNativeCommand")
        )
    }

    fun parseIsoBootAnalysis(jsonStr: String): IsoBootAnalysisSnapshot {
        val o = JSONObject(jsonStr)
        if (o.has("error")) {
            return IsoBootAnalysisSnapshot(error = o.optString("error"))
        }
        return IsoBootAnalysisSnapshot(
            path = o.optString("path"),
            hasElToritoBootRecord = o.optBoolean("hasElToritoBootRecord"),
            bootCatalogLba = o.optLong("bootCatalogLba"),
            bootCatalogValid = o.optBoolean("bootCatalogValid"),
            hasUefiBootEntry = o.optBoolean("hasUefiBootEntry"),
            bootImageLba = o.optLong("bootImageLba"),
            hasUdfAvdp = o.optBoolean("hasUdfAvdp"),
            foundEfiBootAa64 = o.optBoolean("foundEfiBootAa64"),
            pe32PlusValid = o.optBoolean("pe32PlusValid"),
            peMachine = o.optInt("peMachine"),
            peSubsystem = o.optInt("peSubsystem"),
            hasAuthenticodeTable = o.optBoolean("hasAuthenticodeTable"),
            authenticodeSizeBytes = o.optLong("authenticodeSizeBytes"),
            bootloaderSizeBytes = o.optLong("bootloaderSizeBytes"),
            genuineArm64UefiIso = o.optBoolean("genuineArm64UefiIso"),
            canRunDirectlyWithoutHypervisor = o.optBoolean("canRunDirectlyWithoutHypervisor", false),
            summary = o.optString("summary"),
            nativeRequirements = o.optJSONArray("nativeRequirements").toStringList()
        )
    }

    fun parseGptValidation(jsonStr: String): GptValidationSnapshot {
        val o = JSONObject(jsonStr)
        if (o.has("error")) {
            return GptValidationSnapshot(summary = o.optString("error"), errors = listOf(o.optString("error")))
        }
        return GptValidationSnapshot(
            path = o.optString("path"),
            fileExists = o.optBoolean("fileExists"),
            isRawFormat = o.optBoolean("isRawFormat"),
            protectiveMbrValid = o.optBoolean("protectiveMbrValid"),
            primaryHeaderValid = o.optBoolean("primaryHeaderValid"),
            backupHeaderValid = o.optBoolean("backupHeaderValid"),
            headerMirrorSymmetric = o.optBoolean("headerMirrorSymmetric"),
            primaryEntriesCrcValid = o.optBoolean("primaryEntriesCrcValid"),
            backupEntriesCrcValid = o.optBoolean("backupEntriesCrcValid"),
            entryArraysMatch = o.optBoolean("entryArraysMatch"),
            usableLbaBoundsValid = o.optBoolean("usableLbaBoundsValid"),
            partitionsNonOverlapping = o.optBoolean("partitionsNonOverlapping"),
            hasEfiSystemPartition = o.optBoolean("hasEfiSystemPartition"),
            hasMsReservedPartition = o.optBoolean("hasMsReservedPartition"),
            hasBasicDataPartition = o.optBoolean("hasBasicDataPartition"),
            allChecksPassed = o.optBoolean("allChecksPassed"),
            virtualSizeBytes = o.optLong("virtualSizeBytes"),
            allocatedBytes = o.optLong("allocatedBytes"),
            partitionCount = o.optInt("partitionCount"),
            diskGuid = o.optString("diskGuid"),
            summary = o.optString("summary"),
            errors = o.optJSONArray("errors").toStringList()
        )
    }

    fun parseCatalogEntries(jsonStr: String): List<CatalogEntrySnapshot> {
        val arr = JSONArray(jsonStr)
        return List(arr.length()) { i ->
            val o = arr.getJSONObject(i)
            CatalogEntrySnapshot(
                id = o.optString("id"),
                name = o.optString("name"),
                license = o.optString("license"),
                sourceUrl = o.optString("sourceUrl"),
                roleOrStatus = o.optString("role", o.optString("status", "NOT_IMPLEMENTED")),
                notes = o.optString("notes")
            )
        }
    }

    fun parseVmmCapabilities(jsonStr: String): List<VmmCapabilitySnapshot> {
        val arr = JSONArray(jsonStr)
        return List(arr.length()) { i ->
            val o = arr.getJSONObject(i)
            VmmCapabilitySnapshot(
                backendId = o.optString("backendId"),
                vmmStatus = o.optString("vmmStatus", "NOT_IMPLEMENTED"),
                supportsUefiGop = o.optBoolean("supportsUefiGop"),
                supportsSecureBootVars = o.optBoolean("supportsSecureBootVars"),
                supportsAcpiTpm2Crb = o.optBoolean("supportsAcpiTpm2Crb"),
                supportsVirtioGpu3dSigned = o.optBoolean("supportsVirtioGpu3dSigned"),
                architectureNote = o.optString("architectureNote")
            )
        }
    }
}

data class GptValidationSnapshot(
    val path: String = "",
    val fileExists: Boolean = false,
    val isRawFormat: Boolean = false,
    val protectiveMbrValid: Boolean = false,
    val primaryHeaderValid: Boolean = false,
    val backupHeaderValid: Boolean = false,
    val headerMirrorSymmetric: Boolean = false,
    val primaryEntriesCrcValid: Boolean = false,
    val backupEntriesCrcValid: Boolean = false,
    val entryArraysMatch: Boolean = false,
    val usableLbaBoundsValid: Boolean = false,
    val partitionsNonOverlapping: Boolean = false,
    val hasEfiSystemPartition: Boolean = false,
    val hasMsReservedPartition: Boolean = false,
    val hasBasicDataPartition: Boolean = false,
    val allChecksPassed: Boolean = false,
    val virtualSizeBytes: Long = 0L,
    val allocatedBytes: Long = 0L,
    val partitionCount: Int = 0,
    val diskGuid: String = "",
    val summary: String = "",
    val errors: List<String> = emptyList()
)

data class CatalogEntrySnapshot(
    val id: String = "",
    val name: String = "",
    val license: String = "",
    val sourceUrl: String = "",
    val roleOrStatus: String = "",
    val notes: String = ""
)

data class VmmCapabilitySnapshot(
    val backendId: String = "",
    val vmmStatus: String = "NOT_IMPLEMENTED",
    val supportsUefiGop: Boolean = false,
    val supportsSecureBootVars: Boolean = false,
    val supportsAcpiTpm2Crb: Boolean = false,
    val supportsVirtioGpu3dSigned: Boolean = false,
    val architectureNote: String = ""
)

data class IsoBootAnalysisSnapshot(
    val path: String = "",
    val hasElToritoBootRecord: Boolean = false,
    val bootCatalogLba: Long = 0L,
    val bootCatalogValid: Boolean = false,
    val hasUefiBootEntry: Boolean = false,
    val bootImageLba: Long = 0L,
    val hasUdfAvdp: Boolean = false,
    val foundEfiBootAa64: Boolean = false,
    val pe32PlusValid: Boolean = false,
    val peMachine: Int = 0,
    val peSubsystem: Int = 0,
    val hasAuthenticodeTable: Boolean = false,
    val authenticodeSizeBytes: Long = 0L,
    val bootloaderSizeBytes: Long = 0L,
    val genuineArm64UefiIso: Boolean = false,
    val canRunDirectlyWithoutHypervisor: Boolean = false,
    val summary: String = "",
    val nativeRequirements: List<String> = emptyList(),
    val error: String = ""
)

data class VirtualDiskSnapshot(
    val path: String = "",
    val format: String = "UNKNOWN",
    val fileSizeBytes: Long = 0L,
    val virtualSizeBytes: Long = 0L,
    val allocatedBytes: Long = 0L,
    val hasProtectiveMbr: Boolean = false,
    val hasValidGptHeader: Boolean = false,
    val hasValidBackupGpt: Boolean = false,
    val hasValidPartitionCrc: Boolean = false,
    val hasEfiSystemPartition: Boolean = false,
    val partitionCount: Int = 0,
    val note: String = "",
    val error: String = ""
)

data class UefiFirmwareSnapshot(
    val path: String = "",
    val fileSizeBytes: Long = 0L,
    val hasFirmwareVolumeHeader: Boolean = false,
    val headerChecksumValid: Boolean = false,
    val fileSystemGuid: String = "",
    val looksLikeCodeImage: Boolean = false,
    val looksLikeVarsImage: Boolean = false,
    val sizeWithinExpectedBounds: Boolean = false,
    val sha256Hex: String = "",
    val note: String = "",
    val error: String = ""
)

data class PreflightGateSnapshot(
    val id: String,
    val title: String,
    val status: String,
    val evidence: String,
    val remediation: String
)

data class BootPreflightReportSnapshot(
    val readyForRealBootTest: Boolean = false,
    val passedCount: Int = 0,
    val totalCount: Int = 0,
    val overallVerdict: String = "NOT_RUN",
    val summary: String = "Tap 'Run Boot Pre-Flight Test' to verify all 10 Windows 11 ARM64 boot gates.",
    val gates: List<PreflightGateSnapshot> = emptyList(),
    val avfConfigJson: String = "",
    val crosvmNativeCommand: String = ""
)
