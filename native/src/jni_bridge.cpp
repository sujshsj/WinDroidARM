#include "windroid/jni_bridge.hpp"

#include "windroid/boot_preflight.hpp"
#include "windroid/iso_boot_analyzer.hpp"
#include "windroid/iso_verifier.hpp"
#include "windroid/json_util.hpp"
#include "windroid/logger.hpp"
#include "windroid/tpm_interface.hpp"
#include "windroid/uefi_manager.hpp"
#include "windroid/virtual_disk.hpp"
#include "windroid/vulkan_detector.hpp"

#include <sstream>

#ifdef __ANDROID__
#include <android/native_window_jni.h>
#include <jni.h>
#endif

namespace windroid {

NativeCoreEngine::NativeCoreEngine()
    : renderer_(resourceManager_, perfEngine_, displayBuffer_) {
    Logger::Instance().Info("Core", "WinDroid ARM NativeCoreEngine initialized (C++20)");
}

NativeCoreEngine::~NativeCoreEngine() {
    ShutdownVm();
    ShutdownGraphics();
}

HardwareInfo NativeCoreEngine::ScanDevice(const std::string& storagePath) {
    HardwareDetector detector;
    HardwareInfo hw = detector.Detect(storagePath);
    perfEngine_.SetHostCpuCount(hw.cpuCoreCount);
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        lastHw_ = hw;
    }
    Logger::Instance().Info(
        "Scanner",
        "Scanned host arch=" + hw.cpuArchitecture + " soc=" + hw.socName + " cores=" + std::to_string(hw.cpuCoreCount));
    return hw;
}

GpuInfo NativeCoreEngine::ProbeVulkan() {
    GpuInfo gpu = VulkanDetector::Detect();
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        lastGpu_ = gpu;
    }
    Logger::Instance().Info(
        "Vulkan",
        gpu.vulkanSupported
            ? ("Detected GPU: " + gpu.deviceName + " API " + VulkanDetector::FormatApiVersion(gpu.deviceApiVersion))
            : ("Vulkan unavailable: " + gpu.errorDetail));
    return gpu;
}

CompatibilityReport NativeCoreEngine::EvaluateCompatibility() {
    HardwareInfo hw;
    GpuInfo gpu;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        hw = lastHw_;
        gpu = lastGpu_;
    }
    auto avf = backendRegistry_.FindBackend(BackendType::AVF_PKVM)->Probe(hw).availability;
    auto gunyah = backendRegistry_.FindBackend(BackendType::QUALCOMM_GUNYAH)->Probe(hw).availability;
    auto gzvm = backendRegistry_.FindBackend(BackendType::MEDIATEK_GENIEZONE)->Probe(hw).availability;
    auto kvm = backendRegistry_.FindBackend(BackendType::DIRECT_KVM)->Probe(hw).availability;
    auto user = backendRegistry_.FindBackend(BackendType::USERSPACE_ARM64)->Probe(hw).availability;

    auto report = compatDb_.Evaluate(hw, gpu, avf, gunyah, gzvm, kvm, user);
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        lastCompat_ = report;
    }
    return report;
}

ErrorInfo NativeCoreEngine::InitializeGraphics(bool enableValidation) {
    auto trans = sessionManager_.TransitionTo(SessionState::INITIALIZING, "Initializing M0 Vulkan graphics");
    if (!trans.Ok()) return trans;

    auto err = renderer_.Initialize(enableValidation);
    if (!err.Ok()) {
        auto rec = recoveryManager_.RecordFailure("vulkan_init", err);
        sessionManager_.TransitionTo(SessionState::ERROR, err.message + " (" + rec.reason + ")");
        return err;
    }
    recoveryManager_.RecordSuccess("vulkan_init");
    return sessionManager_.TransitionTo(SessionState::ACTIVE, "M0 Vulkan renderer initialized");
}

ErrorInfo NativeCoreEngine::AttachSurface(void* nativeWindow, uint32_t width, uint32_t height) {
    return renderer_.AttachSurface(nativeWindow, width, height);
}

ErrorInfo NativeCoreEngine::ResizeSurface(uint32_t width, uint32_t height) {
    return renderer_.ResizeSurface(width, height);
}

void NativeCoreEngine::DetachSurface() {
    renderer_.DetachSurface();
}

ErrorInfo NativeCoreEngine::RenderFrame() {
    auto err = renderer_.RenderFrame();
    if (!err.Ok()) {
        recoveryManager_.RecordFailure("vulkan_render", err);
    } else {
        recoveryManager_.RecordSuccess("vulkan_render");
    }
    return err;
}

void NativeCoreEngine::ShutdownGraphics() {
    renderer_.Shutdown();
    if (sessionManager_.State() == SessionState::ACTIVE ||
        sessionManager_.State() == SessionState::PAUSED ||
        sessionManager_.State() == SessionState::INITIALIZING) {
        sessionManager_.TransitionTo(SessionState::STOPPING, "Shutting down graphics");
        sessionManager_.TransitionTo(SessionState::STOPPED, "Graphics resources released");
    }
}

ErrorInfo NativeCoreEngine::ConfigureAndStartVm(const VmConfig& config) {
    HardwareInfo hw = LastHardwareInfo();
    auto valErr = ValidateVmConfig(config, hw);
    if (!valErr.Ok()) {
        sessionManager_.RecordError(valErr.message);
        return valErr;
    }
    IVmBackend* backend = backendRegistry_.SelectBestBackend(hw, config.preferredBackend);
    if (!backend) {
        auto err = ErrorInfo::Make(
            ErrorCode::NOT_AVAILABLE,
            "No accessible virtualization backend available on this device. Review compatibility blockers before launching a Windows 11 ARM64 VM.");
        sessionManager_.RecordError(err.message);
        Logger::Instance().Warn("VM", err.message);
        return err;
    }
    auto cfgErr = backend->Configure(config);
    if (!cfgErr.Ok()) {
        sessionManager_.RecordError(cfgErr.message);
        return cfgErr;
    }
    auto startErr = backend->Start();
    if (!startErr.Ok()) {
        sessionManager_.RecordError(startErr.message);
        return startErr;
    }
    activeBackend_ = backend;
    return ErrorInfo::Success();
}

ErrorInfo NativeCoreEngine::PauseVm() {
    if (!activeBackend_) {
        return ErrorInfo::Make(ErrorCode::INVALID_STATE, "No active VM backend to pause");
    }
    return activeBackend_->Pause();
}

ErrorInfo NativeCoreEngine::ResumeVm() {
    if (!activeBackend_) {
        return ErrorInfo::Make(ErrorCode::INVALID_STATE, "No active VM backend to resume");
    }
    return activeBackend_->Resume();
}

ErrorInfo NativeCoreEngine::ShutdownVm() {
    if (!activeBackend_) {
        return ErrorInfo::Success();
    }
    auto err = activeBackend_->Shutdown();
    activeBackend_ = nullptr;
    return err;
}

bool NativeCoreEngine::PushInput(const InputEvent& event) {
    bool ok = inputQueue_.Push(event);
    if (activeBackend_) {
        activeBackend_->SendInput(event);
    }
    return ok;
}

void NativeCoreEngine::SetThermalState(ThermalState state) {
    perfEngine_.SetThermalState(state);
}

HardwareInfo NativeCoreEngine::LastHardwareInfo() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return lastHw_;
}

void NativeCoreEngine::UpdateHardwareInfo(const HardwareInfo& hw) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    lastHw_ = hw;
}

GpuInfo NativeCoreEngine::LastGpuInfo() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return lastGpu_;
}

std::string NativeCoreEngine::GetFullReportJson() const {
    HardwareInfo hw;
    GpuInfo gpu;
    CompatibilityReport compat;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        hw = lastHw_;
        gpu = lastGpu_;
        compat = lastCompat_;
    }
    std::ostringstream oss;
    oss << "{"
        << "\"hardware\":" << HardwareDetector::ToJson(hw) << ","
        << "\"gpu\":" << VulkanDetector::ToJson(gpu) << ","
        << "\"compatibility\":" << CompatibilityDatabase::ToJson(compat) << ","
        << "\"backends\":" << backendRegistry_.ProbeAllToJson(hw) << ","
        << "\"renderer\":" << VulkanRenderer::StatusToJson(renderer_.Status()) << ","
        << "\"performance\":" << PerformanceEngine::ToJson(perfEngine_.Snapshot()) << ","
        << "\"sessionState\":" << json::Quote(ToString(sessionManager_.State())) << ","
        << "\"sessionError\":" << json::Quote(sessionManager_.LastError()) << ","
        << "\"activeVmState\":" << json::Quote(activeBackend_ ? ToString(activeBackend_->State()) : ToString(VmState::UNAVAILABLE))
        << "}";
    return oss.str();
}

std::string NativeCoreEngine::GetRecentLogs(size_t maxEntries) const {
    return Logger::Instance().FormatRecentAsText(maxEntries);
}

void NativeCoreEngine::ClearLogs() {
    Logger::Instance().Clear();
}

} // namespace windroid

#ifdef __ANDROID__
namespace {

windroid::NativeCoreEngine& Engine() {
    static windroid::NativeCoreEngine engine;
    return engine;
}

std::string FromJString(JNIEnv* env, jstring js) {
    if (!js) return {};
    const char* chars = env->GetStringUTFChars(js, nullptr);
    if (!chars) return {};
    std::string out(chars);
    env->ReleaseStringUTFChars(js, chars);
    return out;
}

jstring ToJString(JNIEnv* env, const std::string& s) {
    return env->NewStringUTF(s.c_str());
}

} // namespace

extern "C" {

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeScanAndEvaluate(
    JNIEnv* env,
    jobject,
    jstring storagePath,
    jstring manufacturer,
    jstring model,
    jstring socName,
    jstring board,
    jstring primaryAbi,
    jstring androidRelease,
    jint sdkInt,
    jlong totalRamBytes,
    jlong availRamBytes,
    jlong totalStorageBytes,
    jlong availStorageBytes,
    jboolean avfManagePerm,
    jboolean avfCustomPerm) {
    auto& engine = Engine();
    auto hw = engine.ScanDevice(FromJString(env, storagePath));
    windroid::HardwareDetector::ApplyAndroidHints(
        hw,
        FromJString(env, manufacturer),
        FromJString(env, model),
        FromJString(env, socName),
        FromJString(env, board),
        FromJString(env, primaryAbi),
        FromJString(env, androidRelease),
        static_cast<int32_t>(sdkInt),
        static_cast<uint64_t>(totalRamBytes > 0 ? totalRamBytes : 0),
        static_cast<uint64_t>(availRamBytes > 0 ? availRamBytes : 0),
        static_cast<uint64_t>(totalStorageBytes > 0 ? totalStorageBytes : 0),
        static_cast<uint64_t>(availStorageBytes > 0 ? availStorageBytes : 0),
        avfManagePerm == JNI_TRUE,
        avfCustomPerm == JNI_TRUE);
    engine.UpdateHardwareInfo(hw);
    engine.ProbeVulkan();
    // Re-evaluate using enriched Android hardware info.
    auto avf = engine.Backends().FindBackend(windroid::BackendType::AVF_PKVM)->Probe(hw).availability;
    auto gunyah = engine.Backends().FindBackend(windroid::BackendType::QUALCOMM_GUNYAH)->Probe(hw).availability;
    auto gzvm = engine.Backends().FindBackend(windroid::BackendType::MEDIATEK_GENIEZONE)->Probe(hw).availability;
    auto kvm = engine.Backends().FindBackend(windroid::BackendType::DIRECT_KVM)->Probe(hw).availability;
    auto usr = engine.Backends().FindBackend(windroid::BackendType::USERSPACE_ARM64)->Probe(hw).availability;
    auto compat = engine.CompatDb().Evaluate(hw, engine.LastGpuInfo(), avf, gunyah, gzvm, kvm, usr);

    std::ostringstream oss;
    oss << "{"
        << "\"hardware\":" << windroid::HardwareDetector::ToJson(hw) << ","
        << "\"gpu\":" << windroid::VulkanDetector::ToJson(engine.LastGpuInfo()) << ","
        << "\"compatibility\":" << windroid::CompatibilityDatabase::ToJson(compat) << ","
        << "\"backends\":" << engine.Backends().ProbeAllToJson(hw) << ","
        << "\"performance\":" << windroid::PerformanceEngine::ToJson(engine.Performance().Snapshot())
        << "}";
    return ToJString(env, oss.str());
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeGetFullReportJson(JNIEnv* env, jobject) {
    return ToJString(env, Engine().GetFullReportJson());
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeGetCompatProfilesJson(JNIEnv* env, jobject) {
    return ToJString(env, Engine().CompatDb().ProfilesToJson());
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeInitGraphics(JNIEnv* env, jobject, jboolean validation) {
    auto err = Engine().InitializeGraphics(validation == JNI_TRUE);
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeAttachSurface(
    JNIEnv* env, jobject, jobject surface, jint width, jint height) {
    if (!surface) return ToJString(env, "INVALID_ARGUMENT: Surface is null");
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (!window) return ToJString(env, "INVALID_ARGUMENT: ANativeWindow_fromSurface returned null");
    auto err = Engine().AttachSurface(window, static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    ANativeWindow_release(window);
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeResizeSurface(JNIEnv* env, jobject, jint width, jint height) {
    auto err = Engine().ResizeSurface(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT void JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeDetachSurface(JNIEnv*, jobject) {
    Engine().DetachSurface();
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeRenderFrame(JNIEnv* env, jobject) {
    auto err = Engine().RenderFrame();
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT void JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeShutdownGraphics(JNIEnv*, jobject) {
    Engine().ShutdownGraphics();
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeStartVm(
    JNIEnv* env,
    jobject,
    jint vcpus,
    jlong memoryMb,
    jlong diskGb,
    jstring isoPath,
    jboolean secureBoot,
    jboolean tpm2,
    jboolean networking,
    jint displayW,
    jint displayH) {
    windroid::VmConfig cfg;
    cfg.vcpuCount = static_cast<uint32_t>(vcpus > 0 ? vcpus : 2);
    cfg.memoryMb = static_cast<uint64_t>(memoryMb > 0 ? memoryMb : 4096);
    cfg.diskSizeGb = static_cast<uint64_t>(diskGb > 0 ? diskGb : 32);
    cfg.isoPath = FromJString(env, isoPath);
    cfg.enableSecureBoot = (secureBoot == JNI_TRUE);
    cfg.enableTpm2 = (tpm2 == JNI_TRUE);
    cfg.enableNetworking = (networking == JNI_TRUE);
    cfg.displayWidth = static_cast<uint32_t>(displayW > 0 ? displayW : 1280);
    cfg.displayHeight = static_cast<uint32_t>(displayH > 0 ? displayH : 720);
    auto err = Engine().ConfigureAndStartVm(cfg);
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativePauseVm(JNIEnv* env, jobject) {
    auto err = Engine().PauseVm();
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeResumeVm(JNIEnv* env, jobject) {
    auto err = Engine().ResumeVm();
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeShutdownVm(JNIEnv* env, jobject) {
    auto err = Engine().ShutdownVm();
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT jboolean JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativePushInput(
    JNIEnv*, jobject, jint type, jint code, jfloat x, jfloat y, jint modifiers, jlong tsMs) {
    windroid::InputEvent evt;
    evt.type = static_cast<windroid::InputEventType>(type);
    evt.code = static_cast<int32_t>(code);
    evt.x = static_cast<float>(x);
    evt.y = static_cast<float>(y);
    evt.modifiers = static_cast<int32_t>(modifiers);
    evt.timestampMs = static_cast<int64_t>(tsMs);
    return Engine().PushInput(evt) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeSetThermalState(JNIEnv*, jobject, jint level) {
    Engine().SetThermalState(static_cast<windroid::ThermalState>(level));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeInspectIso(JNIEnv* env, jobject, jstring path, jboolean computeSha256) {
    auto res = windroid::IsoVerifier::InspectIsoFile(FromJString(env, path), computeSha256 == JNI_TRUE);
    if (!res) {
        return ToJString(env, "{\"error\":" + windroid::json::Quote(res.Error().message) + "}");
    }
    return ToJString(env, windroid::IsoVerifier::ToJson(res.Value()));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeGetRecentLogs(JNIEnv* env, jobject, jint maxEntries) {
    return ToJString(env, Engine().GetRecentLogs(static_cast<size_t>(maxEntries > 0 ? maxEntries : 200)));
}

JNIEXPORT void JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeClearLogs(JNIEnv*, jobject) {
    Engine().ClearLogs();
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeCreateVirtualDisk(
    JNIEnv* env, jobject, jstring path, jlong sizeGb, jboolean initGpt) {
    auto res = windroid::VirtualDiskManager::CreateSparseRawDisk(
        FromJString(env, path),
        static_cast<uint64_t>(sizeGb > 0 ? sizeGb : 32),
        initGpt == JNI_TRUE);
    if (!res) {
        return ToJString(env, "{\"error\":" + windroid::json::Quote(res.Error().message) + "}");
    }
    return ToJString(env, windroid::VirtualDiskManager::ToJson(res.Value()));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeInspectVirtualDisk(
    JNIEnv* env, jobject, jstring path) {
    auto res = windroid::VirtualDiskManager::InspectDisk(FromJString(env, path));
    if (!res) {
        return ToJString(env, "{\"error\":" + windroid::json::Quote(res.Error().message) + "}");
    }
    return ToJString(env, windroid::VirtualDiskManager::ToJson(res.Value()));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeInspectUefiFirmware(
    JNIEnv* env, jobject, jstring path, jboolean computeSha256) {
    auto res = windroid::UefiFirmwareManager::InspectFirmwareFile(
        FromJString(env, path), computeSha256 == JNI_TRUE);
    if (!res) {
        return ToJString(env, "{\"error\":" + windroid::json::Quote(res.Error().message) + "}");
    }
    return ToJString(env, windroid::UefiFirmwareManager::ToJson(res.Value()));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativePrepareNvramVars(
    JNIEnv* env, jobject, jstring templatePath, jstring destPath, jboolean overwrite) {
    auto err = windroid::UefiFirmwareManager::PrepareNvramVarsCopy(
        FromJString(env, templatePath), FromJString(env, destPath), overwrite == JNI_TRUE);
    return ToJString(env, err.Ok() ? "OK" : (std::string(windroid::ToString(err.code)) + ": " + err.message));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeProbeTpm(
    JNIEnv* env, jobject, jstring swtpmSocketPath) {
    return ToJString(env, windroid::TpmProbe::ToJson(windroid::TpmProbe::Probe(FromJString(env, swtpmSocketPath))));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeEvaluateBootPreflight(
    JNIEnv* env,
    jobject,
    jint vcpus,
    jlong memoryMb,
    jlong diskGb,
    jstring isoPath,
    jstring diskPath,
    jstring uefiCodePath,
    jstring uefiVarsPath,
    jstring swtpmSocketPath,
    jboolean secureBoot,
    jboolean tpm2,
    jboolean networking,
    jint displayW,
    jint displayH) {
    auto& engine = Engine();
    auto hw = engine.LastHardwareInfo();
    auto gpu = engine.LastGpuInfo();
    auto backends = engine.Backends().ProbeAll(hw);

    windroid::BootPreflightInput input;
    input.vmConfig.vcpuCount = static_cast<uint32_t>(vcpus > 0 ? vcpus : 2);
    input.vmConfig.memoryMb = static_cast<uint64_t>(memoryMb > 0 ? memoryMb : 4096);
    input.vmConfig.diskSizeGb = static_cast<uint64_t>(diskGb > 0 ? diskGb : 32);
    input.vmConfig.isoPath = FromJString(env, isoPath);
    input.vmConfig.diskImagePath = FromJString(env, diskPath);
    input.vmConfig.enableSecureBoot = (secureBoot == JNI_TRUE);
    input.vmConfig.enableTpm2 = (tpm2 == JNI_TRUE);
    input.vmConfig.enableNetworking = (networking == JNI_TRUE);
    input.vmConfig.displayWidth = static_cast<uint32_t>(displayW > 0 ? displayW : 1280);
    input.vmConfig.displayHeight = static_cast<uint32_t>(displayH > 0 ? displayH : 720);
    input.uefiCodePath = FromJString(env, uefiCodePath);
    input.uefiVarsPath = FromJString(env, uefiVarsPath);
    input.swtpmSocketPath = FromJString(env, swtpmSocketPath);

    auto report = windroid::BootPreflightChecker::Evaluate(hw, gpu, backends, input);
    return ToJString(env, windroid::BootPreflightChecker::ToJson(report));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeAnalyzeIsoBoot(JNIEnv* env, jobject, jstring path) {
    auto res = windroid::IsoBootAnalyzer::AnalyzeIsoFile(FromJString(env, path));
    if (!res) {
        return ToJString(env, "{\"error\":" + windroid::json::Quote(res.Error().message) + "}");
    }
    return ToJString(env, windroid::IsoBootAnalyzer::ToJson(res.Value()));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeValidateVirtualDisk(JNIEnv* env, jobject, jstring path) {
    auto res = windroid::VirtualDiskManager::ValidateGptDisk(FromJString(env, path));
    if (!res) {
        return ToJString(env, "{\"error\":" + windroid::json::Quote(res.Error().message) + "}");
    }
    return ToJString(env, windroid::VirtualDiskManager::ValidationToJson(res.Value()));
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeGetUefiFirmwareCatalogJson(JNIEnv* env, jobject) {
    return ToJString(env, windroid::UefiFirmwareManager::CatalogToJson());
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeGetSoftwareTpmCatalogJson(JNIEnv* env, jobject) {
    return ToJString(env, windroid::TpmProbe::CatalogToJson());
}

JNIEXPORT jstring JNICALL
Java_org_windroid_arm_nativecore_NativeBridge_nativeGetVmmCapabilitiesJson(JNIEnv* env, jobject) {
    auto& engine = Engine();
    return ToJString(env, engine.Backends().DescribeAllCapabilitiesToJson(engine.LastHardwareInfo()));
}

} // extern "C"
#endif
