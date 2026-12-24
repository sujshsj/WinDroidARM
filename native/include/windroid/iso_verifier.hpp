#pragma once

#include "windroid/types.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace windroid {

struct IsoMetadata {
    std::string path;
    uint64_t fileSizeBytes = 0;
    bool hasIso9660Signature = false;
    bool hasUdfSignature = false;
    std::string volumeId;
    std::string publisherId;
    std::string systemId;
    std::string applicationId;
    std::string sha256Hex;
    bool likelyBootableWindowsMedia = false;
    std::string note;
};

// Pure C++20 SHA-256 (FIPS 180-4) and ISO-9660/UDF primary volume descriptor inspector.
class IsoVerifier {
public:
    using ProgressCallback = std::function<bool(uint64_t bytesRead, uint64_t totalBytes)>;

    static std::string Sha256Hex(const uint8_t* data, size_t size);
    static std::string Sha256Hex(const std::string& text);
    static Result<std::string> ComputeFileSha256(
        const std::string& path,
        ProgressCallback progress = nullptr);

    static Result<IsoMetadata> InspectIsoFile(const std::string& path, bool computeSha256 = false);
    static bool VerifyChecksumMatch(const std::string& computedHex, const std::string& expectedHex);
    static std::string ToJson(const IsoMetadata& meta);

    static bool ParseIso9660Pvd(const uint8_t sector[2048], IsoMetadata& out);
};

} // namespace windroid
