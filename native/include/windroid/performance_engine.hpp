#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

namespace windroid {

enum class ThermalState : int32_t {
    NORMAL = 0,
    LIGHT = 1,
    MODERATE = 2,
    SEVERE = 3,
    CRITICAL = 4,
};

const char* ToString(ThermalState state);

struct PerformanceSnapshot {
    uint64_t framesPresented = 0;
    uint64_t framesDropped = 0;
    double avgFrameTimeMs = 0.0;
    double p95FrameTimeMs = 0.0;
    double measuredFps = 0.0; // Strictly derived from recorded frame intervals, never fabricated.
    uint32_t targetFpsCap = 60;
    ThermalState thermalState = ThermalState::NORMAL;
    int32_t recommendedVcpuCount = 2;
    uint32_t recommendedFrameSkip = 0;
};

class PerformanceEngine {
public:
    PerformanceEngine() = default;

    void RecordFrame(double frameTimeMs);
    void RecordDroppedFrame();
    void SetThermalState(ThermalState state);
    void SetHostCpuCount(int32_t hostCores);

    // Returns optimal virtual CPU count bounded by host cores and thermal headroom.
    int32_t RecommendVcpuCount(int32_t requestedCores) const;
    uint32_t EffectiveTargetFps() const;
    PerformanceSnapshot Snapshot() const;
    void Reset();

    static std::string ToJson(const PerformanceSnapshot& snap);

private:
    mutable std::mutex mutex_;
    std::deque<double> frameSamplesMs_;
    static constexpr size_t kMaxSamples = 120;
    uint64_t framesPresented_ = 0;
    uint64_t framesDropped_ = 0;
    ThermalState thermalState_ = ThermalState::NORMAL;
    int32_t hostCpuCount_ = 4;
};

} // namespace windroid
