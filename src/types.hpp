#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace doom {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }

    float dot(const Vec2& o) const { return x * o.x + y * o.y; }
    float len_sq() const { return x * x + y * y; }
    float len() const { return std::sqrt(len_sq()); }
    Vec2 normalized() const {
        float l = len();
        if (l < 1e-6f) return {0.0f, 0.0f};
        return {x / l, y / l};
    }
};

struct Color {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;

    static constexpr Color rgb(uint8_t r, uint8_t g, uint8_t b) {
        return {r, g, b, 255};
    }
    static constexpr Color rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        return {r, g, b, a};
    }
};

inline uint8_t clamp_u8(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return static_cast<uint8_t>(v);
}

inline Color shade_color(Color c, float factor) {
    return {
        clamp_u8(static_cast<int>(c.r * factor)),
        clamp_u8(static_cast<int>(c.g * factor)),
        clamp_u8(static_cast<int>(c.b * factor)),
        c.a
    };
}

inline Color lerp_color(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return {
        clamp_u8(static_cast<int>(a.r + (b.r - a.r) * t)),
        clamp_u8(static_cast<int>(a.g + (b.g - a.g) * t)),
        clamp_u8(static_cast<int>(a.b + (b.b - a.b) * t)),
        255
    };
}

struct Framebuffer {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgb; // packed RGB, 3 bytes per pixel

    void resize(int w, int h) {
        if (w < 1) w = 1;
        if (h < 1) h = 1;
        if (w == width && h == height && static_cast<int>(rgb.size()) == w * h * 3) return;
        width = w;
        height = h;
        rgb.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 3, 0);
    }

    void clear(Color c = Color::rgb(0, 0, 0)) {
        for (int i = 0; i < width * height; ++i) {
            rgb[i * 3 + 0] = c.r;
            rgb[i * 3 + 1] = c.g;
            rgb[i * 3 + 2] = c.b;
        }
    }

    inline void set_pixel(int x, int y, Color c) {
        if (x < 0 || x >= width || y < 0 || y >= height) return;
        size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 3;
        rgb[idx + 0] = c.r;
        rgb[idx + 1] = c.g;
        rgb[idx + 2] = c.b;
    }

    inline void blend_pixel(int x, int y, Color c) {
        if (x < 0 || x >= width || y < 0 || y >= height || c.a == 0) return;
        size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 3;
        if (c.a == 255) {
            rgb[idx + 0] = c.r;
            rgb[idx + 1] = c.g;
            rgb[idx + 2] = c.b;
            return;
        }
        int a = c.a;
        int inv = 255 - a;
        rgb[idx + 0] = static_cast<uint8_t>((rgb[idx + 0] * inv + c.r * a) >> 8);
        rgb[idx + 1] = static_cast<uint8_t>((rgb[idx + 1] * inv + c.g * a) >> 8);
        rgb[idx + 2] = static_cast<uint8_t>((rgb[idx + 2] * inv + c.b * a) >> 8);
    }

    inline Color get_pixel(int x, int y) const {
        if (x < 0 || x >= width || y < 0 || y >= height) return {0, 0, 0, 255};
        size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 3;
        return {rgb[idx + 0], rgb[idx + 1], rgb[idx + 2], 255};
    }

    void fill_rect(int x, int y, int w, int h, Color c) {
        int x0 = std::max(0, x);
        int y0 = std::max(0, y);
        int x1 = std::min(width, x + w);
        int y1 = std::min(height, y + h);
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) {
                blend_pixel(px, py, c);
            }
        }
    }

    void draw_rect_outline(int x, int y, int w, int h, Color c) {
        for (int px = x; px < x + w; ++px) {
            blend_pixel(px, y, c);
            blend_pixel(px, y + h - 1, c);
        }
        for (int py = y; py < y + h; ++py) {
            blend_pixel(x, py, c);
            blend_pixel(x + w - 1, py, c);
        }
    }

    void draw_line(int x0, int y0, int x1, int y1, Color c) {
        int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true) {
            blend_pixel(x0, y0, c);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
};

enum class RenderMode {
    Auto,
    Kitty,
    AnsiHalf,
    AnsiQuad
};

inline const char* render_mode_name(RenderMode m) {
    switch (m) {
        case RenderMode::Auto: return "AUTO";
        case RenderMode::Kitty: return "KITTY";
        case RenderMode::AnsiHalf: return "ANSI-HALF";
        case RenderMode::AnsiQuad: return "ANSI-QUAD";
    }
    return "UNKNOWN";
}

enum class GameScreen {
    Title,
    Playing,
    Paused,
    Intermission,
    Dead,
    Victory
};

enum class WeaponType : int {
    Chainsaw = 0,
    Pistol = 1,
    Shotgun = 2,
    Plasma = 3,
    Count = 4
};

struct InputState {
    // Continuous states
    bool forward = false;
    bool backward = false;
    bool strafe_left = false;
    bool strafe_right = false;
    bool turn_left = false;
    bool turn_right = false;
    bool fire = false;
    bool sprint = false;

    // One-shot triggers (cleared each frame)
    bool use_pressed = false;
    bool fire_pressed = false;
    bool map_toggle = false;
    bool renderer_cycle = false;
    bool pause_toggle = false;
    bool confirm = false;
    bool quit = false;
    int weapon_select = -1; // 0..3 or -1
    bool weapon_prev = false;
    bool weapon_next = false;
    float mouse_turn = 0.0f;

    void clear_triggers() {
        use_pressed = false;
        fire_pressed = false;
        map_toggle = false;
        renderer_cycle = false;
        pause_toggle = false;
        confirm = false;
        quit = false;
        weapon_select = -1;
        weapon_prev = false;
        weapon_next = false;
        mouse_turn = 0.0f;
    }
};

} // namespace doom
