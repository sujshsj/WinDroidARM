#pragma once

#include "windroid/types.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>

namespace windroid {

enum class ResourceKind : int32_t {
    STAGING_BUFFER = 0,
    GUEST_TEXTURE = 1,
    COMMAND_BUFFER = 2,
    SURFACE_ATTACHMENT = 3,
};

struct ResourceRecord {
    uint64_t id = 0;
    ResourceKind kind = ResourceKind::STAGING_BUFFER;
    uint64_t sizeBytes = 0;
    std::string label;
};

struct ResourceStats {
    uint64_t activeCount = 0;
    uint64_t activeBytes = 0;
    uint64_t peakBytes = 0;
    uint64_t budgetBytes = 0;
    uint64_t totalAllocations = 0;
    uint64_t totalReleases = 0;
    uint64_t rejectedAllocations = 0;
};

// Tracks host graphics memory budgets and enforces bounded allocations with leak detection.
class ResourceManager {
public:
    explicit ResourceManager(uint64_t budgetBytes = 256ULL * 1024ULL * 1024ULL);
    ~ResourceManager();

    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    Result<uint64_t> RegisterAllocation(ResourceKind kind, uint64_t sizeBytes, const std::string& label);
    ErrorInfo ReleaseAllocation(uint64_t id);
    void ReleaseAll();
    void SetBudget(uint64_t budgetBytes);

    ResourceStats Stats() const;
    bool HasLeaks() const;

private:
    mutable std::mutex mutex_;
    uint64_t nextId_ = 1;
    uint64_t budgetBytes_ = 0;
    uint64_t activeBytes_ = 0;
    uint64_t peakBytes_ = 0;
    uint64_t totalAllocations_ = 0;
    uint64_t totalReleases_ = 0;
    uint64_t rejectedAllocations_ = 0;
    std::unordered_map<uint64_t, ResourceRecord> active_;
};

} // namespace windroid
