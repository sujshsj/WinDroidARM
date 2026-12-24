#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace windroid {

enum class DiskFormat : int32_t {
    UNKNOWN = 0,
    RAW = 1,
    QCOW2 = 2,
};

const char* ToString(DiskFormat format);

struct DiskPartitionSummary {
    uint32_t index = 0;
    std::string typeGuid;
    std::string name;
    uint64_t firstLba = 0;
    uint64_t lastLba = 0;
    uint64_t sizeBytes = 0;
    bool isEfiSystem = false;
    bool isMsReserved = false;
    bool isBasicData = false;
};

struct VirtualDiskInfo {
    std::string path;
    DiskFormat format = DiskFormat::UNKNOWN;
    uint64_t fileSizeBytes = 0;     // Logical file size
    uint64_t virtualSizeBytes = 0;  // Guest-visible capacity
    uint64_t allocatedBytes = 0;    // Actual on-disk blocks used (sparse-aware)
    uint32_t qcow2Version = 0;
    uint32_t qcow2ClusterSize = 0;
    bool hasProtectiveMbr = false;
    bool hasValidGptHeader = false;
    bool hasValidBackupGpt = false;
    bool hasValidPartitionCrc = false;
    bool hasEfiSystemPartition = false;
    std::vector<DiskPartitionSummary> partitions;
    std::string note;
};

class VirtualDiskManager {
public:
    static constexpr uint32_t kSectorSize = 512;
    static constexpr uint64_t kMinDiskSizeGb = 20;
    static constexpr uint64_t kMaxDiskSizeGb = 256;

    // Creates a sparse raw disk image and optionally initializes a valid GPT layout
    // (Protective MBR + ESP + MSR + Basic Data partition) with IEEE CRC32 checksums.
    static Result<VirtualDiskInfo> CreateSparseRawDisk(
        const std::string& path,
        uint64_t sizeGb,
        bool initializeGptLayout = true);

    static Result<VirtualDiskInfo> InspectDisk(const std::string& path);

    static uint32_t Crc32(const uint8_t* data, size_t size);
    static std::string FormatGuid(const uint8_t raw[16]);
    static std::string ToJson(const VirtualDiskInfo& info);
};

} // namespace windroid
