#pragma once

#include "textures.hpp"
#include "types.hpp"
#include <string>
#include <vector>

namespace doom {

enum class TileType : uint8_t {
    Empty = 0,
    WallTech,
    WallBrick,
    WallComp,
    WallMarble,
    SecretWall,
    Door,
    DoorBlue,
    DoorRed,
    DoorYellow,
    ExitWall
};

enum class FloorType : uint8_t {
    Tech = 0,
    Nukage,
    Hell
};

enum class EnemyKind : uint8_t {
    Zombieman = 0,
    Imp,
    Pinky,
    Cacodemon
};

enum class PickupKind : uint8_t {
    Medkit = 0,
    Stimpack,
    Armor,
    Shells,
    Cells,
    KeyBlue,
    KeyRed,
    KeyYellow
};

struct DoorState {
    int x = 0;
    int y = 0;
    float open_amount = 0.0f; // 0 = closed, 1 = fully open
    int dir = 0;              // +1 opening, -1 closing, 0 idle
    float stay_timer = 0.0f;
    bool is_secret = false;
    int required_key = 0;     // 0=none, 1=blue, 2=red, 3=yellow
};

struct Enemy {
    EnemyKind kind = EnemyKind::Zombieman;
    Vec2 pos;
    int hp = 30;
    int max_hp = 30;
    bool alive = true;
    bool alert = false;
    float anim_time = 0.0f;
    float attack_cooldown = 0.0f;
    float attack_flash = 0.0f;
    float hurt_timer = 0.0f;
    float hp_bar_timer = 0.0f;
    float radius = 0.32f;
};

struct Pickup {
    PickupKind kind = PickupKind::Medkit;
    Vec2 pos;
    bool collected = false;
};

struct Barrel {
    Vec2 pos;
    int hp = 20;
    bool alive = true;
    float explode_timer = 0.0f; // >0 while exploding animation plays
};

struct Decoration {
    SpriteId sprite = SPR_LAMP;
    Vec2 pos;
    bool emissive = true;
};

struct Projectile {
    Vec2 pos;
    Vec2 vel;
    SpriteId sprite = SPR_FIREBALL;
    int damage = 12;
    bool from_player = false;
    bool alive = true;
    float life = 4.0f;
};

struct LevelData {
    std::string code;     // e.g. "E1M1"
    std::string name;     // e.g. "PHOBOS HANGAR"
    bool hell_theme = false;
    int par_seconds = 60;
    int width = 0;
    int height = 0;
    std::vector<TileType> tiles;
    std::vector<FloorType> floors;
    std::vector<bool> outdoor;
    std::vector<bool> flicker;
    std::vector<bool> hazard;
    std::vector<bool> discovered; // for automap
    std::vector<DoorState> doors;

    Vec2 player_start{2.5f, 2.5f};
    float player_angle = 0.0f;

    std::vector<Enemy> enemies;
    std::vector<Pickup> pickups;
    std::vector<Barrel> barrels;
    std::vector<Decoration> decorations;

    inline bool in_bounds(int x, int y) const {
        return x >= 0 && x < width && y >= 0 && y < height;
    }

    inline TileType tile_at(int x, int y) const {
        if (!in_bounds(x, y)) return TileType::WallTech;
        return tiles[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
    }

    inline FloorType floor_at(int x, int y) const {
        if (!in_bounds(x, y)) return FloorType::Tech;
        return floors[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
    }

    inline bool is_outdoor(int x, int y) const {
        if (!in_bounds(x, y)) return false;
        return outdoor[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
    }

    inline bool is_flicker(int x, int y) const {
        if (!in_bounds(x, y)) return false;
        return flicker[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
    }

    inline bool is_hazard(int x, int y) const {
        if (!in_bounds(x, y)) return false;
        return hazard[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
    }

    DoorState* find_door(int x, int y) {
        for (auto& d : doors) {
            if (d.x == x && d.y == y) return &d;
        }
        return nullptr;
    }

    const DoorState* find_door(int x, int y) const {
        for (const auto& d : doors) {
            if (d.x == x && d.y == y) return &d;
        }
        return nullptr;
    }

    bool is_solid_for_movement(int x, int y) const;
    bool is_opaque_tile(int x, int y) const;
};

int get_level_count();
LevelData load_level(int index);

} // namespace doom
