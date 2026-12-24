#version 450

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants {
    // mode: 0 = M0 host diagnostic grid (clearly not Windows), 1 = guest 2D framebuffer
    uint mode;
    uint swizzleBgra;
    float timeSec;
    float aspectScaleX;
    float aspectScaleY;
    uint reserved0;
    uint reserved1;
    uint reserved2;
} pc;

layout(binding = 0) uniform sampler2D uFramebuffer;

void main() {
    if (pc.mode == 0u) {
        // Neutral technical diagnostic pattern for verifying Vulkan swapchain presentation.
        vec2 uv = clamp(vTexCoord, 0.0, 1.0);
        float gx = abs(fract(uv.x * 16.0 - 0.5) - 0.5) / max(fwidth(uv.x * 16.0), 0.001);
        float gy = abs(fract(uv.y * 9.0 - 0.5) - 0.5) / max(fwidth(uv.y * 9.0), 0.001);
        float line = 1.0 - min(min(gx, gy), 1.0);
        float pulse = 0.5 + 0.5 * sin(pc.timeSec * 1.5);
        vec3 base = mix(vec3(0.05, 0.07, 0.11), vec3(0.08, 0.11, 0.17), uv.y);
        vec3 grid = vec3(0.14, 0.36 + 0.08 * pulse, 0.52);
        vec3 color = mix(base, grid, line * 0.45);
        // Subtle corner calibration bar.
        if (uv.y < 0.04) {
            float bar = smoothstep(0.0, 1.0, uv.x);
            color = mix(vec3(0.07, 0.52, 0.72), vec3(0.16, 0.74, 0.58), bar);
        }
        outColor = vec4(color, 1.0);
        return;
    }

    vec2 centered = (vTexCoord - 0.5) / vec2(max(pc.aspectScaleX, 0.0001), max(pc.aspectScaleY, 0.0001)) + 0.5;
    if (centered.x < 0.0 || centered.x > 1.0 || centered.y < 0.0 || centered.y > 1.0) {
        outColor = vec4(0.02, 0.02, 0.03, 1.0);
        return;
    }

    vec4 texel = texture(uFramebuffer, centered);
    if (pc.swizzleBgra != 0u) {
        texel = texel.bgra;
    }
    outColor = vec4(texel.rgb, 1.0);
}
