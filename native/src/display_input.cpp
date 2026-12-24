#include "windroid/display_input.hpp"

#include <cstring>

namespace windroid {

ErrorInfo DisplayBuffer::WriteFrame(
    uint32_t width,
    uint32_t height,
    PixelFormat format,
    const uint8_t* srcPixels,
    size_t srcBytes,
    uint32_t strideBytes,
    DirtyRect dirty) {
    if (width == 0 || height == 0 || srcPixels == nullptr) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Invalid framebuffer dimensions or null pixels");
    }
    if (width > kMaxDimension || height > kMaxDimension) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Framebuffer exceeds max supported dimension");
    }
    const uint32_t rowBytes = width * 4u;
    const uint32_t actualStride = strideBytes == 0 ? rowBytes : strideBytes;
    if (actualStride < rowBytes) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Framebuffer stride smaller than row width");
    }
    const size_t requiredSrcBytes = static_cast<size_t>(actualStride) * (height - 1u) + rowBytes;
    if (srcBytes < requiredSrcBytes) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Source pixel buffer smaller than required frame size");
    }

    const size_t packedBytes = static_cast<size_t>(rowBytes) * height;
    std::lock_guard<std::mutex> lock(mutex_);
    pixels_.resize(packedBytes);
    if (actualStride == rowBytes) {
        std::memcpy(pixels_.data(), srcPixels, packedBytes);
    } else {
        for (uint32_t y = 0; y < height; ++y) {
            std::memcpy(
                pixels_.data() + static_cast<size_t>(y) * rowBytes,
                srcPixels + static_cast<size_t>(y) * actualStride,
                rowBytes);
        }
    }

    width_ = width;
    height_ = height;
    strideBytes_ = rowBytes;
    format_ = format;
    if (dirty.width == 0 || dirty.height == 0 || dirty.x >= width || dirty.y >= height) {
        dirty_ = DirtyRect{0, 0, width, height};
    } else {
        dirty_.x = dirty.x;
        dirty_.y = dirty.y;
        dirty_.width = (dirty.x + dirty.width > width) ? (width - dirty.x) : dirty.width;
        dirty_.height = (dirty.y + dirty.height > height) ? (height - dirty.y) : dirty.height;
    }
    ++sequence_;
    return ErrorInfo::Success();
}

bool DisplayBuffer::ReadLatestIfNewer(
    uint64_t lastSeenSequence,
    std::vector<uint8_t>& outPixels,
    DisplayFrameView& outMeta) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sequence_ == 0 || sequence_ <= lastSeenSequence || pixels_.empty()) {
        return false;
    }
    outPixels = pixels_;
    outMeta = DisplayFrameView{
        width_,
        height_,
        strideBytes_,
        format_,
        sequence_,
        dirty_,
        outPixels.data(),
        outPixels.size(),
    };
    return true;
}

bool DisplayBuffer::HasFrame() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sequence_ > 0 && !pixels_.empty();
}

uint64_t DisplayBuffer::Sequence() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sequence_;
}

void DisplayBuffer::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    pixels_.clear();
    width_ = 0;
    height_ = 0;
    strideBytes_ = 0;
    dirty_ = {};
    sequence_ = 0;
}

InputEventQueue::InputEventQueue(size_t maxQueueSize)
    : maxQueueSize_(maxQueueSize == 0 ? 1 : maxQueueSize) {}

bool InputEventQueue::Push(const InputEvent& event) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool dropped = false;
    if (queue_.size() >= maxQueueSize_) {
        queue_.pop_front();
        ++droppedCount_;
        dropped = true;
    }
    queue_.push_back(event);
    return !dropped;
}

bool InputEventQueue::Pop(InputEvent& outEvent) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (queue_.empty()) return false;
    outEvent = queue_.front();
    queue_.pop_front();
    return true;
}

std::vector<InputEvent> InputEventQueue::Drain(size_t maxCount) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<InputEvent> out;
    size_t n = queue_.size() < maxCount ? queue_.size() : maxCount;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(queue_.front());
        queue_.pop_front();
    }
    return out;
}

size_t InputEventQueue::Size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}

uint64_t InputEventQueue::DroppedCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return droppedCount_;
}

void InputEventQueue::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.clear();
}

} // namespace windroid
