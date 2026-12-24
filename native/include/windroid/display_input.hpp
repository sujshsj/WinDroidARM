#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace windroid {

enum class PixelFormat : int32_t {
    RGBA8888 = 0,
    BGRA8888 = 1,
};

struct DirtyRect {
    uint32_t x = 0;
    uint32_t y = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct DisplayFrameView {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t strideBytes = 0;
    PixelFormat format = PixelFormat::BGRA8888;
    uint64_t sequence = 0;
    DirtyRect dirty;
    const uint8_t* pixels = nullptr;
    size_t byteSize = 0;
};

// Lock-bounded double-buffered 2D scanout buffer for guest display -> host Vulkan presentation.
class DisplayBuffer {
public:
    DisplayBuffer() = default;

    ErrorInfo WriteFrame(
        uint32_t width,
        uint32_t height,
        PixelFormat format,
        const uint8_t* srcPixels,
        size_t srcBytes,
        uint32_t strideBytes = 0,
        DirtyRect dirty = {});

    // Copies the latest frame out if sequence > lastSeenSequence. Returns true if updated.
    bool ReadLatestIfNewer(uint64_t lastSeenSequence, std::vector<uint8_t>& outPixels, DisplayFrameView& outMeta) const;
    bool HasFrame() const;
    uint64_t Sequence() const;
    void Clear();

private:
    static constexpr uint32_t kMaxDimension = 7680;
    mutable std::mutex mutex_;
    std::vector<uint8_t> pixels_;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint32_t strideBytes_ = 0;
    PixelFormat format_ = PixelFormat::BGRA8888;
    DirtyRect dirty_;
    uint64_t sequence_ = 0;
};

enum class InputEventType : int32_t {
    KEY_DOWN = 0,
    KEY_UP = 1,
    MOUSE_MOVE = 2,
    MOUSE_BUTTON_DOWN = 3,
    MOUSE_BUTTON_UP = 4,
    MOUSE_WHEEL = 5,
    TOUCH_DOWN = 6,
    TOUCH_MOVE = 7,
    TOUCH_UP = 8,
};

struct InputEvent {
    InputEventType type = InputEventType::KEY_DOWN;
    int32_t code = 0;      // Android keycode / mouse button / pointer id
    float x = 0.0f;        // Normalized [0, 1] for absolute pointer/touch, or delta for wheel
    float y = 0.0f;
    int32_t modifiers = 0; // Bitmask: 1=Shift, 2=Ctrl, 4=Alt, 8=Meta
    int64_t timestampMs = 0;
};

class InputEventQueue {
public:
    explicit InputEventQueue(size_t maxQueueSize = 512);

    // Returns false if queue is saturated (oldest event dropped to avoid unbounded memory growth).
    bool Push(const InputEvent& event);
    bool Pop(InputEvent& outEvent);
    std::vector<InputEvent> Drain(size_t maxCount = 64);
    size_t Size() const;
    uint64_t DroppedCount() const;
    void Clear();

private:
    size_t maxQueueSize_;
    mutable std::mutex mutex_;
    std::deque<InputEvent> queue_;
    uint64_t droppedCount_ = 0;
};

} // namespace windroid
