#include "windroid/virtual_disk.hpp"

#include "windroid/json_util.hpp"

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace windroid {
namespace {

constexpr uint32_t kSector = VirtualDiskManager::kSectorSize;
constexpr uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;
constexpr uint64_t kMiB = 1024ULL * 1024ULL;

// Well-known GPT Partition Type GUIDs stored in UEFI mixed-endian binary format.
constexpr std::array<uint8_t, 16> kGuidEfiSystem = {
    0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11, 0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B
};
constexpr std::array<uint8_t, 16> kGuidMsReserved = {
    0x16, 0xE3, 0xC9, 0xE3, 0x5C, 0x0B, 0xB8, 0x4D, 0x81, 0x7D, 0xF9, 0x2D, 0xF0, 0x02, 0x15, 0xAE
};
constexpr std::array<uint8_t, 16> kGuidBasicData = {
    0xA2, 0xA0, 0xD0, 0xEB, 0xE5, 0xB9, 0x33, 0x44, 0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7
};

inline void WriteLe16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

inline void WriteLe32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

inline void WriteLe64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFu);
    }
}

inline uint32_t ReadLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline uint64_t ReadLe64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (i * 8);
    }
    return v;
}

inline uint32_t ReadBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline uint64_t ReadBe64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v = (v << 8) | static_cast<uint64_t>(p[i]);
    }
    return v;
}

void WriteUtf16LeName(uint8_t* dst, const char* ascii) {
    for (size_t i = 0; i < 36 && ascii[i] != '\0'; ++i) {
        dst[i * 2] = static_cast<uint8_t>(ascii[i]);
        dst[i * 2 + 1] = 0x00;
    }
}

std::string ReadUtf16LeName(const uint8_t* src) {
    std::string out;
    for (size_t i = 0; i < 36; ++i) {
        uint16_t ch = static_cast<uint16_t>(src[i * 2]) |
                      static_cast<uint16_t>(src[i * 2 + 1] << 8);
        if (ch == 0) break;
        out.push_back(ch < 128 ? static_cast<char>(ch) : '?');
    }
    return out;
}

std::array<uint8_t, 16> MakeDeterministicGuid(uint32_t seed) {
    std::array<uint8_t, 16> g{};
    WriteLe32(g.data(), 0x57494E44u ^ seed);
    WriteLe16(g.data() + 4, static_cast<uint16_t>(0x4152u ^ seed));
    WriteLe16(g.data() + 6, 0x4000u | static_cast<uint16_t>(seed & 0x0FFFu)); // Version 4 bits
    g[8] = 0x80u | static_cast<uint8_t>(seed & 0x3Fu);                        // RFC 4122 variant
    g[9] = 0x4Du;
    WriteLe32(g.data() + 10, 0xA6411000u + seed);
    WriteLe16(g.data() + 14, static_cast<uint16_t>(0x1100u + seed));
    return g;
}

bool WriteAllAt(int fd, const uint8_t* data, size_t len, uint64_t offset) {
    size_t written = 0;
    while (written < len) {
        ssize_t n = pwrite(fd, data + written, len - written, static_cast<off_t>(offset + written));
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        written += static_cast<size_t>(n);
    }
    return true;
}

bool ReadAllAt(int fd, uint8_t* data, size_t len, uint64_t offset) {
    size_t got = 0;
    while (got < len) {
        ssize_t n = pread(fd, data + got, len - got, static_cast<off_t>(offset + got));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return true;
}

} // namespace

const char* ToString(DiskFormat format) {
    switch (format) {
        case DiskFormat::UNKNOWN: return "UNKNOWN";
        case DiskFormat::RAW: return "RAW";
        case DiskFormat::QCOW2: return "QCOW2";
    }
    return "UNKNOWN";
}

uint32_t VirtualDiskManager::Crc32(const uint8_t* data, size_t size) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

std::string VirtualDiskManager::FormatGuid(const uint8_t raw[16]) {
    uint32_t d1 = ReadLe32(raw);
    uint16_t d2 = static_cast<uint16_t>(raw[4] | (raw[5] << 8));
    uint16_t d3 = static_cast<uint16_t>(raw[6] | (raw[7] << 8));
    std::ostringstream oss;
    oss << std::uppercase << std::hex << std::setfill('0')
        << std::setw(8) << d1 << "-"
        << std::setw(4) << d2 << "-"
        << std::setw(4) << d3 << "-"
        << std::setw(2) << static_cast<unsigned>(raw[8])
        << std::setw(2) << static_cast<unsigned>(raw[9]) << "-";
    for (int i = 10; i < 16; ++i) {
        oss << std::setw(2) << static_cast<unsigned>(raw[i]);
    }
    return oss.str();
}

Result<VirtualDiskInfo> VirtualDiskManager::CreateSparseRawDisk(
    const std::string& path,
    uint64_t sizeGb,
    bool initializeGptLayout) {
    if (path.empty()) {
        return Result<VirtualDiskInfo>::Err(ErrorCode::INVALID_ARGUMENT, "Disk image path cannot be empty");
    }
    if (sizeGb < kMinDiskSizeGb || sizeGb > kMaxDiskSizeGb) {
        return Result<VirtualDiskInfo>::Err(
            ErrorCode::INVALID_ARGUMENT,
            "Virtual disk size must be between 20 GiB and 256 GiB");
    }

    // Require at least 256 MiB real free space for sparse metadata and initial guest writes.
    std::string dir = ".";
    const auto slash = path.find_last_of('/');
    if (slash != std::string::npos && slash > 0) {
        dir = path.substr(0, slash);
    }
    struct statvfs vfs{};
    if (statvfs(dir.c_str(), &vfs) == 0) {
        const uint64_t availBytes = static_cast<uint64_t>(vfs.f_bavail) * static_cast<uint64_t>(vfs.f_frsize);
        if (availBytes < 256ULL * kMiB) {
            return Result<VirtualDiskInfo>::Err(
                ErrorCode::STORAGE_INSUFFICIENT,
                "Less than 256 MiB free storage available to create sparse virtual disk");
        }
    }

    const int fd = open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        return Result<VirtualDiskInfo>::Err(
            ErrorCode::IO_ERROR,
            "Failed creating virtual disk image",
            std::strerror(errno));
    }

    const uint64_t totalBytes = sizeGb * kGiB;
    if (ftruncate(fd, static_cast<off_t>(totalBytes)) != 0) {
        int err = errno;
        close(fd);
        std::remove(path.c_str());
        return Result<VirtualDiskInfo>::Err(ErrorCode::IO_ERROR, "ftruncate failed on sparse disk", std::strerror(err));
    }

    if (initializeGptLayout) {
        const uint64_t totalLbas = totalBytes / kSector;
        const uint64_t lastLba = totalLbas - 1;
        const uint64_t primaryEntryLba = 2;
        const uint32_t entryCount = 128;
        const uint32_t entrySize = 128;
        const uint32_t entrySectors = (entryCount * entrySize) / kSector; // 32 sectors
        const uint64_t firstUsableLba = primaryEntryLba + entrySectors;   // 34
        const uint64_t backupEntryLba = lastLba - entrySectors;
        const uint64_t lastUsableLba = backupEntryLba - 1;

        // 1. Protective MBR (LBA 0)
        std::array<uint8_t, kSector> mbr{};
        uint8_t* p0 = mbr.data() + 446;
        p0[4] = 0xEE; // GPT Protective partition type
        p0[1] = 0x00; p0[2] = 0x02; p0[3] = 0x00;
        p0[5] = 0xFF; p0[6] = 0xFF; p0[7] = 0xFF;
        WriteLe32(p0 + 8, 1);
        const uint32_t mbrSpan = (totalLbas - 1 > 0xFFFFFFFFULL)
            ? 0xFFFFFFFFu
            : static_cast<uint32_t>(totalLbas - 1);
        WriteLe32(p0 + 12, mbrSpan);
        mbr[510] = 0x55;
        mbr[511] = 0xAA;

        // 2. GPT Partition Entry Array (3 standard Windows 11 ARM64 partitions, 1 MiB aligned)
        std::vector<uint8_t> entries(entryCount * entrySize, 0);
        const uint64_t espStart = 2048;                          // 1 MiB
        const uint64_t espEnd = espStart + (260ULL * 2048ULL) - 1; // 260 MiB EFI System Partition
        const uint64_t msrStart = espEnd + 1;
        const uint64_t msrEnd = msrStart + (16ULL * 2048ULL) - 1;  // 16 MiB Microsoft Reserved
        const uint64_t winStart = msrEnd + 1;
        const uint64_t winEnd = lastUsableLba - (lastUsableLba % 2048ULL) + 2047ULL > lastUsableLba
            ? ((lastUsableLba / 2048ULL) * 2048ULL - 1)
            : lastUsableLba;

        auto writeEntry = [&](size_t idx, const std::array<uint8_t, 16>& typeGuid, uint32_t seed,
                              uint64_t startLba, uint64_t endLba, uint64_t attrs, const char* name) {
            uint8_t* e = entries.data() + idx * entrySize;
            std::memcpy(e, typeGuid.data(), 16);
            auto unique = MakeDeterministicGuid(seed);
            std::memcpy(e + 16, unique.data(), 16);
            WriteLe64(e + 32, startLba);
            WriteLe64(e + 40, endLba);
            WriteLe64(e + 48, attrs);
            WriteUtf16LeName(e + 56, name);
        };

        writeEntry(0, kGuidEfiSystem, 1, espStart, espEnd, 0x8000000000000000ULL, "EFI system partition");
        writeEntry(1, kGuidMsReserved, 2, msrStart, msrEnd, 0x8000000000000000ULL, "Microsoft reserved partition");
        writeEntry(2, kGuidBasicData, 3, winStart, winEnd, 0ULL, "Basic data partition");

        const uint32_t entriesCrc = Crc32(entries.data(), entries.size());
        const auto diskGuid = MakeDeterministicGuid(99);

        auto makeHeader = [&](uint64_t curLba, uint64_t altLba, uint64_t partLba) {
            std::array<uint8_t, kSector> hdr{};
            std::memcpy(hdr.data(), "EFI PART", 8);
            WriteLe32(hdr.data() + 8, 0x00010000u);  // Revision 1.0
            WriteLe32(hdr.data() + 12, 92u);         // Header size
            WriteLe32(hdr.data() + 16, 0u);          // CRC placeholder
            WriteLe64(hdr.data() + 24, curLba);
            WriteLe64(hdr.data() + 32, altLba);
            WriteLe64(hdr.data() + 40, firstUsableLba);
            WriteLe64(hdr.data() + 48, lastUsableLba);
            std::memcpy(hdr.data() + 56, diskGuid.data(), 16);
            WriteLe64(hdr.data() + 72, partLba);
            WriteLe32(hdr.data() + 80, entryCount);
            WriteLe32(hdr.data() + 84, entrySize);
            WriteLe32(hdr.data() + 88, entriesCrc);
            const uint32_t hdrCrc = Crc32(hdr.data(), 92);
            WriteLe32(hdr.data() + 16, hdrCrc);
            return hdr;
        };

        auto primaryHdr = makeHeader(1, lastLba, primaryEntryLba);
        auto backupHdr = makeHeader(lastLba, 1, backupEntryLba);

        const bool ok =
            WriteAllAt(fd, mbr.data(), mbr.size(), 0) &&
            WriteAllAt(fd, primaryHdr.data(), primaryHdr.size(), kSector) &&
            WriteAllAt(fd, entries.data(), entries.size(), primaryEntryLba * kSector) &&
            WriteAllAt(fd, entries.data(), entries.size(), backupEntryLba * kSector) &&
            WriteAllAt(fd, backupHdr.data(), backupHdr.size(), lastLba * kSector);

        if (!ok) {
            int err = errno;
            close(fd);
            std::remove(path.c_str());
            return Result<VirtualDiskInfo>::Err(ErrorCode::IO_ERROR, "Failed writing GPT headers", std::strerror(err));
        }
    }

    fsync(fd);
    close(fd);
    return InspectDisk(path);
}

Result<VirtualDiskInfo> VirtualDiskManager::InspectDisk(const std::string& path) {
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) {
        return Result<VirtualDiskInfo>::Err(ErrorCode::IO_ERROR, "Disk image not found", path);
    }

    const int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        return Result<VirtualDiskInfo>::Err(ErrorCode::IO_ERROR, "Unable to open disk image", std::strerror(errno));
    }

    VirtualDiskInfo info;
    info.path = path;
    info.fileSizeBytes = static_cast<uint64_t>(st.st_size);
    info.allocatedBytes = static_cast<uint64_t>(st.st_blocks) * 512ULL;

    // Check QCOW2 magic ("QFI\xfb")
    uint8_t first[104]{};
    if (info.fileSizeBytes >= 72 && ReadAllAt(fd, first, 72, 0) &&
        first[0] == 'Q' && first[1] == 'F' && first[2] == 'I' && first[3] == 0xFBu) {
        info.format = DiskFormat::QCOW2;
        info.qcow2Version = ReadBe32(first + 4);
        const uint32_t clusterBits = ReadBe32(first + 20);
        if (clusterBits >= 9 && clusterBits <= 21) {
            info.qcow2ClusterSize = 1u << clusterBits;
        }
        info.virtualSizeBytes = ReadBe64(first + 24);
        info.note = "QCOW2 image detected (v" + std::to_string(info.qcow2Version) +
                    "). Guest GPT partition table inside QCOW2 requires a VMM/nbd mount to inspect.";
        close(fd);
        return Result<VirtualDiskInfo>::Ok(info);
    }

    // Raw image inspection (Protective MBR + Primary GPT + Backup GPT + CRC32)
    info.format = DiskFormat::RAW;
    info.virtualSizeBytes = info.fileSizeBytes;

    std::array<uint8_t, kSector> mbr{};
    if (info.fileSizeBytes >= kSector && ReadAllAt(fd, mbr.data(), mbr.size(), 0)) {
        if (mbr[510] == 0x55 && mbr[511] == 0xAA) {
            for (size_t i = 0; i < 4; ++i) {
                if (mbr[446 + i * 16 + 4] == 0xEE) {
                    info.hasProtectiveMbr = true;
                    break;
                }
            }
        }
    }

    std::array<uint8_t, kSector> hdr{};
    if (info.fileSizeBytes >= 2 * kSector && ReadAllAt(fd, hdr.data(), hdr.size(), kSector) &&
        std::memcmp(hdr.data(), "EFI PART", 8) == 0) {
        const uint32_t hdrSize = ReadLe32(hdr.data() + 12);
        const uint32_t storedCrc = ReadLe32(hdr.data() + 16);
        if (hdrSize >= 92 && hdrSize <= kSector) {
            auto copy = hdr;
            WriteLe32(copy.data() + 16, 0);
            const uint32_t calcCrc = Crc32(copy.data(), hdrSize);
            info.hasValidGptHeader = (calcCrc == storedCrc);
        }

        const uint64_t altLba = ReadLe64(hdr.data() + 32);
        const uint64_t partLba = ReadLe64(hdr.data() + 72);
        const uint32_t numParts = ReadLe32(hdr.data() + 80);
        const uint32_t partSize = ReadLe32(hdr.data() + 84);
        const uint32_t storedPartCrc = ReadLe32(hdr.data() + 88);

        if (numParts > 0 && numParts <= 512 && partSize >= 128 && partSize <= 1024) {
            const size_t arrayBytes = static_cast<size_t>(numParts) * partSize;
            const uint64_t arrayOff = partLba * kSector;
            if (arrayOff + arrayBytes <= info.fileSizeBytes) {
                std::vector<uint8_t> entries(arrayBytes);
                if (ReadAllAt(fd, entries.data(), entries.size(), arrayOff)) {
                    info.hasValidPartitionCrc = (Crc32(entries.data(), entries.size()) == storedPartCrc);
                    for (uint32_t i = 0; i < numParts; ++i) {
                        const uint8_t* e = entries.data() + static_cast<size_t>(i) * partSize;
                        bool allZero = true;
                        for (size_t b = 0; b < 16; ++b) {
                            if (e[b] != 0) { allZero = false; break; }
                        }
                        if (allZero) continue;
                        DiskPartitionSummary ps;
                        ps.index = i + 1;
                        ps.typeGuid = FormatGuid(e);
                        ps.name = ReadUtf16LeName(e + 56);
                        ps.firstLba = ReadLe64(e + 32);
                        ps.lastLba = ReadLe64(e + 40);
                        ps.sizeBytes = (ps.lastLba >= ps.firstLba) ? (ps.lastLba - ps.firstLba + 1) * kSector : 0;
                        ps.isEfiSystem = (std::memcmp(e, kGuidEfiSystem.data(), 16) == 0);
                        ps.isMsReserved = (std::memcmp(e, kGuidMsReserved.data(), 16) == 0);
                        ps.isBasicData = (std::memcmp(e, kGuidBasicData.data(), 16) == 0);
                        if (ps.isEfiSystem) info.hasEfiSystemPartition = true;
                        info.partitions.push_back(std::move(ps));
                    }
                }
            }
        }

        // Verify backup GPT header signature & CRC32
        if ((altLba + 1) * kSector <= info.fileSizeBytes) {
            std::array<uint8_t, kSector> bhdr{};
            if (ReadAllAt(fd, bhdr.data(), bhdr.size(), altLba * kSector) &&
                std::memcmp(bhdr.data(), "EFI PART", 8) == 0) {
                const uint32_t bhdrSize = ReadLe32(bhdr.data() + 12);
                const uint32_t bStored = ReadLe32(bhdr.data() + 16);
                if (bhdrSize >= 92 && bhdrSize <= kSector) {
                    auto bCopy = bhdr;
                    WriteLe32(bCopy.data() + 16, 0);
                    info.hasValidBackupGpt = (Crc32(bCopy.data(), bhdrSize) == bStored);
                }
            }
        }
    }

    close(fd);
    if (info.hasValidGptHeader && info.hasValidBackupGpt && info.hasValidPartitionCrc && info.hasEfiSystemPartition) {
        info.note = "Valid sparse/raw GPT disk with EFI System Partition (CRC32 verified).";
    } else if (info.hasValidGptHeader) {
        info.note = "GPT header present, but backup header, partition CRC, or ESP check failed.";
    } else {
        info.note = "Raw disk image has no valid GPT table yet (unpartitioned or corrupted).";
    }
    return Result<VirtualDiskInfo>::Ok(info);
}

std::string VirtualDiskManager::ToJson(const VirtualDiskInfo& info) {
    std::ostringstream oss;
    oss << "{"
        << "\"path\":" << json::Quote(info.path) << ","
        << "\"format\":" << json::Quote(ToString(info.format)) << ","
        << "\"fileSizeBytes\":" << info.fileSizeBytes << ","
        << "\"virtualSizeBytes\":" << info.virtualSizeBytes << ","
        << "\"allocatedBytes\":" << info.allocatedBytes << ","
        << "\"qcow2Version\":" << info.qcow2Version << ","
        << "\"qcow2ClusterSize\":" << info.qcow2ClusterSize << ","
        << "\"hasProtectiveMbr\":" << (info.hasProtectiveMbr ? "true" : "false") << ","
        << "\"hasValidGptHeader\":" << (info.hasValidGptHeader ? "true" : "false") << ","
        << "\"hasValidBackupGpt\":" << (info.hasValidBackupGpt ? "true" : "false") << ","
        << "\"hasValidPartitionCrc\":" << (info.hasValidPartitionCrc ? "true" : "false") << ","
        << "\"hasEfiSystemPartition\":" << (info.hasEfiSystemPartition ? "true" : "false") << ","
        << "\"note\":" << json::Quote(info.note) << ","
        << "\"partitions\":[";
    for (size_t i = 0; i < info.partitions.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& p = info.partitions[i];
        oss << "{"
            << "\"index\":" << p.index << ","
            << "\"typeGuid\":" << json::Quote(p.typeGuid) << ","
            << "\"name\":" << json::Quote(p.name) << ","
            << "\"firstLba\":" << p.firstLba << ","
            << "\"lastLba\":" << p.lastLba << ","
            << "\"sizeBytes\":" << p.sizeBytes << ","
            << "\"isEfiSystem\":" << (p.isEfiSystem ? "true" : "false") << ","
            << "\"isMsReserved\":" << (p.isMsReserved ? "true" : "false") << ","
            << "\"isBasicData\":" << (p.isBasicData ? "true" : "false")
            << "}";
    }
    oss << "]}";
    return oss.str();
}

Result<GptValidationReport> VirtualDiskManager::ValidateGptDisk(const std::string& path) {
    GptValidationReport report;
    report.path = path;

    struct stat st{};
    if (stat(path.c_str(), &st) != 0) {
        report.errors.push_back("Disk image does not exist: " + path);
        report.summary = "FAIL: Disk image not found.";
        return Result<GptValidationReport>::Ok(report);
    }
    report.fileExists = true;
    report.virtualSizeBytes = static_cast<uint64_t>(st.st_size);
    report.allocatedBytes = static_cast<uint64_t>(st.st_blocks) * 512ULL;

    const int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        report.errors.push_back("Unable to open disk image: " + std::string(std::strerror(errno)));
        report.summary = "FAIL: Disk image unreadable.";
        return Result<GptValidationReport>::Ok(report);
    }

    uint8_t magic[4]{};
    if (report.virtualSizeBytes >= 4 && ReadAllAt(fd, magic, 4, 0) &&
        magic[0] == 'Q' && magic[1] == 'F' && magic[2] == 'I' && magic[3] == 0xFBu) {
        close(fd);
        report.isRawFormat = false;
        report.errors.push_back("QCOW2 format detected; direct raw GPT table validation requires RAW format.");
        report.summary = "SKIPPED: QCOW2 image (GPT validation applies to RAW disk images).";
        return Result<GptValidationReport>::Ok(report);
    }

    report.isRawFormat = true;
    if (report.virtualSizeBytes < 68ULL * kSector || (report.virtualSizeBytes % kSector) != 0) {
        close(fd);
        report.errors.push_back("Image size must be sector-aligned and at least 68 sectors (34 KiB).");
        report.summary = "FAIL: Invalid RAW disk size.";
        return Result<GptValidationReport>::Ok(report);
    }

    const uint64_t totalLbas = report.virtualSizeBytes / kSector;
    const uint64_t lastLba = totalLbas - 1;

    // 1. Protective MBR (LBA 0)
    std::array<uint8_t, kSector> mbr{};
    if (ReadAllAt(fd, mbr.data(), mbr.size(), 0) && mbr[510] == 0x55 && mbr[511] == 0xAA) {
        uint8_t eeCount = 0;
        uint8_t otherCount = 0;
        uint32_t eeStart = 0;
        for (size_t i = 0; i < 4; ++i) {
            const uint8_t* p = mbr.data() + 446 + i * 16;
            if (p[4] == 0xEE) {
                ++eeCount;
                eeStart = ReadLe32(p + 8);
            } else if (p[4] != 0x00) {
                ++otherCount;
            }
        }
        report.protectiveMbrValid = (eeCount == 1 && otherCount == 0 && eeStart == 1);
    }
    if (!report.protectiveMbrValid) {
        report.errors.push_back("Protective MBR invalid (requires 0x55AA signature and single 0xEE partition starting at LBA 1).");
    }

    // 2. Primary GPT header (LBA 1)
    std::array<uint8_t, kSector> phdr{};
    uint64_t pMyLba = 0;
    uint64_t pAltLba = 0;
    uint64_t pFirstUsable = 0;
    uint64_t pLastUsable = 0;
    uint64_t pPartLba = 0;
    uint32_t pNumParts = 0;
    uint32_t pPartSize = 0;
    uint32_t pStoredPartCrc = 0;
    if (ReadAllAt(fd, phdr.data(), phdr.size(), kSector) &&
        std::memcmp(phdr.data(), "EFI PART", 8) == 0) {
        const uint32_t hdrSize = ReadLe32(phdr.data() + 12);
        const uint32_t storedCrc = ReadLe32(phdr.data() + 16);
        if (hdrSize >= 92 && hdrSize <= kSector) {
            auto copy = phdr;
            WriteLe32(copy.data() + 16, 0);
            report.primaryHeaderValid = (Crc32(copy.data(), hdrSize) == storedCrc);
        }
        pMyLba = ReadLe64(phdr.data() + 24);
        pAltLba = ReadLe64(phdr.data() + 32);
        pFirstUsable = ReadLe64(phdr.data() + 40);
        pLastUsable = ReadLe64(phdr.data() + 48);
        report.diskGuid = FormatGuid(phdr.data() + 56);
        pPartLba = ReadLe64(phdr.data() + 72);
        pNumParts = ReadLe32(phdr.data() + 80);
        pPartSize = ReadLe32(phdr.data() + 84);
        pStoredPartCrc = ReadLe32(phdr.data() + 88);
    }
    if (!report.primaryHeaderValid) {
        report.errors.push_back("Primary GPT header (LBA 1) signature or IEEE CRC32 check failed.");
    }

    // 3. Backup GPT header (alternate LBA == lastLba)
    std::array<uint8_t, kSector> bhdr{};
    uint64_t bMyLba = 0;
    uint64_t bAltLba = 0;
    uint64_t bFirstUsable = 0;
    uint64_t bLastUsable = 0;
    uint64_t bPartLba = 0;
    uint32_t bNumParts = 0;
    uint32_t bPartSize = 0;
    uint32_t bStoredPartCrc = 0;
    if (ReadAllAt(fd, bhdr.data(), bhdr.size(), lastLba * kSector) &&
        std::memcmp(bhdr.data(), "EFI PART", 8) == 0) {
        const uint32_t bhdrSize = ReadLe32(bhdr.data() + 12);
        const uint32_t bStoredCrc = ReadLe32(bhdr.data() + 16);
        if (bhdrSize >= 92 && bhdrSize <= kSector) {
            auto copy = bhdr;
            WriteLe32(copy.data() + 16, 0);
            report.backupHeaderValid = (Crc32(copy.data(), bhdrSize) == bStoredCrc);
        }
        bMyLba = ReadLe64(bhdr.data() + 24);
        bAltLba = ReadLe64(bhdr.data() + 32);
        bFirstUsable = ReadLe64(bhdr.data() + 40);
        bLastUsable = ReadLe64(bhdr.data() + 48);
        bPartLba = ReadLe64(bhdr.data() + 72);
        bNumParts = ReadLe32(bhdr.data() + 80);
        bPartSize = ReadLe32(bhdr.data() + 84);
        bStoredPartCrc = ReadLe32(bhdr.data() + 88);
    }
    if (!report.backupHeaderValid) {
        report.errors.push_back("Backup GPT header (last LBA) signature or IEEE CRC32 check failed.");
    }

    report.headerMirrorSymmetric =
        report.primaryHeaderValid && report.backupHeaderValid &&
        pMyLba == 1 && pAltLba == lastLba &&
        bMyLba == lastLba && bAltLba == 1 &&
        pFirstUsable == bFirstUsable && pLastUsable == bLastUsable &&
        pNumParts == bNumParts && pPartSize == bPartSize &&
        std::memcmp(phdr.data() + 56, bhdr.data() + 56, 16) == 0;
    if (!report.headerMirrorSymmetric) {
        report.errors.push_back("Primary and backup GPT headers are not mirror-symmetric.");
    }

    report.usableLbaBoundsValid =
        pFirstUsable >= 2 && pLastUsable < lastLba && pFirstUsable <= pLastUsable;
    if (!report.usableLbaBoundsValid) {
        report.errors.push_back("GPT usable LBA bounds are out of range.");
    }

    // 4. Primary & backup partition entry arrays
    std::vector<uint8_t> pEntries;
    std::vector<uint8_t> bEntries;
    if (pNumParts > 0 && pNumParts <= 512 && pPartSize >= 128 && pPartSize <= 1024 &&
        bNumParts == pNumParts && bPartSize == pPartSize) {
        const size_t arrayBytes = static_cast<size_t>(pNumParts) * pPartSize;
        if (pPartLba * kSector + arrayBytes <= report.virtualSizeBytes) {
            pEntries.resize(arrayBytes);
            if (ReadAllAt(fd, pEntries.data(), arrayBytes, pPartLba * kSector)) {
                report.primaryEntriesCrcValid = (Crc32(pEntries.data(), arrayBytes) == pStoredPartCrc);
            }
        }
        if (bPartLba * kSector + arrayBytes <= report.virtualSizeBytes) {
            bEntries.resize(arrayBytes);
            if (ReadAllAt(fd, bEntries.data(), arrayBytes, bPartLba * kSector)) {
                report.backupEntriesCrcValid = (Crc32(bEntries.data(), arrayBytes) == bStoredPartCrc);
            }
        }
        if (!pEntries.empty() && pEntries.size() == bEntries.size()) {
            report.entryArraysMatch = (pEntries == bEntries);
        }
    }
    if (!report.primaryEntriesCrcValid) report.errors.push_back("Primary GPT partition entry array CRC32 mismatch.");
    if (!report.backupEntriesCrcValid) report.errors.push_back("Backup GPT partition entry array CRC32 mismatch.");
    if (!report.entryArraysMatch) report.errors.push_back("Primary and backup GPT partition entry arrays do not match byte-for-byte.");

    // 5. Partition ranges, non-overlap, and Windows 11 ARM64 required GUIDs
    struct Span { uint64_t start; uint64_t end; };
    std::vector<Span> spans;
    bool boundsOk = true;
    if (!pEntries.empty() && pPartSize >= 128) {
        for (uint32_t i = 0; i < pNumParts; ++i) {
            const uint8_t* e = pEntries.data() + static_cast<size_t>(i) * pPartSize;
            bool allZero = true;
            for (size_t b = 0; b < 16; ++b) {
                if (e[b] != 0) { allZero = false; break; }
            }
            if (allZero) continue;
            ++report.partitionCount;
            const uint64_t s = ReadLe64(e + 32);
            const uint64_t end = ReadLe64(e + 40);
            if (s < pFirstUsable || end > pLastUsable || end < s) {
                boundsOk = false;
                report.errors.push_back("Partition " + std::to_string(i + 1) + " falls outside usable LBA range.");
            }
            spans.push_back({s, end});
            if (std::memcmp(e, kGuidEfiSystem.data(), 16) == 0) report.hasEfiSystemPartition = true;
            if (std::memcmp(e, kGuidMsReserved.data(), 16) == 0) report.hasMsReservedPartition = true;
            if (std::memcmp(e, kGuidBasicData.data(), 16) == 0) report.hasBasicDataPartition = true;
        }
    }
    bool noOverlap = boundsOk;
    for (size_t i = 0; i < spans.size() && noOverlap; ++i) {
        for (size_t j = i + 1; j < spans.size(); ++j) {
            if (spans[i].start <= spans[j].end && spans[j].start <= spans[i].end) {
                noOverlap = false;
                report.errors.push_back("Overlapping GPT partition ranges detected.");
                break;
            }
        }
    }
    report.partitionsNonOverlapping = noOverlap && report.partitionCount > 0;
    if (!report.hasEfiSystemPartition) report.errors.push_back("Missing EFI System Partition (ESP).");
    if (!report.hasMsReservedPartition) report.errors.push_back("Missing Microsoft Reserved Partition (MSR).");
    if (!report.hasBasicDataPartition) report.errors.push_back("Missing Basic Data Partition.");

    close(fd);
    report.allChecksPassed =
        report.protectiveMbrValid &&
        report.primaryHeaderValid &&
        report.backupHeaderValid &&
        report.headerMirrorSymmetric &&
        report.primaryEntriesCrcValid &&
        report.backupEntriesCrcValid &&
        report.entryArraysMatch &&
        report.usableLbaBoundsValid &&
        report.partitionsNonOverlapping &&
        report.hasEfiSystemPartition &&
        report.hasMsReservedPartition &&
        report.hasBasicDataPartition;

    report.summary = report.allChecksPassed
        ? ("PASS: GPT disk valid (" + std::to_string(report.partitionCount) +
           " partitions, primary+backup CRCs symmetric, ESP/MSR/BasicData verified).")
        : ("FAIL: GPT validation found " + std::to_string(report.errors.size()) + " issue(s).");
    return Result<GptValidationReport>::Ok(report);
}

std::string VirtualDiskManager::ValidationToJson(const GptValidationReport& r) {
    std::ostringstream oss;
    oss << "{"
        << "\"path\":" << json::Quote(r.path) << ","
        << "\"fileExists\":" << (r.fileExists ? "true" : "false") << ","
        << "\"isRawFormat\":" << (r.isRawFormat ? "true" : "false") << ","
        << "\"protectiveMbrValid\":" << (r.protectiveMbrValid ? "true" : "false") << ","
        << "\"primaryHeaderValid\":" << (r.primaryHeaderValid ? "true" : "false") << ","
        << "\"backupHeaderValid\":" << (r.backupHeaderValid ? "true" : "false") << ","
        << "\"headerMirrorSymmetric\":" << (r.headerMirrorSymmetric ? "true" : "false") << ","
        << "\"primaryEntriesCrcValid\":" << (r.primaryEntriesCrcValid ? "true" : "false") << ","
        << "\"backupEntriesCrcValid\":" << (r.backupEntriesCrcValid ? "true" : "false") << ","
        << "\"entryArraysMatch\":" << (r.entryArraysMatch ? "true" : "false") << ","
        << "\"usableLbaBoundsValid\":" << (r.usableLbaBoundsValid ? "true" : "false") << ","
        << "\"partitionsNonOverlapping\":" << (r.partitionsNonOverlapping ? "true" : "false") << ","
        << "\"hasEfiSystemPartition\":" << (r.hasEfiSystemPartition ? "true" : "false") << ","
        << "\"hasMsReservedPartition\":" << (r.hasMsReservedPartition ? "true" : "false") << ","
        << "\"hasBasicDataPartition\":" << (r.hasBasicDataPartition ? "true" : "false") << ","
        << "\"allChecksPassed\":" << (r.allChecksPassed ? "true" : "false") << ","
        << "\"virtualSizeBytes\":" << r.virtualSizeBytes << ","
        << "\"allocatedBytes\":" << r.allocatedBytes << ","
        << "\"partitionCount\":" << r.partitionCount << ","
        << "\"diskGuid\":" << json::Quote(r.diskGuid) << ","
        << "\"summary\":" << json::Quote(r.summary) << ","
        << "\"errors\":[";
    for (size_t i = 0; i < r.errors.size(); ++i) {
        if (i > 0) oss << ",";
        oss << json::Quote(r.errors[i]);
    }
    oss << "]}";
    return oss.str();
}

} // namespace windroid
