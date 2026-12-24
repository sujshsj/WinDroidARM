#include "windroid/resource_manager.hpp"

#include "windroid/logger.hpp"

namespace windroid {

ResourceManager::ResourceManager(uint64_t budgetBytes) : budgetBytes_(budgetBytes) {}

ResourceManager::~ResourceManager() {
    if (HasLeaks()) {
        Logger::Instance().Warn("ResourceManager", "Destroying ResourceManager with unreleased allocations");
    }
}

Result<uint64_t> ResourceManager::RegisterAllocation(
    ResourceKind kind,
    uint64_t sizeBytes,
    const std::string& label) {
    if (sizeBytes == 0) {
        return Result<uint64_t>::Err(ErrorCode::INVALID_ARGUMENT, "Allocation size must be > 0", label);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (activeBytes_ > budgetBytes_ || sizeBytes > (budgetBytes_ - activeBytes_)) {
        ++rejectedAllocations_;
        return Result<uint64_t>::Err(
            ErrorCode::OUT_OF_MEMORY,
            "Graphics resource budget exceeded",
            label);
    }
    const uint64_t id = nextId_++;
    active_.emplace(id, ResourceRecord{id, kind, sizeBytes, label});
    activeBytes_ += sizeBytes;
    if (activeBytes_ > peakBytes_) {
        peakBytes_ = activeBytes_;
    }
    ++totalAllocations_;
    return Result<uint64_t>::Ok(id);
}

ErrorInfo ResourceManager::ReleaseAllocation(uint64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = active_.find(id);
    if (it == active_.end()) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Unknown resource allocation id");
    }
    activeBytes_ -= it->second.sizeBytes;
    active_.erase(it);
    ++totalReleases_;
    return ErrorInfo::Success();
}

void ResourceManager::ReleaseAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    totalReleases_ += active_.size();
    active_.clear();
    activeBytes_ = 0;
}

void ResourceManager::SetBudget(uint64_t budgetBytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    budgetBytes_ = budgetBytes;
}

ResourceStats ResourceManager::Stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return ResourceStats{
        active_.size(),
        activeBytes_,
        peakBytes_,
        budgetBytes_,
        totalAllocations_,
        totalReleases_,
        rejectedAllocations_,
    };
}

bool ResourceManager::HasLeaks() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !active_.empty();
}

} // namespace windroid
