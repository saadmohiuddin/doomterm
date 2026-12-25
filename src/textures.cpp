#include "textures.hpp"
#include <cmath>

namespace doom {

namespace {

inline uint32_t hash2d(int x, int y, uint32_t seed = 1337u) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u +
                 static_cast<uint32_t>(y) * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline int noise_range(int x, int y, int lo, int hi, uint32_t seed = 1337u) {
    uint32_t h = hash2d(x, y, seed);
    return lo + static_cast<int>(h % static_cast<uint32_t>(hi - lo + 1));
}

inline Color jitter(Color c, int x, int y, int amt, uint32_t seed = 42u) {
    int n = noise_range(x, y, -amt, amt, seed);
    return Color::rgba(clamp_u8(c.r + n), clamp_u8(c.g + n), clamp_u8(c.b + n), c.a);
}

} // namespace

void Texture::fill_rect(int x, int y, int w, int h, Color c) {
    for (int py = y; py < y + h; ++py) {
        for (int px = x; px < x + w; ++px) {
            set(px, py, c);
        }
    }
}

void Texture::fill_circle(int cx, int cy, int r, Color c) {
    int r2 = r * r;
    for (int py = cy - r; py <= cy + r; ++py) {
        for (int px = cx - r; px <= cx + r; ++px) {
            int dx = px - cx;
            int dy = py - cy;
            if (dx * dx + dy * dy <= r2) set(px, py, c);
        }
    }
}

void Texture::fill_ellipse(int cx, int cy, int rx, int ry, Color c) {
    if (rx <= 0 || ry <= 0) return;
    for (int py = cy - ry; py <= cy + ry; ++py) {
        for (int px = cx - rx; px <= cx + rx; ++px) {
            float dx = static_cast<float>(px - cx) / static_cast<float>(rx);
            float dy = static_cast<float>(py - cy) / static_cast<float>(ry);
            if (dx * dx + dy * dy <= 1.0f) set(px, py, c);
        }
    }
}

static void gen_tech_wall(Texture& t) {
    t.create(kTexSize, kTexSize, Color::rgb(96, 98, 92));
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            // Classic STARTAN tan-olive tech panels
            Color base = (y < 48) ? Color::rgb(112, 108, 94) : Color::rgb(74, 76, 72);
            // Vertical panel ribs
            if (x == 0 || x == 31 || x == 32 || x == 63) base = Color::rgb(46, 48, 46);
            else if (x == 1 || x == 33) base = Color::rgb(142, 138, 122);
            // Horizontal seams
            if (y == 0 || y == 24 || y == 48 || y == 63) base = Color::rgb(42, 44, 42);
            else if (y == 1 || y == 25 || y == 49) base = Color::rgb(138, 134, 118);
            // Bottom caution stripe band
            if (y >= 54 && y <= 60) {
                bool stripe = ((x + y) / 6) % 2 == 0;
                base = stripe ? Color::rgb(184, 142, 26) : Color::rgb(34, 34, 34);
            }
            // Grime gradient near bottom
            if (y > 40) {
                float f = 1.0f - (y - 40) * 0.008f;
                base = shade_color(base, f);
            }
            t.set(x, y, jitter(base, x, y, 7, 101));
        }
    }
    // Rivets
    const int rx[4] = {4, 27, 36, 59};
    const int ry[4] = {4, 20, 28, 44};
    for (int y : ry) {
        for (int x : rx) {
            t.set(x, y, Color::rgb(165, 162, 150));
            t.set(x + 1, y + 1, Color::rgb(38, 38, 38));
        }
    }
}

static void gen_brick_wall(Texture& t) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        int row = y / 8;
        int ly = y % 8;
        int offset = (row % 2) * 8;
        for (int x = 0; x < 64; ++x) {
            int bx = (x + offset) % 16;
            bool mortar = (ly == 0 || bx == 0);
            if (mortar) {
                t.set(x, y, jitter(Color::rgb(32, 24, 22), x, y, 5, 202));
            } else {
                int brick_id = row * 7 + ((x + offset) / 16);
                int tint = noise_range(brick_id, row, -16, 16, 203);
                Color c = Color::rgb(
                    clamp_u8(108 + tint),
                    clamp_u8(52 + tint / 2),
                    clamp_u8(42 + tint / 2));
                if (ly == 1 || bx == 1) c = shade_color(c, 1.18f);
                if (ly == 7 || bx == 15) c = shade_color(c, 0.75f);
                t.set(x, y, jitter(c, x, y, 8, 204));
            }
        }
    }
}

static void gen_comp_wall(Texture& t) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            Color c = Color::rgb(52, 58, 66);
            if (x < 3 || x > 60 || y < 3 || y > 60) c = Color::rgb(34, 38, 44);
            t.set(x, y, jitter(c, x, y, 5, 301));
        }
    }
    // Upper glowing CRT terminal
    t.fill_rect(7, 7, 50, 28, Color::rgb(20, 26, 28));
    t.fill_rect(9, 9, 46, 24, Color::rgb(12, 54, 48));
    // Scanlines + waveform + data bars
    for (int y = 11; y < 31; y += 2) {
        for (int x = 11; x < 53; ++x) {
            Color c = Color::rgb(18, 72, 62);
            if (y == 15 && x < 42) c = Color::rgb(70, 235, 190);
            if (y == 19 && x < 34) c = Color::rgb(60, 210, 175);
            if (y == 23 && (x % 4 != 0) && x < 48) c = Color::rgb(240, 190, 50);
            if (y == 27 && x < 28) c = Color::rgb(70, 235, 190);
            t.set(x, y, c);
        }
    }
    // Lower server rack vents + status LEDs
    for (int y = 40; y < 58; y += 3) {
        t.fill_rect(8, y, 32, 2, Color::rgb(22, 26, 30));
    }
    t.fill_rect(45, 41, 4, 4, Color::rgb(240, 48, 48));
    t.fill_rect(51, 41, 4, 4, Color::rgb(48, 240, 96));
    t.fill_rect(45, 48, 4, 4, Color::rgb(250, 200, 40));
    t.fill_rect(51, 48, 4, 4, Color::rgb(56, 180, 255));
}

static void gen_marble_wall(Texture& t) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            float vein = std::sin(x * 0.14f + std::sin(y * 0.18f) * 2.3f);
            bool is_vein = std::abs(vein) < 0.16f;
            Color c = is_vein ? Color::rgb(138, 34, 34) : Color::rgb(58, 50, 54);
            if (x == 0 || x == 63 || y == 0 || y == 63) c = Color::rgb(26, 22, 24);
            t.set(x, y, jitter(c, x, y, 7, 401));
        }
    }
    // Demon sigil ring in center
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            float dx = x - 31.5f, dy = y - 31.5f;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d > 17.5f && d < 20.5f) {
                t.set(x, y, Color::rgb(190, 48, 36));
            }
            // Inner diamond/horns
            if (std::abs(dx) + std::abs(dy) > 12.0f && std::abs(dx) + std::abs(dy) < 14.5f) {
                t.set(x, y, Color::rgb(215, 72, 42));
            }
        }
    }
}

static void gen_door(Texture& t, Color key_trim, bool has_trim) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            Color c = Color::rgb(82, 88, 94);
            if (y % 8 == 0) c = Color::rgb(44, 48, 52);
            else if (y % 8 == 1) c = Color::rgb(112, 118, 126);
            // Outer armored frame
            if (x < 6 || x >= 58) c = Color::rgb(54, 58, 62);
            // Center vertical seam
            if (x == 31 || x == 32) c = Color::rgb(28, 30, 32);
            // Caution chevrons near bottom
            if (y >= 52 && y <= 59 && x >= 7 && x < 57) {
                bool s = ((x + y) / 5) % 2 == 0;
                c = s ? Color::rgb(200, 152, 24) : Color::rgb(32, 32, 32);
            }
            // Keycard colored light bars on frame
            if (has_trim && ((x >= 2 && x <= 4) || (x >= 59 && x <= 61)) && (y >= 8 && y <= 54)) {
                c = key_trim;
            }
            t.set(x, y, jitter(c, x, y, 5, 501));
        }
    }
    // Center lock emblem
    t.fill_rect(26, 26, 12, 12, Color::rgb(36, 38, 42));
    t.fill_rect(28, 28, 8, 8, has_trim ? key_trim : Color::rgb(190, 190, 195));
}

static void gen_exit_wall(Texture& t) {
    gen_tech_wall(t);
    // Glowing red/amber exit switch box
    t.fill_rect(14, 14, 36, 36, Color::rgb(32, 34, 38));
    t.fill_rect(17, 17, 30, 30, Color::rgb(52, 24, 24));
    t.fill_rect(20, 20, 24, 10, Color::rgb(235, 62, 34));
    // Red glowing lever/button
    t.fill_rect(24, 33, 16, 10, Color::rgb(255, 195, 42));
    t.fill_rect(26, 35, 12, 6, Color::rgb(255, 70, 30));
}

static void gen_floor_tech(Texture& t) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            Color c = Color::rgb(60, 62, 66);
            if (x % 32 == 0 || y % 32 == 0) c = Color::rgb(36, 38, 42);
            else if (x % 32 == 1 || y % 32 == 1) c = Color::rgb(78, 82, 88);
            else if ((x % 8 == 4) && (y % 8 == 4)) c = Color::rgb(48, 50, 54);
            t.set(x, y, jitter(c, x, y, 5, 601));
        }
    }
}

static void gen_floor_nukage(Texture& t) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            float wave = std::sin(x * 0.25f) * std::cos(y * 0.25f) +
                         0.5f * std::sin((x + y) * 0.18f);
            int g = clamp_u8(static_cast<int>(130 + wave * 48));
            int r = clamp_u8(static_cast<int>(38 + wave * 24));
            int b = clamp_u8(static_cast<int>(24 + wave * 12));
            t.set(x, y, jitter(Color::rgb(r, g, b), x, y, 8, 602));
        }
    }
    t.fill_circle(18, 22, 5, Color::rgb(130, 240, 80));
    t.fill_circle(46, 42, 6, Color::rgb(150, 250, 95));
}

static void gen_floor_hell(Texture& t) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            float v = std::sin(x * 0.21f + std::cos(y * 0.19f) * 2.0f);
            if (std::abs(v) < 0.14f) {
                t.set(x, y, jitter(Color::rgb(235, 95, 22), x, y, 14, 603));
            } else {
                t.set(x, y, jitter(Color::rgb(52, 34, 30), x, y, 9, 604));
            }
        }
    }
}

static void gen_ceil_tech(Texture& t) {
    t.create(kTexSize, kTexSize);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            Color c = Color::rgb(44, 46, 52);
            if (x < 4 || x >= 60 || y < 4 || y >= 60) c = Color::rgb(30, 32, 36);
            // Recessed ceiling light fixture
            if (x >= 20 && x < 44 && y >= 20 && y < 44) {
                c = Color::rgb(180, 195, 190);
                if (x == 20 || x == 43 || y == 20 || y == 43) c = Color::rgb(70, 76, 80);
            }
            t.set(x, y, jitter(c, x, y, 4, 701));
        }
    }
}

static void gen_sky(Texture& t, bool hell) {
    const int W = 256;
    const int H = 64;
    t.create(W, H);
    for (int y = 0; y < H; ++y) {
        float ty = static_cast<float>(y) / static_cast<float>(H - 1);
        Color top = hell ? Color::rgb(65, 10, 10) : Color::rgb(32, 22, 38);
        Color mid = hell ? Color::rgb(165, 34, 16) : Color::rgb(122, 56, 44);
        Color bot = hell ? Color::rgb(230, 105, 32) : Color::rgb(175, 96, 62);
        Color sky_c = (ty < 0.55f)
            ? lerp_color(top, mid, ty / 0.55f)
            : lerp_color(mid, bot, (ty - 0.55f) / 0.45f);
        for (int x = 0; x < W; ++x) {
            float clouds = std::sin(x * 0.07f + y * 0.14f) * std::cos(x * 0.03f - y * 0.09f);
            Color c = shade_color(sky_c, 0.90f + 0.18f * clouds);
            // Phobos jagged mountain range silhouette near horizon
            float m1 = 44.0f + 10.0f * std::sin(x * 0.049f) + 5.0f * std::sin(x * 0.13f + 1.2f)
                       + 3.0f * std::cos(x * 0.27f);
            if (y > static_cast<int>(m1)) {
                c = hell ? Color::rgb(34, 14, 14) : Color::rgb(30, 22, 24);
                if (y < static_cast<int>(m1) + 2) {
                    c = hell ? Color::rgb(110, 32, 20) : Color::rgb(64, 38, 36);
                }
            }
            t.set(x, y, jitter(c, x, y, 4, hell ? 801 : 802));
        }
    }
}

// --- Procedural 32x32 Enemy & Item Sprites ---

static void gen_zombie_sprite(Texture& t, int frame) {
    t.create(32, 32, Color::rgba(0, 0, 0, 0));
    if (frame == 3) { // Dead
        t.fill_ellipse(16, 27, 11, 3, Color::rgb(130, 16, 16));
        t.fill_rect(7, 24, 18, 4, Color::rgb(72, 92, 58));
        t.fill_circle(23, 25, 3, Color::rgb(168, 134, 108));
        t.fill_rect(10, 22, 10, 2, Color::rgb(64, 64, 68));
        return;
    }
    int leg_off = (frame == 0) ? -1 : (frame == 1 ? 1 : 0);
    // Boots & legs
    t.fill_rect(11, 21 + leg_off, 4, 9, Color::rgb(58, 70, 52));
    t.fill_rect(17, 21 - leg_off, 4, 9, Color::rgb(58, 70, 52));
    t.fill_rect(10, 28 + leg_off, 5, 3, Color::rgb(36, 36, 38));
    t.fill_rect(17, 28 - leg_off, 5, 3, Color::rgb(36, 36, 38));
    // Olive marine armor torso
    t.fill_rect(10, 11, 12, 11, Color::rgb(78, 104, 64));
    t.fill_rect(12, 13, 8, 6, Color::rgb(96, 122, 78));
    // Belt
    t.fill_rect(10, 20, 12, 2, Color::rgb(46, 40, 34));
    // Head + helmet + glowing red eyes
    t.fill_circle(16, 7, 4, Color::rgb(174, 138, 112));
    t.fill_rect(12, 3, 8, 3, Color::rgb(74, 98, 62));
    t.set(14, 7, Color::rgb(255, 40, 40));
    t.set(18, 7, Color::rgb(255, 40, 40));
    // Arms & Rifle
    t.fill_rect(7, 12, 3, 7, Color::rgb(158, 124, 100));
    t.fill_rect(22, 12, 3, 7, Color::rgb(158, 124, 100));
    if (frame == 2) {
        // Aiming rifle forward with muzzle flash
        t.fill_rect(14, 14, 12, 3, Color::rgb(48, 50, 56));
        t.fill_circle(27, 15, 3, Color::rgb(255, 220, 70));
        t.fill_circle(27, 15, 1, Color::rgb(255, 255, 240));
    } else {
        t.fill_rect(10, 15, 14, 3, Color::rgb(48, 50, 56));
    }
}

static void gen_imp_sprite(Texture& t, int frame) {
    t.create(32, 32, Color::rgba(0, 0, 0, 0));
    if (frame == 3) {
        t.fill_ellipse(16, 27, 12, 3, Color::rgb(138, 18, 18));
        t.fill_ellipse(16, 25, 9, 3, Color::rgb(112, 68, 44));
        return;
    }
    int leg_off = (frame == 0) ? -1 : (frame == 1 ? 1 : 0);
    // Muscular brown legs
    t.fill_rect(10, 20 + leg_off, 4, 10, Color::rgb(116, 72, 46));
    t.fill_rect(18, 20 - leg_off, 4, 10, Color::rgb(116, 72, 46));
    // Torso with bone spikes
    t.fill_ellipse(16, 16, 7, 7, Color::rgb(132, 82, 52));
    t.fill_ellipse(16, 15, 5, 4, Color::rgb(154, 98, 64));
    t.set(11, 12, Color::rgb(228, 218, 195));
    t.set(21, 12, Color::rgb(228, 218, 195));
    t.set(16, 14, Color::rgb(228, 218, 195));
    // Head + horns + glowing yellow eyes
    t.fill_circle(16, 7, 4, Color::rgb(136, 84, 54));
    t.fill_rect(11, 2, 2, 4, Color::rgb(218, 204, 178));
    t.fill_rect(19, 2, 2, 4, Color::rgb(218, 204, 178));
    t.set(14, 7, Color::rgb(255, 225, 40));
    t.set(18, 7, Color::rgb(255, 225, 40));
    // Arms / fireball casting
    if (frame == 2) {
        t.fill_rect(6, 9, 4, 8, Color::rgb(132, 82, 52));
        t.fill_rect(22, 9, 4, 8, Color::rgb(132, 82, 52));
        t.fill_circle(24, 9, 4, Color::rgb(255, 110, 20));
        t.fill_circle(24, 9, 2, Color::rgb(255, 240, 120));
    } else {
        t.fill_rect(6, 13, 4, 9, Color::rgb(122, 74, 46));
        t.fill_rect(22, 13, 4, 9, Color::rgb(122, 74, 46));
    }
}

static void gen_pinky_sprite(Texture& t, int frame) {
    t.create(32, 32, Color::rgba(0, 0, 0, 0));
    if (frame == 3) {
        t.fill_ellipse(16, 27, 13, 4, Color::rgb(140, 20, 30));
        t.fill_ellipse(16, 24, 11, 4, Color::rgb(185, 78, 92));
        return;
    }
    int shift = (frame == 0) ? -1 : 1;
    // Thick hunched muscular pink beast
    t.fill_rect(8, 20 + shift, 6, 10, Color::rgb(172, 72, 86));
    t.fill_rect(18, 20 - shift, 6, 10, Color::rgb(172, 72, 86));
    t.fill_ellipse(16, 16, 11, 9, Color::rgb(198, 86, 102));
    t.fill_ellipse(16, 14, 8, 6, Color::rgb(218, 108, 120));
    // Horns
    t.fill_rect(7, 5, 3, 5, Color::rgb(225, 215, 195));
    t.fill_rect(22, 5, 3, 5, Color::rgb(225, 215, 195));
    // Fierce yellow eyes
    t.fill_rect(11, 10, 3, 2, Color::rgb(255, 235, 60));
    t.fill_rect(18, 10, 3, 2, Color::rgb(255, 235, 60));
    // Snapping jaw
    int jaw_h = (frame == 2) ? 6 : 3;
    t.fill_rect(10, 14, 12, jaw_h, Color::rgb(70, 12, 20));
    for (int x = 11; x <= 20; x += 3) {
        t.set(x, 14, Color::rgb(248, 248, 240));
        t.set(x + 1, 14 + jaw_h - 1, Color::rgb(248, 248, 240));
    }
}

static void gen_caco_sprite(Texture& t, int frame) {
    t.create(32, 32, Color::rgba(0, 0, 0, 0));
    if (frame == 3) {
        t.fill_ellipse(16, 26, 13, 4, Color::rgb(42, 62, 165)); // classic blue blood!
        t.fill_ellipse(16, 24, 11, 4, Color::rgb(145, 28, 28));
        return;
    }
    int bob = (frame == 1) ? -2 : 0;
    int cy = 14 + bob;
    // Horns around top crown
    t.fill_rect(8, cy - 11, 3, 5, Color::rgb(195, 185, 160));
    t.fill_rect(21, cy - 11, 3, 5, Color::rgb(195, 185, 160));
    t.fill_rect(14, cy - 12, 4, 4, Color::rgb(175, 165, 140));
    // Crimson spherical body
    t.fill_circle(16, cy, 10, Color::rgb(188, 36, 36));
    t.fill_circle(15, cy - 2, 7, Color::rgb(218, 52, 44));
    // Giant glowing emerald eye
    t.fill_circle(16, cy - 3, 4, Color::rgb(30, 185, 70));
    t.fill_circle(16, cy - 3, 2, Color::rgb(140, 255, 120));
    t.set(16, cy - 3, Color::rgb(10, 40, 10));
    // Wide grinning blue-interior mouth
    int mh = (frame == 2) ? 6 : 4;
    t.fill_ellipse(16, cy + 5, 7, mh / 2 + 1, Color::rgb(45, 65, 160));
    for (int x = 11; x <= 21; x += 2) {
        t.set(x, cy + 3, Color::rgb(245, 245, 235));
    }
    if (frame == 2) {
        // Charging plasma glow in mouth
        t.fill_circle(16, cy + 5, 3, Color::rgb(130, 220, 255));
        t.fill_circle(16, cy + 5, 1, Color::rgb(255, 255, 255));
    }
}

static void gen_pickup_sprites(std::array<Texture, SPR_COUNT>& s) {
    // Medkit
    {
        auto& t = s[SPR_MEDKIT];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(6, 17, 20, 13, Color::rgb(225, 225, 220));
        t.fill_rect(7, 18, 18, 11, Color::rgb(245, 245, 242));
        t.fill_rect(14, 20, 4, 8, Color::rgb(215, 28, 28));
        t.fill_rect(12, 22, 8, 4, Color::rgb(215, 28, 28));
    }
    // Stimpack
    {
        auto& t = s[SPR_STIMPACK];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(11, 20, 10, 10, Color::rgb(220, 220, 215));
        t.fill_rect(15, 22, 2, 6, Color::rgb(215, 28, 28));
        t.fill_rect(13, 24, 6, 2, Color::rgb(215, 28, 28));
    }
    // Green Armor
    {
        auto& t = s[SPR_ARMOR];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(8, 14, 16, 15, Color::rgb(36, 148, 54));
        t.fill_rect(10, 16, 12, 11, Color::rgb(58, 190, 76));
        t.fill_rect(13, 14, 6, 4, Color::rgba(0, 0, 0, 0));
        t.fill_rect(11, 22, 10, 3, Color::rgb(28, 102, 42));
    }
    // Shotgun Shells
    {
        auto& t = s[SPR_SHELLS];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(7, 20, 18, 10, Color::rgb(165, 115, 48));
        for (int x = 9; x <= 21; x += 3) {
            t.fill_rect(x, 19, 2, 6, Color::rgb(210, 38, 32));
            t.fill_rect(x, 25, 2, 2, Color::rgb(230, 195, 65));
        }
    }
    // Energy Cells
    {
        auto& t = s[SPR_CELLS];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(8, 18, 16, 12, Color::rgb(64, 72, 82));
        t.fill_rect(10, 20, 5, 8, Color::rgb(52, 225, 255));
        t.fill_rect(17, 20, 5, 8, Color::rgb(52, 225, 255));
    }
    // Keycards
    auto make_key = [](Texture& t, Color c) {
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(9, 16, 14, 11, Color::rgb(220, 225, 232));
        t.fill_rect(10, 17, 12, 9, c);
        t.fill_rect(11, 19, 5, 3, Color::rgb(255, 255, 255));
        t.fill_rect(11, 23, 10, 2, Color::rgb(30, 32, 36));
    };
    make_key(s[SPR_KEY_BLUE], Color::rgb(48, 130, 255));
    make_key(s[SPR_KEY_RED], Color::rgb(245, 45, 45));
    make_key(s[SPR_KEY_YELLOW], Color::rgb(250, 215, 40));

    // Explosive Nukage Barrel
    {
        auto& t = s[SPR_BARREL];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(9, 10, 14, 21, Color::rgb(78, 84, 82));
        t.fill_rect(11, 10, 8, 21, Color::rgb(104, 112, 108));
        t.fill_rect(8, 15, 16, 2, Color::rgb(52, 56, 54));
        t.fill_rect(8, 23, 16, 2, Color::rgb(52, 56, 54));
        // Glowing green radioactive top!
        t.fill_ellipse(16, 10, 7, 3, Color::rgb(75, 245, 65));
        t.fill_ellipse(16, 10, 4, 2, Color::rgb(185, 255, 145));
    }
    // Explosions
    {
        auto& t0 = s[SPR_EXPLOSION0];
        t0.create(32, 32, Color::rgba(0, 0, 0, 0));
        t0.fill_circle(16, 16, 13, Color::rgb(220, 62, 18));
        t0.fill_circle(16, 16, 9, Color::rgb(255, 168, 28));
        t0.fill_circle(16, 16, 5, Color::rgb(255, 250, 185));

        auto& t1 = s[SPR_EXPLOSION1];
        t1.create(32, 32, Color::rgba(0, 0, 0, 0));
        t1.fill_circle(12, 14, 8, Color::rgb(190, 52, 18));
        t1.fill_circle(21, 18, 7, Color::rgb(210, 80, 20));
        t1.fill_circle(16, 12, 6, Color::rgb(255, 190, 45));
    }
    // Projectiles
    {
        auto& t = s[SPR_FIREBALL];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_circle(16, 16, 7, Color::rgb(225, 65, 16));
        t.fill_circle(16, 16, 5, Color::rgb(255, 165, 24));
        t.fill_circle(16, 16, 2, Color::rgb(255, 252, 195));
    }
    {
        auto& t = s[SPR_CACOBALL];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_circle(16, 16, 7, Color::rgb(195, 40, 235));
        t.fill_circle(16, 16, 5, Color::rgb(75, 225, 255));
        t.fill_circle(16, 16, 2, Color::rgb(255, 255, 255));
    }
    {
        auto& t = s[SPR_PLASMA_BOLT];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_circle(16, 16, 6, Color::rgb(24, 155, 255));
        t.fill_circle(16, 16, 4, Color::rgb(125, 240, 255));
        t.fill_circle(16, 16, 2, Color::rgb(245, 255, 255));
    }
    // Tech Lamp
    {
        auto& t = s[SPR_LAMP];
        t.create(32, 32, Color::rgba(0, 0, 0, 0));
        t.fill_rect(13, 10, 6, 21, Color::rgb(72, 76, 82));
        t.fill_rect(11, 28, 10, 3, Color::rgb(52, 54, 58));
        t.fill_rect(12, 4, 8, 7, Color::rgb(210, 245, 255));
        t.fill_rect(14, 5, 4, 5, Color::rgb(255, 255, 255));
    }
}

static void gen_weapons(AssetBank& bank) {
    // 1. Chainsaw (96x64)
    for (int f = 0; f < 3; ++f) {
        auto& t = bank.weapons[static_cast<int>(WeaponType::Chainsaw)][f];
        t.create(96, 64, Color::rgba(0, 0, 0, 0));
        int shake = (f == 1) ? -2 : (f == 2 ? 2 : 0);
        // Long steel guide bar angled slightly toward center
        for (int i = 0; i < 36; ++i) {
            int x = 36 + i / 3 + shake;
            int y = 44 - i;
            t.fill_rect(x, y, 12, 2, Color::rgb(142, 148, 156));
            t.fill_rect(x + 2, y, 8, 2, Color::rgb(96, 102, 110));
            // Alternating chain teeth
            if ((i + f * 2) % 4 < 2) {
                t.fill_rect(x - 2, y, 2, 2, Color::rgb(225, 230, 238));
                t.fill_rect(x + 12, y, 2, 2, Color::rgb(225, 230, 238));
            }
        }
        // Motor body + safety guard
        t.fill_rect(26 + shake, 42, 34, 22, Color::rgb(185, 58, 32));
        t.fill_rect(30 + shake, 46, 26, 14, Color::rgb(64, 68, 74));
        t.fill_rect(22 + shake, 38, 42, 4, Color::rgb(38, 40, 44));
        if (f == 1) {
            // Sparks when sawing
            t.fill_circle(48, 12, 4, Color::rgb(255, 220, 80));
            t.fill_circle(54, 16, 2, Color::rgb(255, 255, 220));
        }
    }

    // 2. Pistol (96x64)
    for (int f = 0; f < 3; ++f) {
        auto& t = bank.weapons[static_cast<int>(WeaponType::Pistol)][f];
        t.create(96, 64, Color::rgba(0, 0, 0, 0));
        int kick = (f == 1) ? 4 : (f == 2 ? 2 : 0);
        if (f == 1) {
            // Bright muzzle flash
            t.fill_circle(48, 18, 12, Color::rgb(255, 130, 20));
            t.fill_circle(48, 18, 7, Color::rgb(255, 235, 80));
            t.fill_circle(48, 18, 3, Color::rgb(255, 255, 240));
        }
        // Slide & barrel
        t.fill_rect(42, 24 + kick, 12, 22, Color::rgb(78, 82, 90));
        t.fill_rect(44, 24 + kick, 8, 20, Color::rgb(122, 128, 138));
        t.fill_rect(46, 22 + kick, 4, 4, Color::rgb(36, 38, 42)); // iron sight
        // Grip & gloved marine hands
        t.fill_rect(38, 44 + kick, 20, 20, Color::rgb(162, 118, 88));
        t.fill_rect(40, 46 + kick, 16, 18, Color::rgb(82, 62, 48));
    }

    // 3. Pump Shotgun (96x64)
    for (int f = 0; f < 3; ++f) {
        auto& t = bank.weapons[static_cast<int>(WeaponType::Shotgun)][f];
        t.create(96, 64, Color::rgba(0, 0, 0, 0));
        int kick = (f == 1) ? 6 : (f == 2 ? 3 : 0);
        if (f == 1) {
            t.fill_circle(48, 15, 15, Color::rgb(255, 110, 18));
            t.fill_circle(48, 15, 10, Color::rgb(255, 225, 65));
            t.fill_circle(48, 15, 5, Color::rgb(255, 255, 235));
        }
        if (f == 2) {
            // Pump action angled frame!
            t.fill_rect(36, 20, 14, 34, Color::rgb(68, 72, 78));
            t.fill_rect(39, 22, 8, 30, Color::rgb(112, 118, 126));
            t.fill_rect(32, 34, 20, 16, Color::rgb(112, 68, 40)); // wooden pump forend
            t.fill_rect(28, 46, 24, 18, Color::rgb(158, 116, 86)); // hand pumping
        } else {
            // Twin steel barrel + magazine tube
            t.fill_rect(41, 20 + kick, 14, 28, Color::rgb(58, 62, 68));
            t.fill_rect(43, 20 + kick, 10, 26, Color::rgb(108, 114, 122));
            t.fill_rect(46, 20 + kick, 4, 24, Color::rgb(148, 154, 162));
            // Bead sight
            t.fill_rect(47, 18 + kick, 2, 2, Color::rgb(230, 195, 70));
            // Wooden forend + receiver
            t.fill_rect(38, 42 + kick, 20, 22, Color::rgb(118, 72, 42));
            t.fill_rect(41, 46 + kick, 14, 18, Color::rgb(88, 52, 30));
        }
    }

    // 4. Plasma Rifle (96x64)
    for (int f = 0; f < 3; ++f) {
        auto& t = bank.weapons[static_cast<int>(WeaponType::Plasma)][f];
        t.create(96, 64, Color::rgba(0, 0, 0, 0));
        int kick = (f == 1) ? 4 : 0;
        if (f == 1) {
            t.fill_circle(48, 16, 14, Color::rgb(35, 160, 255));
            t.fill_circle(48, 16, 8, Color::rgb(155, 245, 255));
            t.fill_circle(48, 16, 4, Color::rgb(255, 255, 255));
        }
        // Heavy futuristic plasma chassis
        t.fill_rect(34, 26 + kick, 28, 38, Color::rgb(68, 76, 88));
        t.fill_rect(38, 22 + kick, 20, 36, Color::rgb(102, 112, 128));
        // Cooling ribs with cyan glow
        Color glow = (f == 1) ? Color::rgb(180, 255, 255) : Color::rgb(42, 195, 245);
        for (int y = 26; y <= 46; y += 5) {
            t.fill_rect(36, y + kick, 24, 2, glow);
        }
        // Barrel tip
        t.fill_rect(43, 18 + kick, 10, 6, Color::rgb(42, 46, 54));
        t.fill_rect(45, 19 + kick, 6, 4, glow);
    }
}

static void gen_marine_faces(std::array<Texture, FACE_COUNT>& faces) {
    for (int i = 0; i < FACE_COUNT; ++i) {
        auto& t = faces[i];
        t.create(24, 24, Color::rgb(44, 46, 50));
        if (i == FACE_DEAD) {
            // Classic skull!
            t.fill_circle(12, 10, 7, Color::rgb(218, 212, 196));
            t.fill_rect(8, 15, 8, 5, Color::rgb(200, 195, 180));
            t.fill_rect(8, 9, 3, 3, Color::rgb(22, 18, 18));
            t.fill_rect(13, 9, 3, 3, Color::rgb(22, 18, 18));
            t.fill_rect(11, 13, 2, 2, Color::rgb(22, 18, 18));
            for (int x = 9; x <= 14; x += 2) t.set(x, 18, Color::rgb(30, 24, 24));
            continue;
        }
        // Neck & head
        t.fill_rect(9, 18, 6, 5, Color::rgb(168, 124, 96));
        t.fill_ellipse(12, 12, 7, 8, Color::rgb(208, 158, 124));
        // Hair (short marine buzzcut)
        t.fill_rect(6, 4, 12, 4, Color::rgb(78, 52, 34));
        t.fill_rect(5, 6, 2, 4, Color::rgb(78, 52, 34));
        t.fill_rect(17, 6, 2, 4, Color::rgb(78, 52, 34));
        // Eyes
        int look = (i == FACE_HEALTHY_LEFT) ? -1 : (i == FACE_HEALTHY_RIGHT ? 1 : 0);
        t.fill_rect(7, 10, 4, 2, Color::rgb(240, 240, 240));
        t.fill_rect(13, 10, 4, 2, Color::rgb(240, 240, 240));
        t.fill_rect(8 + look, 10, 2, 2, Color::rgb(32, 68, 120));
        t.fill_rect(14 + look, 10, 2, 2, Color::rgb(32, 68, 120));
        // Brows
        t.fill_rect(7, 9, 4, 1, Color::rgb(68, 44, 28));
        t.fill_rect(13, 9, 4, 1, Color::rgb(68, 44, 28));
        // Nose
        t.fill_rect(11, 12, 2, 2, Color::rgb(176, 126, 94));
        // Mouth expression
        if (i == FACE_GRIN) {
            t.fill_rect(8, 16, 8, 2, Color::rgb(245, 245, 240));
        } else if (i == FACE_HURT) {
            t.fill_rect(8, 15, 8, 4, Color::rgb(110, 24, 24));
            t.fill_rect(9, 16, 6, 2, Color::rgb(235, 235, 230));
        } else {
            t.fill_rect(9, 16, 6, 2, Color::rgb(138, 86, 72));
        }
        // Blood splatters when bloody/hurt
        if (i == FACE_BLOODY || i == FACE_HURT) {
            t.fill_rect(6, 12, 2, 5, Color::rgb(185, 20, 20));
            t.fill_rect(15, 7, 2, 3, Color::rgb(185, 20, 20));
            t.set(14, 17, Color::rgb(200, 24, 24));
        }
    }
}

void AssetBank::generate_all() {
    gen_tech_wall(textures[TEX_TECH_WALL]);
    gen_brick_wall(textures[TEX_BRICK_WALL]);
    gen_comp_wall(textures[TEX_COMP_WALL]);
    gen_marble_wall(textures[TEX_MARBLE_WALL]);
    gen_door(textures[TEX_DOOR], Color::rgb(180, 180, 185), false);
    gen_door(textures[TEX_DOOR_BLUE], Color::rgb(48, 140, 255), true);
    gen_door(textures[TEX_DOOR_RED], Color::rgb(245, 45, 45), true);
    gen_door(textures[TEX_DOOR_YELLOW], Color::rgb(250, 215, 40), true);
    gen_exit_wall(textures[TEX_EXIT]);
    gen_floor_tech(textures[TEX_FLOOR_TECH]);
    gen_floor_nukage(textures[TEX_FLOOR_NUKAGE]);
    gen_floor_hell(textures[TEX_FLOOR_HELL]);
    gen_ceil_tech(textures[TEX_CEIL_TECH]);

    gen_sky(sky_tech, false);
    gen_sky(sky_hell, true);

    for (int f = 0; f < 4; ++f) {
        gen_zombie_sprite(sprites[SPR_ZOMBIE_WALK0 + f], f);
        gen_imp_sprite(sprites[SPR_IMP_WALK0 + f], f);
        gen_pinky_sprite(sprites[SPR_PINKY_WALK0 + f], f);
        gen_caco_sprite(sprites[SPR_CACO_WALK0 + f], f);
    }

    gen_pickup_sprites(sprites);
    gen_weapons(*this);
    gen_marine_faces(faces);
}

} // namespace doom
