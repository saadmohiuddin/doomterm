#include "renderer3d.hpp"
#include "font.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace doom {

namespace {

constexpr float kTanHalfVFov = 0.44f;

inline float fog_factor(float dist, bool hell) {
    float max_d = hell ? 13.5f : 15.5f;
    float f = 1.0f - (dist / max_d);
    return std::clamp(f, 0.10f, 1.0f);
}

inline Color apply_lighting(Color c, float dist, float sector_light, bool hell) {
    float f = fog_factor(dist, hell) * sector_light;
    f = std::clamp(f, 0.06f, 1.35f);
    if (hell) {
        // Subtle warm crimson shadow tint in hell levels
        return {
            clamp_u8(static_cast<int>(c.r * f * 1.06f)),
            clamp_u8(static_cast<int>(c.g * f * 0.94f)),
            clamp_u8(static_cast<int>(c.b * f * 0.92f)),
            c.a
        };
    }
    return shade_color(c, f);
}

inline TexId wall_tex_for(TileType tt, bool hell) {
    switch (tt) {
        case TileType::WallTech:   return TEX_TECH_WALL;
        case TileType::WallBrick:  return TEX_BRICK_WALL;
        case TileType::WallComp:   return TEX_COMP_WALL;
        case TileType::WallMarble: return TEX_MARBLE_WALL;
        case TileType::SecretWall: return hell ? TEX_MARBLE_WALL : TEX_TECH_WALL;
        case TileType::Door:       return TEX_DOOR;
        case TileType::DoorBlue:   return TEX_DOOR_BLUE;
        case TileType::DoorRed:    return TEX_DOOR_RED;
        case TileType::DoorYellow: return TEX_DOOR_YELLOW;
        case TileType::ExitWall:   return TEX_EXIT;
        default:                   return TEX_TECH_WALL;
    }
}

inline bool is_door_tile(TileType tt) {
    return tt == TileType::Door || tt == TileType::DoorBlue ||
           tt == TileType::DoorRed || tt == TileType::DoorYellow ||
           tt == TileType::SecretWall;
}

struct RenderSprite {
    Vec2 pos;
    SpriteId sprite;
    float dist_sq = 0.0f;
    float scale = 1.0f;
    float v_shift = 0.0f; // positive pushes down toward floor
    bool emissive = false;
    bool hurt_flash = false;
    float hp_ratio = -1.0f; // >= 0 draws overhead HP bar
};

} // namespace

void Renderer3D::render(Framebuffer& fb, const GameState& game, const AssetBank& assets,
                        bool draw_pixel_hud) {
    if (fb.width <= 0 || fb.height <= 0) return;

    int hud_h = 0;
    if (draw_pixel_hud && fb.height >= 120) {
        hud_h = std::clamp(fb.height / 6, 30, 44);
    }
    int view_h = fb.height - hud_h;

    render_world(fb, view_h, game, assets);

    // Weapon & crosshair only during active gameplay (or dead/paused behind overlay)
    if (game.screen == GameScreen::Playing || game.screen == GameScreen::Paused ||
        game.screen == GameScreen::Dead) {
        render_weapon(fb, view_h, game, assets);
    }

    // Damage & pickup screen flashes
    if (game.player.damage_flash > 0.01f) {
        uint8_t a = clamp_u8(static_cast<int>(game.player.damage_flash * 140.0f));
        fb.fill_rect(0, 0, fb.width, view_h, Color::rgba(210, 12, 12, a));
    }
    if (game.player.pickup_flash > 0.01f) {
        uint8_t a = clamp_u8(static_cast<int>(game.player.pickup_flash * 85.0f));
        fb.fill_rect(0, 0, fb.width, view_h, Color::rgba(245, 225, 90, a));
    }

    // Crosshair + Hit/Kill Marker
    if (game.screen == GameScreen::Playing && !game.show_automap) {
        int cx = fb.width / 2;
        int cy = view_h / 2;
        Color cc = (game.player.weapon_flash > 0.0f) ? Color::rgb(255, 220, 80)
                                                     : Color::rgba(235, 245, 235, 200);
        int arm = std::max(2, view_h / 55);
        fb.draw_line(cx - arm - 1, cy, cx - 2, cy, cc);
        fb.draw_line(cx + 2, cy, cx + arm + 1, cy, cc);
        fb.draw_line(cx, cy - arm - 1, cx, cy - 2, cc);
        fb.draw_line(cx, cy + 2, cx, cy + arm + 1, cc);

        if (game.player.hitmarker_timer > 0.0f || game.player.killmarker_timer > 0.0f) {
            Color hc = (game.player.killmarker_timer > 0.0f)
                ? Color::rgb(255, 48, 42)
                : Color::rgb(255, 238, 110);
            int d0 = std::max(2, arm / 2 + 1);
            int d1 = d0 + std::max(2, arm);
            fb.draw_line(cx - d1, cy - d1, cx - d0, cy - d0, hc);
            fb.draw_line(cx + d0, cy - d0, cx + d1, cy - d1, hc);
            fb.draw_line(cx - d1, cy + d1, cx - d0, cy + d0, hc);
            fb.draw_line(cx + d0, cy + d0, cx + d1, cy + d1, hc);
        }
    }

    // Automap overlay
    if (game.show_automap && game.screen == GameScreen::Playing) {
        render_automap(fb, view_h, game);
    }

    if (draw_pixel_hud) {
        if (hud_h > 0) {
            render_pixel_hud(fb, view_h, game, assets);
        }
        render_pixel_overlays(fb, view_h, game);
    }
}

void Renderer3D::render_world(Framebuffer& fb, int view_h, const GameState& game,
                              const AssetBank& assets) {
    const int w = fb.width;
    const int half_h = view_h / 2;
    const float aspect = static_cast<float>(w) / static_cast<float>(std::max(1, view_h));
    const float plane_len = kTanHalfVFov * aspect;

    Vec2 dir{std::cos(game.player.angle), std::sin(game.player.angle)};
    Vec2 plane{-dir.y * plane_len, dir.x * plane_len};

    const Texture& sky_tex = game.level.hell_theme ? assets.sky_hell : assets.sky_tech;
    const Texture& floor_tech = assets.textures[TEX_FLOOR_TECH];
    const Texture& floor_nuk = assets.textures[TEX_FLOOR_NUKAGE];
    const Texture& floor_hell = assets.textures[TEX_FLOOR_HELL];
    const Texture& ceil_tech = assets.textures[TEX_CEIL_TECH];

    // 1. Floor & Ceiling + Outdoor Skybox casting
    float ray_dir_x0 = dir.x - plane.x;
    float ray_dir_y0 = dir.y - plane.y;
    float ray_dir_x1 = dir.x + plane.x;
    float ray_dir_y1 = dir.y + plane.y;
    float pos_z = static_cast<float>(view_h) / (2.0f * kTanHalfVFov) * 0.5f;
    float nukage_scroll = game.world_time * 10.0f;

    for (int y = 0; y < view_h; ++y) {
        bool is_floor = (y >= half_h);
        int p = is_floor ? (y - half_h) : (half_h - y);
        if (p == 0) p = 1;

        float row_dist = pos_z / static_cast<float>(p);
        float step_x = row_dist * (ray_dir_x1 - ray_dir_x0) / static_cast<float>(w);
        float step_y = row_dist * (ray_dir_y1 - ray_dir_y0) / static_cast<float>(w);
        float wx = game.player.pos.x + row_dist * ray_dir_x0;
        float wy = game.player.pos.y + row_dist * ray_dir_y0;

        int sky_y = std::clamp((y * sky_tex.height) / std::max(1, half_h), 0, sky_tex.height - 1);
        float base_angle = game.player.angle;

        for (int x = 0; x < w; ++x) {
            int cx = static_cast<int>(std::floor(wx));
            int cy = static_cast<int>(std::floor(wy));

            if (!is_floor && game.level.is_outdoor(cx, cy)) {
                float cam_x = 2.0f * static_cast<float>(x) / static_cast<float>(w) - 1.0f;
                float ray_ang = base_angle + std::atan(cam_x * plane_len);
                float u = ray_ang / kTwoPi;
                u = u - std::floor(u);
                int sx = static_cast<int>(u * static_cast<float>(sky_tex.width));
                fb.set_pixel(x, y, sky_tex.sample(sx, sky_y));
            } else {
                float fx = wx - std::floor(wx);
                float fy = wy - std::floor(wy);
                int tx = static_cast<int>(fx * kTexSize) & (kTexSize - 1);
                int ty = static_cast<int>(fy * kTexSize) & (kTexSize - 1);

                Color c;
                bool emissive_floor = false;
                if (is_floor) {
                    FloorType ft = game.level.floor_at(cx, cy);
                    if (ft == FloorType::Nukage) {
                        c = floor_nuk.sample(tx + static_cast<int>(nukage_scroll), ty);
                        emissive_floor = true;
                    } else if (ft == FloorType::Hell) {
                        c = floor_hell.sample(tx, ty + static_cast<int>(nukage_scroll * 0.5f));
                        emissive_floor = true;
                    } else {
                        c = floor_tech.sample(tx, ty);
                    }
                } else {
                    c = ceil_tech.sample(tx, ty);
                }

                float light = emissive_floor ? 1.08f : game.get_light_at(cx, cy);
                fb.set_pixel(x, y, apply_lighting(c, row_dist, light, game.level.hell_theme));
            }

            wx += step_x;
            wy += step_y;
        }
    }

    // 2. Vertical Wall & Recessed Door Raycasting (DDA)
    zbuffer_.assign(static_cast<size_t>(w), 1e9f);

    for (int x = 0; x < w; ++x) {
        float cam_x = 2.0f * static_cast<float>(x) / static_cast<float>(w) - 1.0f;
        float rdx = dir.x + plane.x * cam_x;
        float rdy = dir.y + plane.y * cam_x;

        int map_x = static_cast<int>(std::floor(game.player.pos.x));
        int map_y = static_cast<int>(std::floor(game.player.pos.y));

        float delta_x = (std::abs(rdx) < 1e-6f) ? 1e30f : std::abs(1.0f / rdx);
        float delta_y = (std::abs(rdy) < 1e-6f) ? 1e30f : std::abs(1.0f / rdy);

        int step_x = 0, step_y = 0;
        float side_x = 0.0f, side_y = 0.0f;
        if (rdx < 0.0f) {
            step_x = -1;
            side_x = (game.player.pos.x - map_x) * delta_x;
        } else {
            step_x = 1;
            side_x = (map_x + 1.0f - game.player.pos.x) * delta_x;
        }
        if (rdy < 0.0f) {
            step_y = -1;
            side_y = (game.player.pos.y - map_y) * delta_y;
        } else {
            step_y = 1;
            side_y = (map_y + 1.0f - game.player.pos.y) * delta_y;
        }

        bool hit = false;
        int side = 0;
        float perp_dist = 100.0f;
        float wall_u = 0.0f;
        TileType hit_tile = TileType::WallTech;
        int light_x = map_x, light_y = map_y;

        for (int iter = 0; iter < 64 && !hit; ++iter) {
            int prev_x = map_x, prev_y = map_y;
            if (side_x < side_y) {
                side_x += delta_x;
                map_x += step_x;
                side = 0;
            } else {
                side_y += delta_y;
                map_y += step_y;
                side = 1;
            }

            if (!game.level.in_bounds(map_x, map_y)) {
                hit = true;
                hit_tile = TileType::WallTech;
                perp_dist = (side == 0) ? (side_x - delta_x) : (side_y - delta_y);
                light_x = prev_x;
                light_y = prev_y;
                break;
            }

            TileType tt = game.level.tile_at(map_x, map_y);
            if (tt == TileType::Empty) continue;

            if (is_door_tile(tt)) {
                const DoorState* ds = game.level.find_door(map_x, map_y);
                float open_amt = ds ? ds->open_amount : 0.0f;
                if (tt == TileType::SecretWall && open_amt < 0.01f) {
                    // Looks like a solid wall flush with grid
                    hit = true;
                    hit_tile = tt;
                    perp_dist = (side == 0) ? (side_x - delta_x) : (side_y - delta_y);
                    float hx = game.player.pos.x + perp_dist * rdx;
                    float hy = game.player.pos.y + perp_dist * rdy;
                    wall_u = (side == 0) ? (hy - std::floor(hy)) : (hx - std::floor(hx));
                    light_x = prev_x;
                    light_y = prev_y;
                    break;
                }
                // Recessed mid-tile sliding door
                float mid_dist = (side == 0)
                    ? ((map_x + 0.5f - game.player.pos.x) / (std::abs(rdx) < 1e-6f ? 1e-6f : rdx))
                    : ((map_y + 0.5f - game.player.pos.y) / (std::abs(rdy) < 1e-6f ? 1e-6f : rdy));
                if (mid_dist > 0.02f) {
                    float hx = game.player.pos.x + mid_dist * rdx;
                    float hy = game.player.pos.y + mid_dist * rdy;
                    int hx_i = static_cast<int>(std::floor(hx));
                    int hy_i = static_cast<int>(std::floor(hy));
                    if (hx_i == map_x && hy_i == map_y) {
                        float u = (side == 0) ? (hy - std::floor(hy)) : (hx - std::floor(hx));
                        if (u >= open_amt) {
                            hit = true;
                            hit_tile = tt;
                            perp_dist = mid_dist;
                            wall_u = u - open_amt;
                            light_x = prev_x;
                            light_y = prev_y;
                            break;
                        }
                    }
                }
                continue;
            }

            // Solid wall
            hit = true;
            hit_tile = tt;
            perp_dist = (side == 0) ? (side_x - delta_x) : (side_y - delta_y);
            float hx = game.player.pos.x + perp_dist * rdx;
            float hy = game.player.pos.y + perp_dist * rdy;
            wall_u = (side == 0) ? (hy - std::floor(hy)) : (hx - std::floor(hx));
            light_x = prev_x;
            light_y = prev_y;
        }

        if (!hit) continue;
        if (perp_dist < 0.05f) perp_dist = 0.05f;
        zbuffer_[static_cast<size_t>(x)] = perp_dist;

        int line_h = static_cast<int>(static_cast<float>(view_h) / (2.0f * kTanHalfVFov * perp_dist));
        int draw_start = std::max(0, half_h - line_h / 2);
        int draw_end = std::min(view_h - 1, half_h + line_h / 2);

        const Texture& tex = assets.textures[wall_tex_for(hit_tile, game.level.hell_theme)];
        int tex_x = std::clamp(static_cast<int>(wall_u * kTexSize), 0, kTexSize - 1);
        if ((side == 0 && rdx > 0.0f) || (side == 1 && rdy < 0.0f)) {
            tex_x = kTexSize - 1 - tex_x;
        }

        float step = static_cast<float>(kTexSize) / static_cast<float>(std::max(1, line_h));
        float tex_pos = (draw_start - half_h + line_h * 0.5f) * step;

        float side_shade = (side == 1) ? 0.78f : 1.0f;
        float sec_light = game.get_light_at(light_x, light_y) * side_shade;
        if (hit_tile == TileType::ExitWall || hit_tile == TileType::WallComp) {
            sec_light = std::max(sec_light, 0.85f);
        }

        for (int y = draw_start; y <= draw_end; ++y) {
            int tex_y = static_cast<int>(tex_pos) & (kTexSize - 1);
            tex_pos += step;
            Color c = tex.sample(tex_x, tex_y);
            fb.set_pixel(x, y, apply_lighting(c, perp_dist, sec_light, game.level.hell_theme));
        }
    }

    // 3. Z-Buffered Sprites
    render_sprites(fb, view_h, plane_len, game, assets);
}

void Renderer3D::render_sprites(Framebuffer& fb, int view_h, float plane_len,
                                const GameState& game, const AssetBank& assets) {
    std::vector<RenderSprite> list;
    list.reserve(64);

    auto push = [&](Vec2 pos, SpriteId sid, float scale, float v_shift,
                    bool emissive, bool hurt, float hp_ratio = -1.0f) {
        float d2 = (pos - game.player.pos).len_sq();
        list.push_back({pos, sid, d2, scale, v_shift, emissive, hurt, hp_ratio});
    };

    // Enemies
    for (const auto& e : game.level.enemies) {
        SpriteId base = SPR_ZOMBIE_WALK0;
        float scale = 0.92f;
        float v_shift = 0.06f;
        switch (e.kind) {
            case EnemyKind::Zombieman: base = SPR_ZOMBIE_WALK0; scale = 0.90f; break;
            case EnemyKind::Imp:       base = SPR_IMP_WALK0; scale = 0.95f; break;
            case EnemyKind::Pinky:     base = SPR_PINKY_WALK0; scale = 0.92f; break;
            case EnemyKind::Cacodemon: base = SPR_CACO_WALK0; scale = 0.96f; v_shift = -0.10f; break;
        }
        int frame = 0;
        float hp_ratio = -1.0f;
        if (!e.alive) {
            frame = 3;
            v_shift = 0.14f;
        } else {
            if (e.hp_bar_timer > 0.0f || (e.hp < e.max_hp)) {
                hp_ratio = static_cast<float>(e.hp) / static_cast<float>(std::max(1, e.max_hp));
            }
            if (e.attack_flash > 0.0f) {
                frame = 2;
            } else if (e.alert) {
                frame = (static_cast<int>(e.anim_time * 5.0f) % 2);
            }
        }
        push(e.pos, static_cast<SpriteId>(base + frame), scale, v_shift, false,
             e.hurt_timer > 0.0f, hp_ratio);
    }

    // Pickups
    for (const auto& p : game.level.pickups) {
        if (p.collected) continue;
        SpriteId sid = SPR_MEDKIT;
        bool emissive = false;
        switch (p.kind) {
            case PickupKind::Medkit:    sid = SPR_MEDKIT; break;
            case PickupKind::Stimpack:  sid = SPR_STIMPACK; break;
            case PickupKind::Armor:     sid = SPR_ARMOR; break;
            case PickupKind::Shells:    sid = SPR_SHELLS; break;
            case PickupKind::Cells:     sid = SPR_CELLS; emissive = true; break;
            case PickupKind::KeyBlue:   sid = SPR_KEY_BLUE; emissive = true; break;
            case PickupKind::KeyRed:    sid = SPR_KEY_RED; emissive = true; break;
            case PickupKind::KeyYellow: sid = SPR_KEY_YELLOW; emissive = true; break;
        }
        push(p.pos, sid, 0.72f, 0.16f, emissive, false);
    }

    // Barrels & explosions
    for (const auto& b : game.level.barrels) {
        if (b.alive) {
            push(b.pos, SPR_BARREL, 0.78f, 0.12f, false, false);
        } else if (b.explode_timer > 0.0f) {
            SpriteId sid = (b.explode_timer > 0.20f) ? SPR_EXPLOSION0 : SPR_EXPLOSION1;
            push(b.pos, sid, 1.15f, 0.0f, true, false);
        }
    }

    // Decorations
    for (const auto& dec : game.level.decorations) {
        push(dec.pos, dec.sprite, 0.90f, 0.05f, dec.emissive, false);
    }

    // Projectiles
    for (const auto& pr : game.projectiles) {
        if (!pr.alive) continue;
        push(pr.pos, pr.sprite, 0.45f, 0.0f, true, false);
    }

    // Sort far-to-near
    std::sort(list.begin(), list.end(),
              [](const RenderSprite& a, const RenderSprite& b) { return a.dist_sq > b.dist_sq; });

    Vec2 dir{std::cos(game.player.angle), std::sin(game.player.angle)};
    Vec2 plane{-dir.y * plane_len, dir.x * plane_len};
    float inv_det = 1.0f / (plane.x * dir.y - dir.x * plane.y);

    const int w = fb.width;
    const int half_h = view_h / 2;

    for (const auto& sp : list) {
        float sx = sp.pos.x - game.player.pos.x;
        float sy = sp.pos.y - game.player.pos.y;
        float tx = inv_det * (dir.y * sx - dir.x * sy);
        float tz = inv_det * (-plane.y * sx + plane.x * sy);
        if (tz <= 0.12f) continue;

        int screen_x = static_cast<int>((static_cast<float>(w) * 0.5f) * (1.0f + tx / tz));
        int base_h = static_cast<int>(static_cast<float>(view_h) / (2.0f * kTanHalfVFov * tz));
        int spr_h = std::max(1, static_cast<int>(base_h * sp.scale));
        int spr_w = spr_h; // square sprites
        int v_off = static_cast<int>(base_h * sp.v_shift);

        int y0 = std::max(0, half_h - spr_h / 2 + v_off);
        int y1 = std::min(view_h - 1, half_h + spr_h / 2 + v_off);
        int x0 = std::max(0, screen_x - spr_w / 2);
        int x1 = std::min(w - 1, screen_x + spr_w / 2);

        const Texture& tex = assets.sprites[sp.sprite];
        float light = sp.emissive ? 1.25f
                                  : game.get_light_at(static_cast<int>(sp.pos.x),
                                                      static_cast<int>(sp.pos.y));

        for (int x = x0; x <= x1; ++x) {
            if (tz >= zbuffer_[static_cast<size_t>(x)]) continue;
            int u = ((x - (screen_x - spr_w / 2)) * tex.width) / spr_w;
            if (u < 0 || u >= tex.width) continue;
            for (int y = y0; y <= y1; ++y) {
                int v = ((y - (half_h - spr_h / 2 + v_off)) * tex.height) / spr_h;
                if (v < 0 || v >= tex.height) continue;
                Color c = tex.sample(u, v);
                if (c.a < 128) continue;
                if (sp.hurt_flash) {
                    c = lerp_color(c, Color::rgb(255, 70, 50), 0.65f);
                } else if (!sp.emissive) {
                    c = apply_lighting(c, tz, light, game.level.hell_theme);
                }
                fb.set_pixel(x, y, c);
            }
        }

        // Overhead enemy HP bar when damaged
        if (sp.hp_ratio >= 0.0f && screen_x >= 0 && screen_x < w &&
            tz < zbuffer_[static_cast<size_t>(screen_x)]) {
            int bar_w = std::clamp(spr_w / 2, 10, 44);
            int bar_h = std::max(2, view_h / 75);
            int bx = screen_x - bar_w / 2;
            int by = std::max(2, y0 - bar_h - 3);
            fb.fill_rect(bx - 1, by - 1, bar_w + 2, bar_h + 2, Color::rgba(0, 0, 0, 210));
            int fill_w = static_cast<int>(bar_w * std::clamp(sp.hp_ratio, 0.0f, 1.0f));
            Color bar_c = (sp.hp_ratio > 0.5f) ? Color::rgb(235, 55, 42) : Color::rgb(255, 165, 35);
            if (fill_w > 0) fb.fill_rect(bx, by, fill_w, bar_h, bar_c);
        }
    }
}

void Renderer3D::render_weapon(Framebuffer& fb, int view_h, const GameState& game,
                               const AssetBank& assets) {
    int wi = static_cast<int>(game.player.weapon);
    int frame = 0;
    if (game.player.weapon == WeaponType::Chainsaw) {
        if (game.player.weapon_flash > 0.0f) frame = 1;
        else frame = (static_cast<int>(game.world_time * 12.0f) % 2) ? 2 : 0;
    } else if (game.player.weapon_flash > 0.0f) {
        frame = 1;
    } else if (game.player.weapon == WeaponType::Shotgun &&
               game.player.weapon_cooldown > 0.14f && game.player.weapon_cooldown < 0.48f) {
        frame = 2; // pump frame!
    } else if (game.player.weapon_cooldown > 0.08f) {
        frame = 2;
    }

    const Texture& wtex = assets.weapons[wi][frame];
    int dst_h = std::max(24, (view_h * 46) / 100);
    int dst_w = (dst_h * wtex.width) / wtex.height;

    float bob_x = std::cos(game.player.weapon_bob) * (dst_w * 0.055f) * game.player.move_speed_norm;
    float bob_y = std::abs(std::sin(game.player.weapon_bob)) * (dst_h * 0.065f) * game.player.move_speed_norm;
    float switch_y = game.player.weapon_switch_offset * static_cast<float>(dst_h);

    int ox = (fb.width - dst_w) / 2 + static_cast<int>(bob_x);
    int oy = view_h - dst_h + static_cast<int>(bob_y + switch_y) + 2;

    float sec_light = game.get_light_at(static_cast<int>(game.player.pos.x),
                                        static_cast<int>(game.player.pos.y));
    if (game.player.weapon_flash > 0.0f) sec_light = 1.25f;

    for (int py = 0; py < dst_h; ++py) {
        int dy = oy + py;
        if (dy < 0 || dy >= view_h) continue;
        int sy = (py * wtex.height) / dst_h;
        for (int px = 0; px < dst_w; ++px) {
            int dx = ox + px;
            if (dx < 0 || dx >= fb.width) continue;
            int sx = (px * wtex.width) / dst_w;
            Color c = wtex.sample(sx, sy);
            if (c.a < 128) continue;
            fb.set_pixel(dx, dy, shade_color(c, std::clamp(sec_light, 0.55f, 1.25f)));
        }
    }
}

void Renderer3D::render_automap(Framebuffer& fb, int view_h, const GameState& game) {
    fb.fill_rect(0, 0, fb.width, view_h, Color::rgba(8, 12, 16, 215));
    int cell = std::max(2, std::min((fb.width - 16) / std::max(1, game.level.width),
                                    (view_h - 20) / std::max(1, game.level.height)));
    int ox = (fb.width - game.level.width * cell) / 2;
    int oy = (view_h - game.level.height * cell) / 2;

    for (int y = 0; y < game.level.height; ++y) {
        for (int x = 0; x < game.level.width; ++x) {
            size_t idx = static_cast<size_t>(y) * game.level.width + x;
            if (!game.level.discovered[idx]) continue;
            TileType tt = game.level.tiles[idx];
            Color c = Color::rgb(26, 30, 36);
            if (tt == TileType::Empty) {
                if (game.level.is_hazard(x, y)) c = Color::rgb(42, 115, 42);
                else if (game.level.is_outdoor(x, y)) c = Color::rgb(52, 34, 34);
                else c = Color::rgb(30, 34, 42);
            } else if (tt == TileType::Door) c = Color::rgb(210, 210, 120);
            else if (tt == TileType::DoorBlue) c = Color::rgb(55, 145, 255);
            else if (tt == TileType::DoorRed) c = Color::rgb(245, 50, 50);
            else if (tt == TileType::DoorYellow) c = Color::rgb(250, 215, 40);
            else if (tt == TileType::ExitWall) c = Color::rgb(255, 110, 30);
            else if (tt == TileType::SecretWall) {
                const DoorState* ds = game.level.find_door(x, y);
                c = (ds && ds->open_amount > 0.1f) ? Color::rgb(175, 95, 240)
                                                   : Color::rgb(120, 128, 136);
            } else {
                c = Color::rgb(120, 128, 136);
            }
            fb.fill_rect(ox + x * cell, oy + y * cell, cell, cell, c);
        }
    }

    // Living enemies on discovered tiles
    for (const auto& e : game.level.enemies) {
        if (!e.alive) continue;
        int ex = static_cast<int>(e.pos.x);
        int ey = static_cast<int>(e.pos.y);
        if (!game.level.in_bounds(ex, ey) ||
            !game.level.discovered[static_cast<size_t>(ey) * game.level.width + ex]) continue;
        int px = ox + static_cast<int>(e.pos.x * cell);
        int py = oy + static_cast<int>(e.pos.y * cell);
        fb.fill_rect(px - 1, py - 1, 3, 3, Color::rgb(255, 65, 55));
    }

    // Player arrow
    int px = ox + static_cast<int>(game.player.pos.x * cell);
    int py = oy + static_cast<int>(game.player.pos.y * cell);
    int fx = px + static_cast<int>(std::cos(game.player.angle) * cell * 1.4f);
    int fy = py + static_cast<int>(std::sin(game.player.angle) * cell * 1.4f);
    fb.draw_line(px, py, fx, fy, Color::rgb(80, 255, 120));
    fb.fill_rect(px - 1, py - 1, 3, 3, Color::rgb(255, 255, 255));
}

void Renderer3D::render_pixel_hud(Framebuffer& fb, int view_h, const GameState& game,
                                  const AssetBank& assets) {
    int hud_h = fb.height - view_h;
    int y0 = view_h;

    // Classic Doom riveted steel status bar background
    fb.fill_rect(0, y0, fb.width, hud_h, Color::rgb(52, 54, 58));
    fb.fill_rect(0, y0, fb.width, 2, Color::rgb(112, 116, 124));
    fb.fill_rect(0, fb.height - 2, fb.width, 2, Color::rgb(26, 28, 30));

    // Top HUD message banner in 3D view
    if (!game.hud_message.empty()) {
        int mw = text_width_px(game.hud_message, 1) + 12;
        int mx = (fb.width - mw) / 2;
        fb.fill_rect(mx, 5, mw, 13, Color::rgba(14, 14, 18, 185));
        fb.draw_rect_outline(mx, 5, mw, 13, Color::rgb(190, 55, 40));
        draw_text_centered(fb, fb.width / 2, 8, game.hud_message, Color::rgb(255, 228, 120), 1);
    }

    // Small mode + FPS indicator in top-right
    char badge[48];
    std::snprintf(badge, sizeof(badge), "%s %dFPS",
                  render_mode_name(game.render_mode), static_cast<int>(game.fps + 0.5f));
    draw_text(fb, fb.width - text_width_px(badge, 1) - 5, 5, badge, Color::rgb(175, 185, 195), 1);

    // Status bar cells
    int col_w = fb.width / 6;
    auto draw_panel = [&](int idx, const std::string& label, const std::string& val, Color val_c) {
        int x = idx * col_w + 3;
        int pw = col_w - 6;
        fb.fill_rect(x, y0 + 4, pw, hud_h - 8, Color::rgb(32, 34, 38));
        fb.draw_rect_outline(x, y0 + 4, pw, hud_h - 8, Color::rgb(82, 86, 94));
        int val_scale = (hud_h >= 34 && pw >= 52) ? 2 : 1;
        draw_text_centered(fb, x + pw / 2, y0 + 7, val, val_c, val_scale);
        draw_text_centered(fb, x + pw / 2, y0 + hud_h - 11, label, Color::rgb(165, 168, 174), 1);
    };

    int ammo = game.player.current_ammo();
    std::string ammo_str = (ammo < 0) ? "INF" : std::to_string(ammo);
    draw_panel(0, "AMMO", ammo_str, Color::rgb(245, 200, 55));

    Color hp_c = (game.player.health > 50) ? Color::rgb(235, 55, 45)
                : (game.player.health > 25 ? Color::rgb(255, 145, 35) : Color::rgb(255, 40, 40));
    draw_panel(1, "HEALTH", std::to_string(game.player.health) + "%", hp_c);

    // Marine Face portrait in slot 2
    {
        int fx = 2 * col_w + 3;
        int fw = col_w - 6;
        fb.fill_rect(fx, y0 + 4, fw, hud_h - 8, Color::rgb(26, 28, 32));
        fb.draw_rect_outline(fx, y0 + 4, fw, hud_h - 8, Color::rgb(96, 100, 108));
        const Texture& face = assets.faces[game.get_marine_face()];
        int fsize = std::min(fw - 4, hud_h - 10);
        int ox = fx + (fw - fsize) / 2;
        int oy = y0 + (hud_h - fsize) / 2;
        for (int py = 0; py < fsize; ++py) {
            int sy = (py * face.height) / std::max(1, fsize);
            for (int px = 0; px < fsize; ++px) {
                int sx = (px * face.width) / std::max(1, fsize);
                fb.set_pixel(ox + px, oy + py, face.sample(sx, sy));
            }
        }
    }

    draw_panel(3, "ARMOR", std::to_string(game.player.armor) + "%", Color::rgb(85, 225, 110));

    // Weapon & Keys in slot 4
    {
        int kx = 4 * col_w + 3;
        int kw = col_w - 6;
        fb.fill_rect(kx, y0 + 4, kw, hud_h - 8, Color::rgb(32, 34, 38));
        fb.draw_rect_outline(kx, y0 + 4, kw, hud_h - 8, Color::rgb(82, 86, 94));
        draw_text_centered(fb, kx + kw / 2, y0 + 7, game.player.weapon_name(),
                           Color::rgb(215, 220, 230), 1);
        int ky = y0 + hud_h - 13;
        int kw3 = std::max(6, (kw - 16) / 3);
        fb.fill_rect(kx + 4, ky, kw3, 7,
                     game.player.has_blue_key ? Color::rgb(48, 140, 255) : Color::rgb(46, 50, 58));
        fb.fill_rect(kx + 8 + kw3, ky, kw3, 7,
                     game.player.has_red_key ? Color::rgb(245, 45, 45) : Color::rgb(46, 50, 58));
        fb.fill_rect(kx + 12 + kw3 * 2, ky, kw3, 7,
                     game.player.has_yellow_key ? Color::rgb(250, 215, 40) : Color::rgb(46, 50, 58));
    }

    // Level & Kills in slot 5
    {
        std::string kill_str = std::to_string(game.kills) + "/" + std::to_string(game.total_enemies);
        draw_panel(5, game.level.code, kill_str, Color::rgb(245, 130, 65));
    }
}

void Renderer3D::render_pixel_overlays(Framebuffer& fb, int view_h, const GameState& game) {
    int cx = fb.width / 2;
    int cy = view_h / 2;

    if (game.screen == GameScreen::Title) {
        fb.fill_rect(0, 0, fb.width, view_h, Color::rgba(10, 6, 8, 175));
        int box_w = std::min(fb.width - 20, 320);
        int box_h = std::min(view_h - 16, 168);
        int bx = cx - box_w / 2;
        int by = cy - box_h / 2;
        fb.fill_rect(bx, by, box_w, box_h, Color::rgba(22, 16, 18, 225));
        fb.draw_rect_outline(bx, by, box_w, box_h, Color::rgb(215, 52, 32));
        fb.draw_rect_outline(bx + 2, by + 2, box_w - 4, box_h - 4, Color::rgb(120, 34, 24));

        int title_scale = (fb.width >= 300) ? 3 : 2;
        draw_text_centered(fb, cx, by + 14, "DOOMTERM", Color::rgb(245, 58, 34), title_scale);
        draw_text_centered(fb, cx, by + 14 + title_scale * 8 + 4,
                           "TERMINAL FPS - KITTY + ANSI EDITION", Color::rgb(245, 196, 72), 1);

        int ly = by + 14 + title_scale * 8 + 24;
        draw_text_centered(fb, cx, ly, "WASD: MOVE/STRAFE   ARROWS: TURN", Color::rgb(210, 214, 220), 1);
        draw_text_centered(fb, cx, ly + 12, "SPACE/CLICK: FIRE   E: OPEN DOOR/EXIT", Color::rgb(210, 214, 220), 1);
        draw_text_centered(fb, cx, ly + 24, "1-4: WEAPONS   TAB: MAP   V: RENDERER", Color::rgb(210, 214, 220), 1);
        draw_text_centered(fb, cx, ly + 36, "SHIFT: SPRINT   P: PAUSE   ESC/Q: QUIT", Color::rgb(210, 214, 220), 1);

        bool blink = (static_cast<int>(game.world_time * 2.5f) % 2) == 0;
        Color prompt_c = blink ? Color::rgb(255, 235, 95) : Color::rgb(220, 120, 45);
        draw_text_centered(fb, cx, by + box_h - 22, "PRESS ENTER OR SPACE TO START", prompt_c, 1);
        return;
    }

    if (game.screen == GameScreen::Paused) {
        fb.fill_rect(0, 0, fb.width, view_h, Color::rgba(0, 0, 0, 155));
        draw_text_centered(fb, cx, cy - 28, "PAUSED", Color::rgb(250, 200, 60), 2);
        draw_text_centered(fb, cx, cy + 2, "ENTER/P: RESUME   V: SWITCH RENDERER", Color::rgb(220, 224, 230), 1);
        draw_text_centered(fb, cx, cy + 16, "ESC/Q: QUIT TO TERMINAL", Color::rgb(185, 190, 198), 1);
        return;
    }

    if (game.screen == GameScreen::Dead) {
        draw_text_centered(fb, cx, cy - 24, "YOU DIED", Color::rgb(255, 45, 45), 3);
        draw_text_centered(fb, cx, cy + 12, "PRESS ENTER TO RESTART LEVEL", Color::rgb(250, 235, 190), 1);
        return;
    }

    if (game.screen == GameScreen::Intermission) {
        fb.fill_rect(0, 0, fb.width, view_h, Color::rgba(14, 12, 16, 220));
        int kill_pct = (game.total_enemies > 0) ? (game.kills * 100 / game.total_enemies) : 100;
        int item_pct = (game.total_items > 0) ? (game.items_collected * 100 / game.total_items) : 100;
        int secs = static_cast<int>(game.level_time);

        draw_text_centered(fb, cx, cy - 52, game.level.code + " FINISHED!", Color::rgb(245, 68, 42), 2);
        draw_text_centered(fb, cx, cy - 30, game.level.name, Color::rgb(240, 205, 95), 1);

        char buf[64];
        std::snprintf(buf, sizeof(buf), "KILLS: %d/%d (%d%%)", game.kills, game.total_enemies, kill_pct);
        draw_text_centered(fb, cx, cy - 8, buf, Color::rgb(230, 235, 240), 1);
        std::snprintf(buf, sizeof(buf), "ITEMS: %d/%d (%d%%)", game.items_collected, game.total_items, item_pct);
        draw_text_centered(fb, cx, cy + 6, buf, Color::rgb(230, 235, 240), 1);
        std::snprintf(buf, sizeof(buf), "TIME: %02d:%02d   PAR: %02d:%02d",
                      secs / 60, secs % 60, game.level.par_seconds / 60, game.level.par_seconds % 60);
        draw_text_centered(fb, cx, cy + 20, buf, Color::rgb(130, 225, 255), 1);

        draw_text_centered(fb, cx, cy + 44, "PRESS ENTER FOR NEXT LEVEL", Color::rgb(255, 235, 95), 1);
        return;
    }

    if (game.screen == GameScreen::Victory) {
        fb.fill_rect(0, 0, fb.width, view_h, Color::rgba(16, 8, 10, 215));
        draw_text_centered(fb, cx, cy - 34, "VICTORY!", Color::rgb(255, 205, 55), 3);
        draw_text_centered(fb, cx, cy + 2, "HELLS GATE HAS BEEN SEALED.", Color::rgb(240, 240, 240), 1);
        draw_text_centered(fb, cx, cy + 16, "THANK YOU FOR PLAYING DOOMTERM!", Color::rgb(135, 225, 255), 1);
        draw_text_centered(fb, cx, cy + 36, "ENTER: PLAY AGAIN   ESC/Q: QUIT", Color::rgb(250, 230, 110), 1);
    }
}

} // namespace doom
