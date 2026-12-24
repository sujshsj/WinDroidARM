#pragma once

#include "windroid/vm_backend.hpp"

#include <memory>
#include <vector>

namespace windroid {

class AvfPkvmBackend final : public IVmBackend {
public:
    BackendType Type() const override { return BackendType::AVF_PKVM; }
    std::string Name() const override { return "AVF / pKVM (crosvm)"; }
    VmBackendInfo Probe(const HardwareInfo& hw) const override;
    ErrorInfo Configure(const VmConfig& config) override;
    ErrorInfo Start() override;
    ErrorInfo Pause() override;
    ErrorInfo Resume() override;
    ErrorInfo Shutdown() override;
    ErrorInfo SendInput(const InputEvent& event) override;
    VmState State() const override { return state_; }
    std::string LastError() const override { return lastError_; }

private:
    VmState state_ = VmState::UNAVAILABLE;
    VmConfig config_;
    std::string lastError_;
};

class GunyahBackend final : public IVmBackend {
public:
    BackendType Type() const override { return BackendType::QUALCOMM_GUNYAH; }
    std::string Name() const override { return "Qualcomm Gunyah"; }
    VmBackendInfo Probe(const HardwareInfo& hw) const override;
    ErrorInfo Configure(const VmConfig& config) override;
    ErrorInfo Start() override;
    ErrorInfo Pause() override;
    ErrorInfo Resume() override;
    ErrorInfo Shutdown() override;
    ErrorInfo SendInput(const InputEvent& event) override;
    VmState State() const override { return state_; }
    std::string LastError() const override { return lastError_; }

private:
    VmState state_ = VmState::UNAVAILABLE;
    std::string lastError_;
};

class GenieZoneBackend final : public IVmBackend {
public:
    BackendType Type() const override { return BackendType::MEDIATEK_GENIEZONE; }
    std::string Name() const override { return "MediaTek GenieZone"; }
    VmBackendInfo Probe(const HardwareInfo& hw) const override;
    ErrorInfo Configure(const VmConfig& config) override;
    ErrorInfo Start() override;
    ErrorInfo Pause() override;
    ErrorInfo Resume() override;
    ErrorInfo Shutdown() override;
    ErrorInfo SendInput(const InputEvent& event) override;
    VmState State() const override { return state_; }
    std::string LastError() const override { return lastError_; }

private:
    VmState state_ = VmState::UNAVAILABLE;
    std::string lastError_;
};

class DirectKvmBackend final : public IVmBackend {
public:
    BackendType Type() const override { return BackendType::DIRECT_KVM; }
    std::string Name() const override { return "Direct KVM (/dev/kvm)"; }
    VmBackendInfo Probe(const HardwareInfo& hw) const override;
    ErrorInfo Configure(const VmConfig& config) override;
    ErrorInfo Start() override;
    ErrorInfo Pause() override;
    ErrorInfo Resume() override;
    ErrorInfo Shutdown() override;
    ErrorInfo SendInput(const InputEvent& event) override;
    VmState State() const override { return state_; }
    std::string LastError() const override { return lastError_; }

private:
    VmState state_ = VmState::UNAVAILABLE;
    std::string lastError_;
};

class UserspaceArm64Backend final : public IVmBackend {
public:
    BackendType Type() const override { return BackendType::USERSPACE_ARM64; }
    std::string Name() const override { return "Userspace ARM64 VMM"; }
    VmBackendInfo Probe(const HardwareInfo& hw) const override;
    ErrorInfo Configure(const VmConfig& config) override;
    ErrorInfo Start() override;
    ErrorInfo Pause() override;
    ErrorInfo Resume() override;
    ErrorInfo Shutdown() override;
    ErrorInfo SendInput(const InputEvent& event) override;
    VmState State() const override { return state_; }
    std::string LastError() const override { return lastError_; }

private:
    VmState state_ = VmState::UNAVAILABLE;
    std::string lastError_;
};

class BackendRegistry {
public:
    BackendRegistry();

    void RegisterBackend(std::unique_ptr<IVmBackend> backend);
    size_t BackendCount() const { return backends_.size(); }

    std::vector<VmBackendInfo> ProbeAll(const HardwareInfo& hw) const;
    IVmBackend* FindBackend(BackendType type);
    IVmBackend* SelectBestBackend(const HardwareInfo& hw, BackendType preferred = BackendType::NONE);
    std::string ProbeAllToJson(const HardwareInfo& hw) const;
    std::string DescribeAllCapabilitiesToJson(const HardwareInfo& hw) const;

private:
    std::vector<std::unique_ptr<IVmBackend>> backends_;
};

} // namespace windroid
