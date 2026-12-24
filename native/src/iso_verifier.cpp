#include "windroid/iso_verifier.hpp"

#include "windroid/json_util.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace windroid {
namespace {

constexpr std::array<uint32_t, 64> kSha256K = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline uint32_t Rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }

class Sha256Ctx {
public:
    void Update(const uint8_t* data, size_t len) {
        for (size_t i = 0; i < len; ++i) {
            buffer_[bufLen_++] = data[i];
            if (bufLen_ == 64) {
                Transform(buffer_.data());
                bitCount_ += 512;
                bufLen_ = 0;
            }
        }
    }

    std::array<uint8_t, 32> Final() {
        bitCount_ += static_cast<uint64_t>(bufLen_) * 8u;
        buffer_[bufLen_++] = 0x80u;
        if (bufLen_ > 56) {
            while (bufLen_ < 64) buffer_[bufLen_++] = 0;
            Transform(buffer_.data());
            bufLen_ = 0;
        }
        while (bufLen_ < 56) buffer_[bufLen_++] = 0;
        for (int i = 7; i >= 0; --i) {
            buffer_[bufLen_++] = static_cast<uint8_t>((bitCount_ >> (i * 8)) & 0xFFu);
        }
        Transform(buffer_.data());
        std::array<uint8_t, 32> out{};
        for (size_t i = 0; i < 8; ++i) {
            out[i * 4 + 0] = static_cast<uint8_t>((state_[i] >> 24) & 0xFFu);
            out[i * 4 + 1] = static_cast<uint8_t>((state_[i] >> 16) & 0xFFu);
            out[i * 4 + 2] = static_cast<uint8_t>((state_[i] >> 8) & 0xFFu);
            out[i * 4 + 3] = static_cast<uint8_t>(state_[i] & 0xFFu);
        }
        return out;
    }

    static std::string DigestToHex(const std::array<uint8_t, 32>& digest) {
        std::ostringstream oss;
        oss << std::hex << std::setfill('0');
        for (uint8_t b : digest) {
            oss << std::setw(2) << static_cast<unsigned>(b);
        }
        return oss.str();
    }

private:
    void Transform(const uint8_t block[64]) {
        uint32_t w[64];
        for (size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4 + 0]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (size_t i = 16; i < 64; ++i) {
            uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (size_t i = 0; i < 64; ++i) {
            uint32_t S1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = h + S1 + ch + kSha256K[i] + w[i];
            uint32_t S0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;

            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

    std::array<uint32_t, 8> state_ = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };
    std::array<uint8_t, 64> buffer_{};
    size_t bufLen_ = 0;
    uint64_t bitCount_ = 0;
};

std::string TrimIsoField(const uint8_t* ptr, size_t len) {
    std::string s(reinterpret_cast<const char*>(ptr), len);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
    size_t start = 0;
    while (start < s.size() && s[start] == ' ') ++start;
    return s.substr(start);
}

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

std::string IsoVerifier::Sha256Hex(const uint8_t* data, size_t size) {
    Sha256Ctx ctx;
    if (data && size > 0) ctx.Update(data, size);
    return Sha256Ctx::DigestToHex(ctx.Final());
}

std::string IsoVerifier::Sha256Hex(const std::string& text) {
    return Sha256Hex(reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

Result<std::string> IsoVerifier::ComputeFileSha256(const std::string& path, ProgressCallback progress) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return Result<std::string>::Err(ErrorCode::IO_ERROR, "Unable to open file for SHA-256", path);
    }
    const auto endPos = in.tellg();
    if (endPos < 0) {
        return Result<std::string>::Err(ErrorCode::IO_ERROR, "Unable to determine file size", path);
    }
    const uint64_t total = static_cast<uint64_t>(endPos);
    in.seekg(0, std::ios::beg);

    Sha256Ctx ctx;
    std::vector<uint8_t> buf(1024 * 1024);
    uint64_t readTotal = 0;
    while (in) {
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        const auto got = in.gcount();
        if (got > 0) {
            ctx.Update(buf.data(), static_cast<size_t>(got));
            readTotal += static_cast<uint64_t>(got);
            if (progress && !progress(readTotal, total)) {
                return Result<std::string>::Err(ErrorCode::INVALID_STATE, "SHA-256 cancelled by caller");
            }
        }
    }
    return Result<std::string>::Ok(Sha256Ctx::DigestToHex(ctx.Final()));
}

bool IsoVerifier::ParseIso9660Pvd(const uint8_t sector[2048], IsoMetadata& out) {
    if (sector[0] != 0x01) return false;
    if (std::memcmp(sector + 1, "CD001", 5) != 0) return false;
    out.hasIso9660Signature = true;
    out.systemId = TrimIsoField(sector + 8, 32);
    out.volumeId = TrimIsoField(sector + 40, 32);
    out.publisherId = TrimIsoField(sector + 318, 128);
    out.applicationId = TrimIsoField(sector + 574, 128);
    return true;
}

Result<IsoMetadata> IsoVerifier::InspectIsoFile(const std::string& path, bool computeSha256) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return Result<IsoMetadata>::Err(ErrorCode::IO_ERROR, "Unable to open ISO file", path);
    }
    const auto endPos = in.tellg();
    if (endPos < 0) {
        return Result<IsoMetadata>::Err(ErrorCode::IO_ERROR, "Failed reading ISO file length", path);
    }

    IsoMetadata meta;
    meta.path = path;
    meta.fileSizeBytes = static_cast<uint64_t>(endPos);

    constexpr uint64_t kSectorSize = 2048;
    constexpr uint64_t kPvdOffset = 16 * kSectorSize;
    if (meta.fileSizeBytes >= kPvdOffset + kSectorSize) {
        uint8_t sector[2048]{};
        in.seekg(static_cast<std::streamoff>(kPvdOffset), std::ios::beg);
        in.read(reinterpret_cast<char*>(sector), sizeof(sector));
        if (in.gcount() == static_cast<std::streamsize>(sizeof(sector))) {
            ParseIso9660Pvd(sector, meta);
        }
        // Check subsequent volume descriptors for UDF markers ("BEA01", "NSR02", "NSR03").
        for (uint64_t idx = 17; idx < 24 && (idx * kSectorSize + kSectorSize) <= meta.fileSizeBytes; ++idx) {
            in.seekg(static_cast<std::streamoff>(idx * kSectorSize), std::ios::beg);
            in.read(reinterpret_cast<char*>(sector), sizeof(sector));
            if (in.gcount() != static_cast<std::streamsize>(sizeof(sector))) break;
            if (std::memcmp(sector + 1, "BEA01", 5) == 0 ||
                std::memcmp(sector + 1, "NSR02", 5) == 0 ||
                std::memcmp(sector + 1, "NSR03", 5) == 0) {
                meta.hasUdfSignature = true;
            }
            if (std::memcmp(sector + 1, "TEA01", 5) == 0) break;
        }
    }

    const std::string lowerVol = ToLower(meta.volumeId);
    const std::string lowerPub = ToLower(meta.publisherId);
    if ((meta.hasIso9660Signature || meta.hasUdfSignature) &&
        meta.fileSizeBytes >= 1024ULL * 1024ULL * 1024ULL &&
        (lowerVol.find("cccoma_a64") != std::string::npos ||
         lowerVol.find("arm64") != std::string::npos ||
         lowerVol.find("win11") != std::string::npos ||
         lowerPub.find("microsoft") != std::string::npos)) {
        meta.likelyBootableWindowsMedia = true;
        meta.note = "ISO structure matches expected Windows ARM64 optical image layout. Verify SHA-256 against Microsoft's published value before use.";
    } else if (meta.hasIso9660Signature || meta.hasUdfSignature) {
        meta.note = "Valid ISO-9660/UDF container, but volume metadata does not confirm official Windows 11 ARM64 media.";
    } else {
        meta.note = "File lacks ISO-9660 (CD001) and UDF signatures; may be truncated, corrupted, or not an ISO image.";
    }

    if (computeSha256) {
        auto hashRes = ComputeFileSha256(path);
        if (!hashRes) {
            return Result<IsoMetadata>::Err(hashRes.Error());
        }
        meta.sha256Hex = hashRes.Value();
    }
    return Result<IsoMetadata>::Ok(meta);
}

bool IsoVerifier::VerifyChecksumMatch(const std::string& computedHex, const std::string& expectedHex) {
    auto norm = [](const std::string& s) {
        std::string out;
        for (unsigned char c : s) {
            if (!std::isspace(c)) out.push_back(static_cast<char>(std::tolower(c)));
        }
        return out;
    };
    const std::string a = norm(computedHex);
    const std::string b = norm(expectedHex);
    if (a.size() != 64 || b.size() != 64) return false;
    // Constant-time comparison.
    unsigned char diff = 0;
    for (size_t i = 0; i < 64; ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

std::string IsoVerifier::ToJson(const IsoMetadata& meta) {
    std::ostringstream oss;
    oss << "{"
        << "\"path\":" << json::Quote(meta.path) << ","
        << "\"fileSizeBytes\":" << meta.fileSizeBytes << ","
        << "\"hasIso9660Signature\":" << (meta.hasIso9660Signature ? "true" : "false") << ","
        << "\"hasUdfSignature\":" << (meta.hasUdfSignature ? "true" : "false") << ","
        << "\"volumeId\":" << json::Quote(meta.volumeId) << ","
        << "\"publisherId\":" << json::Quote(meta.publisherId) << ","
        << "\"systemId\":" << json::Quote(meta.systemId) << ","
        << "\"applicationId\":" << json::Quote(meta.applicationId) << ","
        << "\"sha256Hex\":" << json::Quote(meta.sha256Hex) << ","
        << "\"likelyBootableWindowsMedia\":" << (meta.likelyBootableWindowsMedia ? "true" : "false") << ","
        << "\"note\":" << json::Quote(meta.note)
        << "}";
    return oss.str();
}

} // namespace windroid
