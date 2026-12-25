#pragma once

#include "types.hpp"
#include <array>
#include <vector>

namespace doom {

constexpr int kTexSize = 64;

enum TexId : int {
    TEX_TECH_WALL = 0,
    TEX_BRICK_WALL,
    TEX_COMP_WALL,
    TEX_MARBLE_WALL,
    TEX_DOOR,
    TEX_DOOR_BLUE,
    TEX_DOOR_RED,
    TEX_DOOR_YELLOW,
    TEX_EXIT,
    TEX_FLOOR_TECH,
    TEX_FLOOR_NUKAGE,
    TEX_FLOOR_HELL,
    TEX_CEIL_TECH,
    TEX_COUNT
};

struct Texture {
    int width = 0;
    int height = 0;
    std::vector<Color> pixels;

    void create(int w, int h, Color fill = Color::rgba(0, 0, 0, 0)) {
        width = w;
        height = h;
        pixels.assign(static_cast<size_t>(w) * static_cast<size_t>(h), fill);
    }

    inline Color sample(int x, int y) const {
        if (width <= 0 || height <= 0) return {0, 0, 0, 255};
        int wx = ((x % width) + width) % width;
        int wy = ((y % height) + height) % height;
        return pixels[static_cast<size_t>(wy) * static_cast<size_t>(width) + static_cast<size_t>(wx)];
    }

    inline void set(int x, int y, Color c) {
        if (x < 0 || x >= width || y < 0 || y >= height) return;
        pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)] = c;
    }

    void fill_rect(int x, int y, int w, int h, Color c);
    void fill_circle(int cx, int cy, int r, Color c);
    void fill_ellipse(int cx, int cy, int rx, int ry, Color c);
};

enum SpriteId : int {
    SPR_ZOMBIE_WALK0 = 0,
    SPR_ZOMBIE_WALK1,
    SPR_ZOMBIE_ATTACK,
    SPR_ZOMBIE_DEAD,

    SPR_IMP_WALK0,
    SPR_IMP_WALK1,
    SPR_IMP_ATTACK,
    SPR_IMP_DEAD,

    SPR_PINKY_WALK0,
    SPR_PINKY_WALK1,
    SPR_PINKY_ATTACK,
    SPR_PINKY_DEAD,

    SPR_CACO_WALK0,
    SPR_CACO_WALK1,
    SPR_CACO_ATTACK,
    SPR_CACO_DEAD,

    SPR_MEDKIT,
    SPR_STIMPACK,
    SPR_ARMOR,
    SPR_SHELLS,
    SPR_CELLS,
    SPR_KEY_BLUE,
    SPR_KEY_RED,
    SPR_KEY_YELLOW,
    SPR_BARREL,
    SPR_EXPLOSION0,
    SPR_EXPLOSION1,
    SPR_FIREBALL,
    SPR_CACOBALL,
    SPR_PLASMA_BOLT,
    SPR_LAMP,

    SPR_COUNT
};

enum FaceId : int {
    FACE_HEALTHY_CENTER = 0,
    FACE_HEALTHY_LEFT,
    FACE_HEALTHY_RIGHT,
    FACE_GRIN,
    FACE_HURT,
    FACE_BLOODY,
    FACE_DEAD,
    FACE_COUNT
};

struct AssetBank {
    std::array<Texture, TEX_COUNT> textures;
    Texture sky_tech;
    Texture sky_hell;
    std::array<Texture, SPR_COUNT> sprites;
    // Weapons: [weapon][frame] (0=idle, 1=fire, 2=recoil/alt)
    Texture weapons[static_cast<int>(WeaponType::Count)][3];
    std::array<Texture, FACE_COUNT> faces;

    void generate_all();
};

} // namespace doom
