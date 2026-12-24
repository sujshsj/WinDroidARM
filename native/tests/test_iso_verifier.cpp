#include "test_framework.hpp"
#include "windroid/iso_verifier.hpp"

#include <cstring>
#include <fstream>
#include <vector>

int main() {
    using namespace windroid;

    // NIST FIPS 180-4 SHA-256 test vectors
    W_CHECK(IsoVerifier::Sha256Hex("") ==
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    W_CHECK(IsoVerifier::Sha256Hex("abc") ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    W_CHECK(IsoVerifier::Sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    // Constant-time checksum matcher
    W_CHECK(IsoVerifier::VerifyChecksumMatch(
        "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD",
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"));
    W_CHECK(!IsoVerifier::VerifyChecksumMatch(
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "0000000000000000000000000000000000000000000000000000000000000000"));
    W_CHECK(!IsoVerifier::VerifyChecksumMatch("short", "short"));

    // Synthetic ISO-9660 PVD sector parsing
    uint8_t sector[2048]{};
    sector[0] = 0x01;
    std::memcpy(sector + 1, "CD001", 5);
    std::memcpy(sector + 8, "UEFI_SYSTEM", 11);
    std::memcpy(sector + 40, "CCCOMA_A64FRE_EN-US_DV9", 23);
    std::memcpy(sector + 318, "MICROSOFT CORPORATION", 21);

    IsoMetadata meta;
    W_CHECK(IsoVerifier::ParseIso9660Pvd(sector, meta));
    W_CHECK(meta.hasIso9660Signature);
    W_CHECK(meta.volumeId == "CCCOMA_A64FRE_EN-US_DV9");
    W_CHECK(meta.publisherId == "MICROSOFT CORPORATION");

    // Inspect temporary ISO file on disk
    const std::string tmpPath = "/tmp/windroid_test_iso.iso";
    {
        std::ofstream out(tmpPath, std::ios::binary);
        std::vector<uint8_t> zeros(16 * 2048, 0);
        out.write(reinterpret_cast<const char*>(zeros.data()), static_cast<std::streamsize>(zeros.size()));
        out.write(reinterpret_cast<const char*>(sector), sizeof(sector));
    }
    auto inspectRes = IsoVerifier::InspectIsoFile(tmpPath, true);
    W_CHECK(inspectRes.HasValue());
    W_CHECK(inspectRes.Value().hasIso9660Signature);
    W_CHECK(inspectRes.Value().sha256Hex.size() == 64);
    W_CHECK(!inspectRes.Value().likelyBootableWindowsMedia); // Too small to be real Windows ISO.
    std::remove(tmpPath.c_str());

    return wtest::Summary("test_iso_verifier");
}
