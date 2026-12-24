#pragma once

#include "windroid/compatibility_db.hpp"

#include <string>

namespace windroid {

class VulkanDetector {
public:
    static GpuInfo Detect();
    static std::string FormatApiVersion(uint32_t version);
    static std::string VendorIdToName(uint32_t vendorId);
    static std::string ToJson(const GpuInfo& gpu);
};

} // namespace windroid
