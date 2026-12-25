#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace doom {

namespace {

inline float rand_float(float lo, float hi) {
    float t = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    return lo + t * (hi - lo);
}

} // namespace

void GameState::start_new_game(int start_level) {
    player = Player{};
    load_map(start_level, false);
    screen = GameScreen::Playing;
}

void GameState::load_map(int idx, bool keep_inventory) {
    level_index = idx;
    level = load_level(idx);
    projectiles.clear();

    if (!keep_inventory) {
        player = Player{};
    }
    player.pos = level.player_start;
    player.angle = level.player_angle;
    player.has_blue_key = false;
    player.has_red_key = false;
    player.has_yellow_key = false;
    player.damage_flash = 0.0f;
    player.pickup_flash = 0.0f;
    player.weapon_cooldown = 0.0f;
    player.weapon_flash = 0.0f;
    if (player.health < 50) player.health = 50;

    level_time = 0.0f;
    kills = 0;
    total_enemies = static_cast<int>(level.enemies.size());
    items_collected = 0;
    total_items = static_cast<int>(level.pickups.size());
    reveal_automap();
    set_message(level.code + ": " + level.name, 3.0f);
}

void GameState::set_message(const std::string& msg, float duration) {
    hud_message = msg;
    hud_message_timer = duration;
}

float GameState::get_light_at(int tx, int ty) const {
    float light = level.hell_theme ? 0.78f : 0.85f;
    if (level.is_outdoor(tx, ty)) {
        light = 1.0f;
    } else if (level.is_flicker(tx, ty)) {
        // Doom-style strobe/flicker
        float f = std::sin(world_time * 17.0f + tx * 3.1f) * std::cos(world_time * 9.3f + ty * 2.7f);
        light = (f > -0.15f) ? 0.96f : 0.36f;
    }
    // Muzzle flash dynamically lights nearby space
    if (player.weapon_flash > 0.0f) {
        float dx = (tx + 0.5f) - player.pos.x;
        float dy = (ty + 0.5f) - player.pos.y;
        float d2 = dx * dx + dy * dy;
        if (d2 < 28.0f) {
            light = std::min(1.35f, light + player.weapon_flash * 1.4f / (1.0f + d2 * 0.25f));
        }
    }
    return light;
}

FaceId GameState::get_marine_face() const {
    if (player.health <= 0) return FACE_DEAD;
    if (player.damage_flash > 0.12f) return FACE_HURT;
    if (player.grin_timer > 0.0f) return FACE_GRIN;
    if (player.health <= 35) return FACE_BLOODY;
    if (player.face_look < 0) return FACE_HEALTHY_LEFT;
    if (player.face_look > 0) return FACE_HEALTHY_RIGHT;
    return FACE_HEALTHY_CENTER;
}

void GameState::update(const InputState& input, float dt) {
    dt = std::clamp(dt, 0.001f, 0.08f);
    world_time += dt;

    if (hud_message_timer > 0.0f) {
        hud_message_timer = std::max(0.0f, hud_message_timer - dt);
        if (hud_message_timer == 0.0f) hud_message.clear();
    }

    if (screen == GameScreen::Title) {
        // Slowly rotate camera on title background
        player.angle += dt * 0.22f;
        if (input.confirm || input.fire_pressed) {
            start_new_game(level_index);
        }
        return;
    }

    if (screen == GameScreen::Paused) {
        if (input.pause_toggle || input.confirm) {
            screen = GameScreen::Playing;
        }
        return;
    }

    if (screen == GameScreen::Dead) {
        player.damage_flash = std::max(0.35f, player.damage_flash - dt * 0.5f);
        if (input.confirm || input.use_pressed) {
            load_map(level_index, false);
            screen = GameScreen::Playing;
        }
        return;
    }

    if (screen == GameScreen::Intermission) {
        if (input.confirm || input.fire_pressed || input.use_pressed) {
            if (level_index + 1 < get_level_count()) {
                load_map(level_index + 1, true);
                screen = GameScreen::Playing;
            } else {
                screen = GameScreen::Victory;
            }
        }
        return;
    }

    if (screen == GameScreen::Victory) {
        player.angle += dt * 0.25f;
        if (input.confirm) {
            start_new_game(0);
        }
        return;
    }

    if (input.pause_toggle) {
        screen = GameScreen::Paused;
        return;
    }

    update_playing(input, dt);
}

void GameState::update_playing(const InputState& input, float dt) {
    level_time += dt;

    if (input.map_toggle) {
        show_automap = !show_automap;
    }

    // Turning
    float turn_speed = input.sprint ? 3.1f : 2.5f;
    if (input.turn_left) player.angle -= turn_speed * dt;
    if (input.turn_right) player.angle += turn_speed * dt;
    player.angle += input.mouse_turn;
    while (player.angle < 0.0f) player.angle += kTwoPi;
    while (player.angle >= kTwoPi) player.angle -= kTwoPi;

    // Movement
    Vec2 fwd{std::cos(player.angle), std::sin(player.angle)};
    Vec2 right{-fwd.y, fwd.x};
    Vec2 wish{0.0f, 0.0f};
    if (input.forward) wish += fwd;
    if (input.backward) wish -= fwd;
    if (input.strafe_right) wish += right;
    if (input.strafe_left) wish -= right;

    float move_speed = input.sprint ? 5.6f : 3.9f;
    if (wish.len_sq() > 1e-4f) {
        wish = wish.normalized();
        move_player(wish * (move_speed * dt));
        player.move_speed_norm = std::min(1.0f, player.move_speed_norm + dt * 6.0f);
        player.weapon_bob += dt * (input.sprint ? 11.5f : 8.5f);
    } else {
        player.move_speed_norm = std::max(0.0f, player.move_speed_norm - dt * 8.0f);
    }

    // Weapon selection
    auto switch_weapon = [&](WeaponType wt) {
        if (wt != player.weapon) {
            player.weapon = wt;
            player.weapon_switch_offset = 1.0f;
            player.weapon_cooldown = 0.18f;
            set_message(std::string("EQUIPPED ") + player.weapon_name(), 1.5f);
        }
    };
    if (input.weapon_select >= 0 && input.weapon_select < static_cast<int>(WeaponType::Count)) {
        switch_weapon(static_cast<WeaponType>(input.weapon_select));
    } else if (input.weapon_next) {
        int next = (static_cast<int>(player.weapon) + 1) % static_cast<int>(WeaponType::Count);
        switch_weapon(static_cast<WeaponType>(next));
    } else if (input.weapon_prev) {
        int prev = (static_cast<int>(player.weapon) + static_cast<int>(WeaponType::Count) - 1) %
                   static_cast<int>(WeaponType::Count);
        switch_weapon(static_cast<WeaponType>(prev));
    }

    // Timers
    player.weapon_cooldown = std::max(0.0f, player.weapon_cooldown - dt);
    player.weapon_flash = std::max(0.0f, player.weapon_flash - dt);
    player.weapon_switch_offset = std::max(0.0f, player.weapon_switch_offset - dt * 5.5f);
    player.damage_flash = std::max(0.0f, player.damage_flash - dt * 1.8f);
    player.pickup_flash = std::max(0.0f, player.pickup_flash - dt * 2.4f);
    player.hitmarker_timer = std::max(0.0f, player.hitmarker_timer - dt);
    player.killmarker_timer = std::max(0.0f, player.killmarker_timer - dt);
    player.grin_timer = std::max(0.0f, player.grin_timer - dt);

    player.face_timer -= dt;
    if (player.face_timer <= 0.0f) {
        player.face_timer = rand_float(0.9f, 2.2f);
        player.face_look = (std::rand() % 3) - 1;
    }

    // Use doors / switches
    if (input.use_pressed) {
        try_use();
    }

    // Fire weapon
    if ((input.fire || input.fire_pressed) && player.weapon_cooldown <= 0.0f) {
        try_fire();
    }

    // Hazard floor (Nukage / Hell lava)
    int ptx = static_cast<int>(player.pos.x);
    int pty = static_cast<int>(player.pos.y);
    if (level.is_hazard(ptx, pty)) {
        player.hazard_timer += dt;
        if (player.hazard_timer >= 0.85f) {
            player.hazard_timer = 0.0f;
            damage_player(5);
            set_message(level.hell_theme ? "BURNING LAVA!" : "TOXIC NUKAGE!", 1.2f);
        }
    } else {
        player.hazard_timer = 0.0f;
    }

    update_doors(dt);
    update_pickups();
    update_projectiles(dt);
    update_enemies(dt);

    // Update barrel explosions
    for (auto& b : level.barrels) {
        if (!b.alive && b.explode_timer > 0.0f) {
            b.explode_timer = std::max(0.0f, b.explode_timer - dt);
        }
    }

    reveal_automap();
}

bool GameState::can_stand_at(Vec2 p, float radius) const {
    const float offs[4][2] = {{-radius, -radius}, {radius, -radius}, {-radius, radius}, {radius, radius}};
    for (auto& o : offs) {
        int tx = static_cast<int>(std::floor(p.x + o[0]));
        int ty = static_cast<int>(std::floor(p.y + o[1]));
        if (level.is_solid_for_movement(tx, ty)) return false;
    }
    for (const auto& b : level.barrels) {
        if (!b.alive) continue;
        if ((b.pos - p).len_sq() < (radius + 0.25f) * (radius + 0.25f)) return false;
    }
    return true;
}

void GameState::move_player(Vec2 delta) {
    constexpr float r = 0.24f;
    // Auto-open unlocked non-secret doors when walking right up to them
    Vec2 probe = player.pos + delta.normalized() * 0.55f;
    if (DoorState* d = level.find_door(static_cast<int>(std::floor(probe.x)),
                                       static_cast<int>(std::floor(probe.y)))) {
        if (!d->is_secret && d->required_key == 0 && d->open_amount < 0.9f) {
            d->dir = 1;
            d->stay_timer = 4.2f;
        }
    }
    Vec2 try_x{player.pos.x + delta.x, player.pos.y};
    if (can_stand_at(try_x, r)) player.pos.x = try_x.x;
    Vec2 try_y{player.pos.x, player.pos.y + delta.y};
    if (can_stand_at(try_y, r)) player.pos.y = try_y.y;
}

void GameState::try_use() {
    Vec2 fwd{std::cos(player.angle), std::sin(player.angle)};
    for (float dist = 0.5f; dist <= 1.35f; dist += 0.25f) {
        Vec2 probe = player.pos + fwd * dist;
        int tx = static_cast<int>(std::floor(probe.x));
        int ty = static_cast<int>(std::floor(probe.y));
        TileType tt = level.tile_at(tx, ty);

        if (tt == TileType::ExitWall) {
            screen = GameScreen::Intermission;
            set_message("LEVEL COMPLETE!", 3.0f);
            return;
        }

        if (DoorState* d = level.find_door(tx, ty)) {
            if (d->required_key == 1 && !player.has_blue_key) {
                set_message("NEED BLUE KEYCARD!", 2.2f);
                return;
            }
            if (d->required_key == 2 && !player.has_red_key) {
                set_message("NEED RED KEYCARD!", 2.2f);
                return;
            }
            if (d->required_key == 3 && !player.has_yellow_key) {
                set_message("NEED YELLOW KEYCARD!", 2.2f);
                return;
            }
            if (d->is_secret && d->open_amount < 0.1f) {
                set_message("SECRET AREA FOUND!", 2.6f);
            } else if (d->required_key != 0 && d->open_amount < 0.1f) {
                set_message("DOOR UNLOCKED!", 1.8f);
            }
            d->dir = 1;
            d->stay_timer = d->is_secret ? 9999.0f : 4.2f;
            return;
        }
    }
}

void GameState::try_fire() {
    switch (player.weapon) {
        case WeaponType::Chainsaw: {
            player.weapon_cooldown = 0.11f;
            player.weapon_flash = 0.08f;
            fire_hitscan(0.08f, 16, 1.65f);
            alert_nearby_enemies(4.5f);
            break;
        }
        case WeaponType::Pistol: {
            if (player.ammo_bullets <= 0) {
                set_message("OUT OF BULLETS! SWITCH TO CHAINSAW [1]", 1.6f);
                player.weapon_cooldown = 0.25f;
                return;
            }
            --player.ammo_bullets;
            player.weapon_cooldown = 0.26f;
            player.weapon_flash = 0.11f;
            fire_hitscan(0.025f, 15, 22.0f);
            alert_nearby_enemies(11.0f);
            break;
        }
        case WeaponType::Shotgun: {
            if (player.ammo_shells <= 0) {
                set_message("OUT OF SHELLS!", 1.5f);
                player.weapon_cooldown = 0.25f;
                return;
            }
            --player.ammo_shells;
            player.weapon_cooldown = 0.68f;
            player.weapon_flash = 0.16f;
            for (int p = 0; p < 7; ++p) {
                fire_hitscan(0.095f, 10, 18.0f);
            }
            alert_nearby_enemies(15.0f);
            break;
        }
        case WeaponType::Plasma: {
            if (player.ammo_cells <= 0) {
                set_message("OUT OF CELLS!", 1.5f);
                player.weapon_cooldown = 0.25f;
                return;
            }
            --player.ammo_cells;
            player.weapon_cooldown = 0.12f;
            player.weapon_flash = 0.10f;
            Vec2 dir{std::cos(player.angle), std::sin(player.angle)};
            Projectile proj;
            proj.pos = player.pos + dir * 0.35f;
            proj.vel = dir * 13.5f;
            proj.sprite = SPR_PLASMA_BOLT;
            proj.damage = 24;
            proj.from_player = true;
            proj.life = 3.0f;
            projectiles.push_back(proj);
            alert_nearby_enemies(12.0f);
            break;
        }
        default:
            break;
    }
}

void GameState::fire_hitscan(float spread_rad, int damage, float max_range) {
    float a = player.angle + rand_float(-spread_rad, spread_rad);
    Vec2 dir{std::cos(a), std::sin(a)};

    // Step along ray to find wall distance
    float wall_dist = max_range;
    for (float t = 0.15f; t < max_range; t += 0.08f) {
        Vec2 pt = player.pos + dir * t;
        int tx = static_cast<int>(std::floor(pt.x));
        int ty = static_cast<int>(std::floor(pt.y));
        if (level.is_opaque_tile(tx, ty)) {
            wall_dist = t;
            break;
        }
    }

    // Find closest enemy or barrel intersected before wall_dist
    float best_t = wall_dist;
    Enemy* hit_enemy = nullptr;
    Barrel* hit_barrel = nullptr;

    for (auto& e : level.enemies) {
        if (!e.alive) continue;
        Vec2 rel = e.pos - player.pos;
        float proj = rel.dot(dir);
        if (proj < 0.1f || proj >= best_t) continue;
        Vec2 closest = player.pos + dir * proj;
        float perp2 = (e.pos - closest).len_sq();
        float hr = e.radius + 0.12f;
        if (perp2 <= hr * hr) {
            best_t = proj;
            hit_enemy = &e;
            hit_barrel = nullptr;
        }
    }

    for (auto& b : level.barrels) {
        if (!b.alive) continue;
        Vec2 rel = b.pos - player.pos;
        float proj = rel.dot(dir);
        if (proj < 0.1f || proj >= best_t) continue;
        Vec2 closest = player.pos + dir * proj;
        float perp2 = (b.pos - closest).len_sq();
        if (perp2 <= 0.34f * 0.34f) {
            best_t = proj;
            hit_barrel = &b;
            hit_enemy = nullptr;
        }
    }

    if (hit_enemy) {
        damage_enemy(*hit_enemy, damage);
    } else if (hit_barrel) {
        player.hitmarker_timer = 0.15f;
        hit_barrel->hp -= damage;
        if (hit_barrel->hp <= 0) {
            explode_barrel(*hit_barrel);
        }
    }
}

void GameState::damage_enemy(Enemy& e, int dmg) {
    if (!e.alive) return;
    e.hp -= dmg;
    e.alert = true;
    e.hurt_timer = 0.16f;
    e.hp_bar_timer = 2.2f;
    player.hitmarker_timer = 0.16f;
    if (e.hp <= 0) {
        e.alive = false;
        e.hp = 0;
        ++kills;
        player.killmarker_timer = 0.28f;
        const char* ename = "ENEMY";
        switch (e.kind) {
            case EnemyKind::Zombieman:
                ename = "ZOMBIEMAN";
                player.ammo_bullets = std::min(200, player.ammo_bullets + 8);
                break;
            case EnemyKind::Imp:
                ename = "IMP";
                player.ammo_shells = std::min(100, player.ammo_shells + 2);
                break;
            case EnemyKind::Pinky:
                ename = "PINKY DEMON";
                break;
            case EnemyKind::Cacodemon:
                ename = "CACODEMON";
                player.ammo_cells = std::min(300, player.ammo_cells + 10);
                break;
        }
        set_message(std::string(ename) + " KILLED!", 1.4f);
    }
}

void GameState::explode_barrel(Barrel& b) {
    if (!b.alive) return;
    b.alive = false;
    b.explode_timer = 0.42f;
    set_message("BOOM!", 1.0f);

    const float splash_r = 2.75f;
    for (auto& e : level.enemies) {
        if (!e.alive) continue;
        float d = (e.pos - b.pos).len();
        if (d < splash_r) {
            int dmg = static_cast<int>(110.0f * (1.0f - d / splash_r));
            damage_enemy(e, std::max(15, dmg));
        }
    }
    float pd = (player.pos - b.pos).len();
    if (pd < splash_r) {
        int dmg = static_cast<int>(55.0f * (1.0f - pd / splash_r));
        damage_player(std::max(5, dmg));
    }
    // Chain reaction with nearby barrels
    for (auto& other : level.barrels) {
        if (!other.alive || &other == &b) continue;
        if ((other.pos - b.pos).len() < splash_r) {
            other.hp = 0;
            explode_barrel(other);
        }
    }
}

void GameState::damage_player(int dmg) {
    if (dmg <= 0 || screen != GameScreen::Playing) return;
    if (player.armor > 0) {
        int absorbed = std::min(player.armor, dmg / 2);
        player.armor -= absorbed;
        dmg -= absorbed;
    }
    player.health = std::max(0, player.health - dmg);
    player.damage_flash = std::min(1.0f, player.damage_flash + 0.55f);
    if (player.health <= 0) {
        screen = GameScreen::Dead;
        set_message("YOU DIED! PRESS ENTER TO RESTART", 10.0f);
    }
}

void GameState::update_doors(float dt) {
    for (auto& d : level.doors) {
        if (d.dir > 0) {
            d.open_amount += dt * 1.45f;
            if (d.open_amount >= 1.0f) {
                d.open_amount = 1.0f;
                d.dir = 0;
            }
        } else if (d.dir < 0) {
            // Don't crush player inside doorway
            float dx = std::abs(player.pos.x - (d.x + 0.5f));
            float dy = std::abs(player.pos.y - (d.y + 0.5f));
            if (dx < 0.72f && dy < 0.72f) {
                d.dir = 1;
                d.stay_timer = 2.5f;
                continue;
            }
            d.open_amount -= dt * 1.15f;
            if (d.open_amount <= 0.0f) {
                d.open_amount = 0.0f;
                d.dir = 0;
            }
        } else if (d.open_amount >= 0.99f && !d.is_secret) {
            d.stay_timer -= dt;
            if (d.stay_timer <= 0.0f) {
                d.dir = -1;
            }
        }
    }
}

bool GameState::has_line_of_sight(Vec2 a, Vec2 b) const {
    Vec2 diff = b - a;
    float dist = diff.len();
    if (dist < 0.1f) return true;
    Vec2 step = diff * (0.12f / dist);
    int steps = static_cast<int>(dist / 0.12f);
    Vec2 p = a;
    for (int i = 0; i < steps; ++i) {
        p += step;
        int tx = static_cast<int>(std::floor(p.x));
        int ty = static_cast<int>(std::floor(p.y));
        if (level.is_opaque_tile(tx, ty)) return false;
    }
    return true;
}

void GameState::alert_nearby_enemies(float radius) {
    float r2 = radius * radius;
    for (auto& e : level.enemies) {
        if (!e.alive || e.alert) continue;
        if ((e.pos - player.pos).len_sq() <= r2) {
            e.alert = true;
        }
    }
}

void GameState::update_enemies(float dt) {
    for (auto& e : level.enemies) {
        if (!e.alive) continue;
        e.anim_time += dt;
        e.hurt_timer = std::max(0.0f, e.hurt_timer - dt);
        e.hp_bar_timer = std::max(0.0f, e.hp_bar_timer - dt);
        e.attack_flash = std::max(0.0f, e.attack_flash - dt);
        e.attack_cooldown = std::max(0.0f, e.attack_cooldown - dt);

        Vec2 to_player = player.pos - e.pos;
        float dist = to_player.len();
        bool los = (dist < 16.0f) && has_line_of_sight(e.pos, player.pos);

        if (!e.alert) {
            if (los && dist < 11.5f) {
                e.alert = true;
                e.attack_cooldown = 0.65f;
            }
            continue;
        }

        // Movement speed & preferred engagement distance
        float speed = 1.6f;
        float min_dist = 2.4f;
        switch (e.kind) {
            case EnemyKind::Zombieman: speed = 1.45f; min_dist = 3.2f; break;
            case EnemyKind::Imp:       speed = 1.85f; min_dist = 2.8f; break;
            case EnemyKind::Pinky:     speed = 2.75f; min_dist = 0.85f; break;
            case EnemyKind::Cacodemon: speed = 1.95f; min_dist = 3.4f; break;
        }

        // Chase player (slow down slightly while hurt-stunned)
        if (e.hurt_timer <= 0.0f && (dist > min_dist || !los)) {
            Vec2 dir = to_player.normalized();
            Vec2 step = dir * (speed * dt);
            Vec2 try_x{e.pos.x + step.x, e.pos.y};
            Vec2 try_y{e.pos.x, e.pos.y + step.y};
            if (!level.is_solid_for_movement(static_cast<int>(std::floor(try_x.x + (step.x > 0 ? e.radius : -e.radius))),
                                             static_cast<int>(std::floor(try_x.y)))) {
                e.pos.x = try_x.x;
            }
            if (!level.is_solid_for_movement(static_cast<int>(std::floor(try_y.x)),
                                             static_cast<int>(std::floor(try_y.y + (step.y > 0 ? e.radius : -e.radius))))) {
                e.pos.y = try_y.y;
            }
        }

        // Soft enemy-to-enemy separation so they don't stack on one pixel
        for (const auto& other : level.enemies) {
            if (&other == &e || !other.alive) continue;
            Vec2 sep = e.pos - other.pos;
            float d2 = sep.len_sq();
            if (d2 > 1e-4f && d2 < 0.42f * 0.42f) {
                Vec2 push = sep.normalized() * (0.9f * dt);
                Vec2 np = e.pos + push;
                if (!level.is_solid_for_movement(static_cast<int>(np.x), static_cast<int>(np.y))) {
                    e.pos = np;
                }
            }
        }

        // Attack logic
        if (los && e.attack_cooldown <= 0.0f && e.hurt_timer <= 0.0f) {
            if (e.kind == EnemyKind::Pinky) {
                if (dist < 1.25f) {
                    e.attack_flash = 0.25f;
                    e.attack_cooldown = 0.85f;
                    damage_player(14);
                }
            } else if (e.kind == EnemyKind::Zombieman) {
                if (dist < 11.5f) {
                    e.attack_flash = 0.22f;
                    e.attack_cooldown = rand_float(1.1f, 1.7f);
                    // Hit probability decreases with distance
                    float hit_prob = std::clamp(0.75f - dist * 0.045f, 0.2f, 0.72f);
                    if (rand_float(0.0f, 1.0f) < hit_prob) {
                        damage_player(static_cast<int>(rand_float(6.0f, 12.0f)));
                    }
                }
            } else if (e.kind == EnemyKind::Imp) {
                if (dist < 1.2f) {
                    e.attack_flash = 0.24f;
                    e.attack_cooldown = 0.9f;
                    damage_player(12);
                } else if (dist < 13.0f) {
                    e.attack_flash = 0.28f;
                    e.attack_cooldown = rand_float(1.35f, 2.1f);
                    Projectile p;
                    Vec2 dir = to_player.normalized();
                    p.pos = e.pos + dir * 0.35f;
                    p.vel = dir * 6.4f;
                    p.sprite = SPR_FIREBALL;
                    p.damage = 14;
                    p.from_player = false;
                    projectiles.push_back(p);
                }
            } else if (e.kind == EnemyKind::Cacodemon) {
                if (dist < 15.0f) {
                    e.attack_flash = 0.30f;
                    e.attack_cooldown = rand_float(1.25f, 1.9f);
                    Projectile p;
                    Vec2 dir = to_player.normalized();
                    p.pos = e.pos + dir * 0.4f;
                    p.vel = dir * 7.8f;
                    p.sprite = SPR_CACOBALL;
                    p.damage = 18;
                    p.from_player = false;
                    projectiles.push_back(p);
                }
            }
        }
    }
}

void GameState::update_projectiles(float dt) {
    for (auto& p : projectiles) {
        if (!p.alive) continue;
        p.life -= dt;
        if (p.life <= 0.0f) {
            p.alive = false;
            continue;
        }
        p.pos += p.vel * dt;
        int tx = static_cast<int>(std::floor(p.pos.x));
        int ty = static_cast<int>(std::floor(p.pos.y));
        if (level.is_opaque_tile(tx, ty)) {
            p.alive = false;
            continue;
        }

        if (p.from_player) {
            for (auto& e : level.enemies) {
                if (!e.alive) continue;
                if ((e.pos - p.pos).len_sq() < (e.radius + 0.20f) * (e.radius + 0.20f)) {
                    damage_enemy(e, p.damage);
                    p.alive = false;
                    break;
                }
            }
            if (p.alive) {
                for (auto& b : level.barrels) {
                    if (!b.alive) continue;
                    if ((b.pos - p.pos).len_sq() < 0.36f * 0.36f) {
                        b.hp -= p.damage;
                        if (b.hp <= 0) explode_barrel(b);
                        p.alive = false;
                        break;
                    }
                }
            }
        } else {
            if ((player.pos - p.pos).len_sq() < 0.36f * 0.36f) {
                damage_player(p.damage);
                p.alive = false;
            }
        }
    }

    projectiles.erase(
        std::remove_if(projectiles.begin(), projectiles.end(),
                       [](const Projectile& p) { return !p.alive; }),
        projectiles.end());
}

void GameState::update_pickups() {
    for (auto& item : level.pickups) {
        if (item.collected) continue;
        if ((item.pos - player.pos).len_sq() > 0.58f * 0.58f) continue;

        bool take = false;
        switch (item.kind) {
            case PickupKind::Medkit:
                if (player.health < player.max_health) {
                    player.health = std::min(player.max_health, player.health + 25);
                    set_message("PICKED UP MEDKIT (+25 HP)", 1.8f);
                    take = true;
                }
                break;
            case PickupKind::Stimpack:
                if (player.health < player.max_health) {
                    player.health = std::min(player.max_health, player.health + 10);
                    set_message("PICKED UP STIMPACK (+10 HP)", 1.6f);
                    take = true;
                }
                break;
            case PickupKind::Armor:
                if (player.armor < player.max_armor) {
                    player.armor = std::min(player.max_armor, player.armor + 50);
                    set_message("PICKED UP SECURITY ARMOR (+50)", 1.8f);
                    take = true;
                }
                break;
            case PickupKind::Shells:
                player.ammo_shells = std::min(100, player.ammo_shells + 8);
                set_message("PICKED UP SHOTGUN SHELLS (+8)", 1.6f);
                take = true;
                break;
            case PickupKind::Cells:
                player.ammo_cells = std::min(300, player.ammo_cells + 25);
                set_message("PICKED UP ENERGY CELLS (+25)", 1.6f);
                take = true;
                break;
            case PickupKind::KeyBlue:
                player.has_blue_key = true;
                set_message("PICKED UP BLUE KEYCARD!", 2.5f);
                take = true;
                break;
            case PickupKind::KeyRed:
                player.has_red_key = true;
                set_message("PICKED UP RED KEYCARD!", 2.5f);
                take = true;
                break;
            case PickupKind::KeyYellow:
                player.has_yellow_key = true;
                set_message("PICKED UP YELLOW KEYCARD!", 2.5f);
                take = true;
                break;
        }
        if (take) {
            item.collected = true;
            ++items_collected;
            player.pickup_flash = 0.45f;
            player.grin_timer = 1.0f;
        }
    }
}

void GameState::reveal_automap() {
    int px = static_cast<int>(std::floor(player.pos.x));
    int py = static_cast<int>(std::floor(player.pos.y));
    for (int dy = -4; dy <= 4; ++dy) {
        for (int dx = -4; dx <= 4; ++dx) {
            int nx = px + dx;
            int ny = py + dy;
            if (level.in_bounds(nx, ny)) {
                level.discovered[static_cast<size_t>(ny) * level.width + nx] = true;
            }
        }
    }
}

} // namespace doom
