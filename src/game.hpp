#pragma once

#include "maps.hpp"
#include "types.hpp"
#include <string>
#include <vector>

namespace doom {

struct Player {
    Vec2 pos{2.5f, 2.5f};
    float angle = 0.0f; // radians, 0 = +X, pi/2 = +Y
    int health = 100;
    int max_health = 100;
    int armor = 0;
    int max_armor = 100;

    int ammo_bullets = 80;
    int ammo_shells = 24;
    int ammo_cells = 60;

    bool has_blue_key = false;
    bool has_red_key = false;
    bool has_yellow_key = false;

    WeaponType weapon = WeaponType::Shotgun;
    float weapon_cooldown = 0.0f;
    float weapon_flash = 0.0f;
    float weapon_bob = 0.0f;
    float weapon_switch_offset = 0.0f;
    float move_speed_norm = 0.0f;

    float damage_flash = 0.0f;
    float pickup_flash = 0.0f;
    float hitmarker_timer = 0.0f;
    float killmarker_timer = 0.0f;
    float hazard_timer = 0.0f;
    float face_timer = 0.0f;
    int face_look = 0; // -1, 0, +1
    float grin_timer = 0.0f;

    int current_ammo() const {
        switch (weapon) {
            case WeaponType::Chainsaw: return -1; // infinite
            case WeaponType::Pistol: return ammo_bullets;
            case WeaponType::Shotgun: return ammo_shells;
            case WeaponType::Plasma: return ammo_cells;
            default: return 0;
        }
    }

    const char* weapon_name() const {
        switch (weapon) {
            case WeaponType::Chainsaw: return "CHAINSAW";
            case WeaponType::Pistol: return "PISTOL";
            case WeaponType::Shotgun: return "SHOTGUN";
            case WeaponType::Plasma: return "PLASMA";
            default: return "WEAPON";
        }
    }
};

struct GameState {
    GameScreen screen = GameScreen::Title;
    int level_index = 0;
    LevelData level;
    Player player;
    std::vector<Projectile> projectiles;

    bool show_automap = false;
    float world_time = 0.0f;
    float level_time = 0.0f;
    int kills = 0;
    int total_enemies = 0;
    int items_collected = 0;
    int total_items = 0;

    std::string hud_message;
    float hud_message_timer = 0.0f;

    // Performance / display status
    float fps = 60.0f;
    RenderMode render_mode = RenderMode::Kitty;
    bool kitty_keyboard_active = false;

    void start_new_game(int start_level = 0);
    void load_map(int idx, bool keep_inventory);
    void set_message(const std::string& msg, float duration = 2.6f);
    void update(const InputState& input, float dt);

    // Helper queries for renderer
    float get_light_at(int tx, int ty) const;
    FaceId get_marine_face() const;

private:
    void update_playing(const InputState& input, float dt);
    void move_player(Vec2 delta);
    bool can_stand_at(Vec2 p, float radius) const;
    void try_use();
    void try_fire();
    void fire_hitscan(float spread_rad, int damage, float max_range);
    void damage_enemy(Enemy& e, int dmg);
    void damage_player(int dmg);
    void explode_barrel(Barrel& b);
    void update_doors(float dt);
    void update_enemies(float dt);
    void update_projectiles(float dt);
    void update_pickups();
    void reveal_automap();
    bool has_line_of_sight(Vec2 a, Vec2 b) const;
    void alert_nearby_enemies(float radius);
};

} // namespace doom
