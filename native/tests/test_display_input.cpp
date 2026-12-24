#include "test_framework.hpp"
#include "windroid/display_input.hpp"

#include <vector>

int main() {
    using namespace windroid;

    // DisplayBuffer validation, stride packing, dirty rect clamping
    DisplayBuffer fb;
    W_CHECK(!fb.HasFrame());
    W_CHECK(!fb.WriteFrame(0, 10, PixelFormat::BGRA8888, nullptr, 0).Ok());

    const uint32_t w = 4, h = 2, stride = 24; // 16 useful bytes + 8 padding bytes per row
    std::vector<uint8_t> src(stride * h, 0xAA);
    for (uint32_t x = 0; x < 16; ++x) src[x] = static_cast<uint8_t>(x);
    for (uint32_t x = 0; x < 16; ++x) src[stride + x] = static_cast<uint8_t>(100 + x);

    W_CHECK(fb.WriteFrame(w, h, PixelFormat::BGRA8888, src.data(), src.size(), stride, DirtyRect{2, 1, 10, 10}).Ok());
    W_CHECK(fb.HasFrame());
    W_CHECK(fb.Sequence() == 1);

    std::vector<uint8_t> out;
    DisplayFrameView meta{};
    W_CHECK(fb.ReadLatestIfNewer(0, out, meta));
    W_CHECK(meta.width == 4 && meta.height == 2 && meta.byteSize == 32);
    W_CHECK(out[0] == 0 && out[16] == 100);
    W_CHECK(meta.dirty.x == 2 && meta.dirty.y == 1 && meta.dirty.width == 2 && meta.dirty.height == 1);
    W_CHECK(!fb.ReadLatestIfNewer(1, out, meta)); // No newer frame

    // InputEventQueue bounded FIFO behavior
    InputEventQueue iq(3);
    W_CHECK(iq.Push(InputEvent{InputEventType::KEY_DOWN, 1, 0, 0, 0, 1}));
    W_CHECK(iq.Push(InputEvent{InputEventType::KEY_UP, 1, 0, 0, 0, 2}));
    W_CHECK(iq.Push(InputEvent{InputEventType::MOUSE_MOVE, 0, 0.5f, 0.5f, 0, 3}));
    W_CHECK(!iq.Push(InputEvent{InputEventType::TOUCH_DOWN, 0, 0.1f, 0.2f, 0, 4}));
    W_CHECK(iq.Size() == 3);
    W_CHECK(iq.DroppedCount() == 1);
    auto drained = iq.Drain(10);
    W_CHECK(drained.size() == 3);
    W_CHECK(drained[0].type == InputEventType::KEY_UP);
    W_CHECK(drained[2].type == InputEventType::TOUCH_DOWN);

    return wtest::Summary("test_display_input");
}
