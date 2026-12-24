#include "test_framework.hpp"
#include "windroid/logger.hpp"
#include "windroid/performance_engine.hpp"
#include "windroid/recovery_manager.hpp"
#include "windroid/resource_manager.hpp"
#include "windroid/session_manager.hpp"

int main() {
    using namespace windroid;

    // Logger ring buffer bounding
    Logger::Instance().Clear();
    Logger::Instance().SetCapacity(3);
    Logger::Instance().Info("T", "one");
    Logger::Instance().Info("T", "two");
    Logger::Instance().Info("T", "three");
    Logger::Instance().Warn("T", "four");
    auto snap = Logger::Instance().Snapshot(10);
    W_CHECK(snap.size() == 3);
    W_CHECK(snap.front().message == "two");
    W_CHECK(snap.back().message == "four");
    Logger::Instance().SetCapacity(500);

    // SessionManager transitions
    SessionManager sm;
    W_CHECK(sm.State() == SessionState::IDLE);
    W_CHECK(!sm.TransitionTo(SessionState::ACTIVE, "skip init").Ok());
    W_CHECK(sm.TransitionTo(SessionState::INITIALIZING, "init").Ok());
    W_CHECK(sm.SessionId() == 1);
    W_CHECK(sm.TransitionTo(SessionState::ACTIVE, "ready").Ok());
    W_CHECK(sm.TransitionTo(SessionState::PAUSED, "bg").Ok());
    W_CHECK(sm.TransitionTo(SessionState::ACTIVE, "fg").Ok());
    W_CHECK(sm.TransitionTo(SessionState::STOPPING, "stop").Ok());
    W_CHECK(sm.TransitionTo(SessionState::STOPPED, "done").Ok());
    W_CHECK(sm.History().size() == 6);

    // RecoveryManager bounded retry + circuit breaker + non-retryable rejection
    RecoveryManager rm(RecoveryPolicy{3, 100, 1000, 10000});
    auto r1 = rm.RecordFailure("gpu", ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "lost"), 1000);
    W_CHECK(r1.shouldRetry && r1.recommendedDelayMs == 100);
    auto r2 = rm.RecordFailure("gpu", ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "lost"), 1100);
    W_CHECK(r2.shouldRetry && r2.recommendedDelayMs == 200);
    auto r3 = rm.RecordFailure("gpu", ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "lost"), 1300);
    W_CHECK(r3.shouldRetry && r3.recommendedDelayMs == 400);
    auto r4 = rm.RecordFailure("gpu", ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "lost"), 1700);
    W_CHECK(!r4.shouldRetry && r4.circuitBreakerOpen);
    rm.RecordSuccess("gpu");
    W_CHECK(!rm.IsCircuitOpen("gpu"));
    auto perm = rm.RecordFailure("vm", ErrorInfo::Make(ErrorCode::PERMISSION_DENIED, "selinux"), 2000);
    W_CHECK(!perm.shouldRetry && perm.circuitBreakerOpen);

    // ResourceManager budget enforcement & leak detection
    ResourceManager res(1024);
    auto a1 = res.RegisterAllocation(ResourceKind::GUEST_TEXTURE, 600, "tex");
    W_CHECK(a1.HasValue());
    auto a2 = res.RegisterAllocation(ResourceKind::STAGING_BUFFER, 500, "too big");
    W_CHECK(!a2.HasValue() && a2.Error().code == ErrorCode::OUT_OF_MEMORY);
    W_CHECK(res.HasLeaks());
    W_CHECK(res.ReleaseAllocation(a1.Value()).Ok());
    W_CHECK(!res.HasLeaks());
    W_CHECK(res.Stats().rejectedAllocations == 1);

    // PerformanceEngine real frame intervals + thermal caps
    PerformanceEngine perf;
    perf.SetHostCpuCount(8);
    perf.SetThermalState(ThermalState::NORMAL);
    W_CHECK(perf.RecommendVcpuCount(6) == 6);
    perf.SetThermalState(ThermalState::MODERATE);
    W_CHECK(perf.RecommendVcpuCount(6) == 4);
    perf.SetThermalState(ThermalState::SEVERE);
    W_CHECK(perf.RecommendVcpuCount(6) == 2);
    W_CHECK(perf.EffectiveTargetFps() == 30);
    for (int i = 0; i < 20; ++i) {
        perf.RecordFrame(16.67);
    }
    auto ps = perf.Snapshot();
    W_CHECK(ps.framesPresented == 20);
    W_CHECK_NEAR(ps.measuredFps, 59.988, 0.5);
    W_CHECK_NEAR(ps.p95FrameTimeMs, 16.67, 0.01);

    return wtest::Summary("test_core");
}
