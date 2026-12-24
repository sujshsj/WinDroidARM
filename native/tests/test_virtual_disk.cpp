#include "test_framework.hpp"
#include "windroid/virtual_disk.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

int main() {
    using namespace windroid;

    // IEEE 802.3 CRC32 standard test vector ("123456789" -> 0xCBF43926)
    const char* vec = "123456789";
    W_CHECK(VirtualDiskManager::Crc32(reinterpret_cast<const uint8_t*>(vec), 9) == 0xCBF43926u);

    // Reject out-of-range disk size
    W_CHECK(!VirtualDiskManager::CreateSparseRawDisk("/tmp/windroid_bad.img", 5, true).HasValue());

    // Create genuine 24 GiB sparse raw disk with GPT + ESP + MSR + Basic Data
    const std::string path = "/tmp/windroid_test_gpt.img";
    auto created = VirtualDiskManager::CreateSparseRawDisk(path, 24, true);
    W_CHECK(created.HasValue());
    if (created.HasValue()) {
        const auto& d = created.Value();
        W_CHECK(d.format == DiskFormat::RAW);
        W_CHECK(d.virtualSizeBytes == 24ULL * 1024ULL * 1024ULL * 1024ULL);
        W_CHECK(d.allocatedBytes < 16ULL * 1024ULL * 1024ULL); // Confirm truly sparse
        W_CHECK(d.hasProtectiveMbr);
        W_CHECK(d.hasValidGptHeader);
        W_CHECK(d.hasValidBackupGpt);
        W_CHECK(d.hasValidPartitionCrc);
        W_CHECK(d.hasEfiSystemPartition);
        W_CHECK(d.partitions.size() == 3);
        W_CHECK(d.partitions[0].isEfiSystem);
        W_CHECK(d.partitions[1].isMsReserved);
        W_CHECK(d.partitions[2].isBasicData);

        const std::string json = VirtualDiskManager::ToJson(d);
        W_CHECK(json.find("\"hasEfiSystemPartition\":true") != std::string::npos);
        W_CHECK(json.find("C12A7328-F81F-11D2-BA4B-00A0C93EC93B") != std::string::npos);
    }
    std::remove(path.c_str());

    // Detect QCOW2 header metadata cleanly
    const std::string qpath = "/tmp/windroid_test_qcow2.qcow2";
    {
        std::vector<uint8_t> hdr(128, 0);
        hdr[0] = 'Q'; hdr[1] = 'F'; hdr[2] = 'I'; hdr[3] = 0xFB;
        hdr[7] = 3;   // version 3
        hdr[23] = 16; // cluster_bits = 16 -> 64 KiB
        // virtual size = 32 GiB (0x0000000800000000) big-endian at offset 24
        hdr[27] = 0x08;
        std::ofstream out(qpath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(hdr.data()), static_cast<std::streamsize>(hdr.size()));
    }
    auto qinfo = VirtualDiskManager::InspectDisk(qpath);
    W_CHECK(qinfo.HasValue());
    W_CHECK(qinfo.Value().format == DiskFormat::QCOW2);
    W_CHECK(qinfo.Value().qcow2Version == 3);
    W_CHECK(qinfo.Value().qcow2ClusterSize == 65536u);
    W_CHECK(qinfo.Value().virtualSizeBytes == 32ULL * 1024ULL * 1024ULL * 1024ULL);
    std::remove(qpath.c_str());

    return wtest::Summary("test_virtual_disk");
}
