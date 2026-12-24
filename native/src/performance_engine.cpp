#include "windroid/performance_engine.hpp"

#include "windroid/json_util.hpp"

#include <algorithm>
#include <numeric>
#include <sstream>
#include <vector>

namespace windroid {

const char* ToString(ThermalState state) {
    switch (state) {
        case ThermalState::NORMAL: return "NORMAL";
        case ThermalState::LIGHT: return "LIGHT";
        case ThermalState::MODERATE: return "MODERATE";
        case ThermalState::SEVERE: return "SEVERE";
        case ThermalState::CRITICAL: return "CRITICAL";
    }
    return "NORMAL";
}

void PerformanceEngine::RecordFrame(double frameTimeMs) {
    if (frameTimeMs <= 0.0 || frameTimeMs > 60000.0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    ++framesPresented_;
    if (frameSamplesMs_.size() >= kMaxSamples) {
        frameSamplesMs_.pop_front();
    }
    frameSamplesMs_.push_back(frameTimeMs);
}

void PerformanceEngine::RecordDroppedFrame() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++framesDropped_;
}

void PerformanceEngine::SetThermalState(ThermalState state) {
    std::lock_guard<std::mutex> lock(mutex_);
    thermalState_ = state;
}

void PerformanceEngine::SetHostCpuCount(int32_t hostCores) {
    std::lock_guard<std::mutex> lock(mutex_);
    hostCpuCount_ = hostCores > 0 ? hostCores : 1;
}

int32_t PerformanceEngine::RecommendVcpuCount(int32_t requestedCores) const {
    std::lock_guard<std::mutex> lock(mutex_);
    // Reserve at least 1 host core for Android UI/compositor when host has >= 4 cores.
    int32_t safeMax = hostCpuCount_ >= 4 ? (hostCpuCount_ - 2) : (hostCpuCount_ > 1 ? hostCpuCount_ - 1 : 1);
    if (safeMax < 1) safeMax = 1;
    if (safeMax > 8) safeMax = 8;

    int32_t thermalCap = safeMax;
    switch (thermalState_) {
        case ThermalState::NORMAL:
        case ThermalState::LIGHT:
            break;
        case ThermalState::MODERATE:
            thermalCap = std::min(safeMax, 4);
            break;
        case ThermalState::SEVERE:
        case ThermalState::CRITICAL:
            thermalCap = std::min(safeMax, 2);
            break;
    }

    int32_t target = requestedCores > 0 ? requestedCores : 2;
    return std::max(1, std::min(target, thermalCap));
}

uint32_t PerformanceEngine::EffectiveTargetFps() const {
    std::lock_guard<std::mutex> lock(mutex_);
    switch (thermalState_) {
        case ThermalState::NORMAL:
        case ThermalState::LIGHT:
            return 60;
        case ThermalState::MODERATE:
            return 45;
        case ThermalState::SEVERE:
            return 30;
        case ThermalState::CRITICAL:
            return 15;
    }
    return 60;
}

PerformanceSnapshot PerformanceEngine::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    PerformanceSnapshot snap;
    snap.framesPresented = framesPresented_;
    snap.framesDropped = framesDropped_;
    snap.thermalState = thermalState_;

    switch (thermalState_) {
        case ThermalState::NORMAL:
        case ThermalState::LIGHT:
            snap.targetFpsCap = 60;
            snap.recommendedFrameSkip = 0;
            break;
        case ThermalState::MODERATE:
            snap.targetFpsCap = 45;
            snap.recommendedFrameSkip = 0;
            break;
        case ThermalState::SEVERE:
            snap.targetFpsCap = 30;
            snap.recommendedFrameSkip = 1;
            break;
        case ThermalState::CRITICAL:
            snap.targetFpsCap = 15;
            snap.recommendedFrameSkip = 2;
            break;
    }

    int32_t safeMax = hostCpuCount_ >= 4 ? (hostCpuCount_ - 2) : (hostCpuCount_ > 1 ? hostCpuCount_ - 1 : 1);
    safeMax = std::clamp(safeMax, 1, 8);
    if (thermalState_ == ThermalState::SEVERE || thermalState_ == ThermalState::CRITICAL) {
        safeMax = std::min(safeMax, 2);
    } else if (thermalState_ == ThermalState::MODERATE) {
        safeMax = std::min(safeMax, 4);
    }
    snap.recommendedVcpuCount = safeMax;

    if (!frameSamplesMs_.empty()) {
        double sum = std::accumulate(frameSamplesMs_.begin(), frameSamplesMs_.end(), 0.0);
        snap.avgFrameTimeMs = sum / static_cast<double>(frameSamplesMs_.size());
        if (snap.avgFrameTimeMs > 0.0) {
            snap.measuredFps = 1000.0 / snap.avgFrameTimeMs;
        }
        std::vector<double> sorted(frameSamplesMs_.begin(), frameSamplesMs_.end());
        std::sort(sorted.begin(), sorted.end());
        size_t idx = static_cast<size_t>(static_cast<double>(sorted.size() - 1) * 0.95);
        snap.p95FrameTimeMs = sorted[idx];
    }
    return snap;
}

void PerformanceEngine::Reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    frameSamplesMs_.clear();
    framesPresented_ = 0;
    framesDropped_ = 0;
}

std::string PerformanceEngine::ToJson(const PerformanceSnapshot& snap) {
    std::ostringstream oss;
    oss << "{"
        << "\"framesPresented\":" << snap.framesPresented << ","
        << "\"framesDropped\":" << snap.framesDropped << ","
        << "\"avgFrameTimeMs\":" << snap.avgFrameTimeMs << ","
        << "\"p95FrameTimeMs\":" << snap.p95FrameTimeMs << ","
        << "\"measuredFps\":" << snap.measuredFps << ","
        << "\"targetFpsCap\":" << snap.targetFpsCap << ","
        << "\"thermalState\":" << json::Quote(ToString(snap.thermalState)) << ","
        << "\"recommendedVcpuCount\":" << snap.recommendedVcpuCount << ","
        << "\"recommendedFrameSkip\":" << snap.recommendedFrameSkip
        << "}";
    return oss.str();
}

} // namespace windroid
