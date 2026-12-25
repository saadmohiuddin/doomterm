#include "display.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <zlib.h>

namespace doom {

namespace {

inline void append_int(std::string& out, int v) {
    char buf[16];
    int n = std::snprintf(buf, sizeof(buf), "%d", v);
    if (n > 0) out.append(buf, static_cast<size_t>(n));
}

inline void append_fg(std::string& out, uint8_t r, uint8_t g, uint8_t b) {
    out.append("\x1b[38;2;");
    append_int(out, r);
    out.push_back(';');
    append_int(out, g);
    out.push_back(';');
    append_int(out, b);
    out.push_back('m');
}

inline void append_bg(std::string& out, uint8_t r, uint8_t g, uint8_t b) {
    out.append("\x1b[48;2;");
    append_int(out, r);
    out.push_back(';');
    append_int(out, g);
    out.push_back(';');
    append_int(out, b);
    out.push_back('m');
}

inline void append_move(std::string& out, int row1, int col1) {
    out.append("\x1b[");
    append_int(out, row1);
    out.push_back(';');
    append_int(out, col1);
    out.push_back('H');
}

inline void append_centered_line(std::string& out, int row1, int cols,
                                 const std::string& text,
                                 const char* style = "\x1b[1;37;40m") {
    int len = static_cast<int>(text.size());
    int col = std::max(1, (cols - len) / 2 + 1);
    append_move(out, row1, col);
    out.append(style);
    if (len > cols) out.append(text, 0, static_cast<size_t>(cols));
    else out.append(text);
    out.append("\x1b[0m");
}

// 16 Unicode 2x2 Quadrant Block glyphs indexed by 4-bit mask:
// bit0=TL(0,0), bit1=TR(1,0), bit2=BL(0,1), bit3=BR(1,1)
const char* const kQuadGlyphs[16] = {
    " ",        // 0000
    "\xE2\x96\x98", // 0001 ▘
    "\xE2\x96\x9D", // 0010 ▝
    "\xE2\x96\x80", // 0011 ▀
    "\xE2\x96\x96", // 0100 ▖
    "\xE2\x96\x8C", // 0101 ▌
    "\xE2\x96\x9E", // 0110 ▞
    "\xE2\x96\x9B", // 0111 ▛
    "\xE2\x96\x97", // 1000 ▗
    "\xE2\x96\x9A", // 1001 ▚
    "\xE2\x96\x90", // 1010 ▐
    "\xE2\x96\x9C", // 1011 ▜
    "\xE2\x96\x84", // 1100 ▄
    "\xE2\x96\x99", // 1101 ▙
    "\xE2\x96\x9F", // 1110 ▟
    "\xE2\x96\x88"  // 1111 █
};

struct QuadResult {
    int mask;
    uint8_t fg_r, fg_g, fg_b;
    uint8_t bg_r, bg_g, bg_b;
};

// Exact optimal 2-means solver for a 2x2 RGB pixel block (checks all 8 unique partitions)
inline QuadResult solve_quad_cell(const Color p[4]) {
    int best_err = std::numeric_limits<int>::max();
    QuadResult best{0, 0, 0, 0, 0, 0, 0};

    for (int mask = 0; mask < 8; ++mask) {
        int fr = 0, fg = 0, fb = 0, fc = 0;
        int br = 0, bg = 0, bb = 0, bc = 0;
        for (int i = 0; i < 4; ++i) {
            if (mask & (1 << i)) {
                fr += p[i].r; fg += p[i].g; fb += p[i].b; ++fc;
            } else {
                br += p[i].r; bg += p[i].g; bb += p[i].b; ++bc;
            }
        }
        uint8_t afr = fc ? static_cast<uint8_t>(fr / fc) : 0;
        uint8_t afg = fc ? static_cast<uint8_t>(fg / fc) : 0;
        uint8_t afb = fc ? static_cast<uint8_t>(fb / fc) : 0;
        uint8_t abr = bc ? static_cast<uint8_t>(br / bc) : 0;
        uint8_t abg = bc ? static_cast<uint8_t>(bg / bc) : 0;
        uint8_t abb = bc ? static_cast<uint8_t>(bb / bc) : 0;

        int err = 0;
        for (int i = 0; i < 4; ++i) {
            int dr = (mask & (1 << i)) ? (p[i].r - afr) : (p[i].r - abr);
            int dg = (mask & (1 << i)) ? (p[i].g - afg) : (p[i].g - abg);
            int db = (mask & (1 << i)) ? (p[i].b - afb) : (p[i].b - abb);
            err += dr * dr + dg * dg + db * db;
        }
        if (err < best_err) {
            best_err = err;
            best = {mask, afr, afg, afb, abr, abg, abb};
            if (err == 0) break;
        }
    }
    return best;
}

} // namespace

std::string DisplayBackend::build_clear_sequence() {
    return "\x1b[?2026h\x1b_Ga=d,d=a,q=2;\x1b\\\x1b[0m\x1b[2J\x1b[H\x1b[?2026l";
}

void DisplayBackend::base64_encode(const uint8_t* data, size_t len, std::string& out) {
    static const char kTbl[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    out.clear();
    out.reserve(((len + 2) / 3) * 4);

    size_t i = 0;
    while (i + 2 < len) {
        uint32_t v = (static_cast<uint32_t>(data[i]) << 16) |
                     (static_cast<uint32_t>(data[i + 1]) << 8) |
                     static_cast<uint32_t>(data[i + 2]);
        out.push_back(kTbl[(v >> 18) & 63]);
        out.push_back(kTbl[(v >> 12) & 63]);
        out.push_back(kTbl[(v >> 6) & 63]);
        out.push_back(kTbl[v & 63]);
        i += 3;
    }
    if (i < len) {
        uint32_t v = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) v |= static_cast<uint32_t>(data[i + 1]) << 8;
        out.push_back(kTbl[(v >> 18) & 63]);
        out.push_back(kTbl[(v >> 12) & 63]);
        out.push_back((i + 1 < len) ? kTbl[(v >> 6) & 63] : '=');
        out.push_back('=');
    }
}

std::string DisplayBackend::encode_kitty_frame(const Framebuffer& fb, const TermSize& term) {
    const uint8_t* payload_ptr = fb.rgb.data();
    size_t payload_len = fb.rgb.size();
    bool compressed = false;

    if (use_zlib_ && !fb.rgb.empty()) {
        uLongf bound = compressBound(static_cast<uLong>(fb.rgb.size()));
        zlib_buf_.resize(bound);
        uLongf dest_len = bound;
        if (compress2(zlib_buf_.data(), &dest_len, fb.rgb.data(),
                      static_cast<uLong>(fb.rgb.size()), Z_BEST_SPEED) == Z_OK &&
            dest_len < fb.rgb.size()) {
            payload_ptr = zlib_buf_.data();
            payload_len = static_cast<size_t>(dest_len);
            compressed = true;
        }
    }

    base64_encode(payload_ptr, payload_len, b64_buf_);

    // Compute aspect-preserving placement cell rectangle inside terminal
    float cell_w = (term.xpixel > 0 && term.cols > 0)
        ? static_cast<float>(term.xpixel) / static_cast<float>(term.cols) : 9.0f;
    float cell_h = (term.ypixel > 0 && term.rows > 0)
        ? static_cast<float>(term.ypixel) / static_cast<float>(term.rows) : 18.0f;
    float term_pw = term.cols * cell_w;
    float term_ph = term.rows * cell_h;
    float fb_aspect = static_cast<float>(fb.width) / static_cast<float>(std::max(1, fb.height));

    int place_cols = term.cols;
    int place_rows = term.rows;
    if (term_pw / std::max(1.0f, term_ph) > fb_aspect) {
        // Terminal is wider than framebuffer: fit height
        place_rows = term.rows;
        place_cols = std::clamp(static_cast<int>((term_ph * fb_aspect) / cell_w + 0.5f),
                                1, term.cols);
    } else {
        // Terminal is taller than framebuffer: fit width
        place_cols = term.cols;
        place_rows = std::clamp(static_cast<int>((term_pw / fb_aspect) / cell_h + 0.5f),
                                1, term.rows);
    }
    int top_row = std::max(1, (term.rows - place_rows) / 2 + 1);
    int left_col = std::max(1, (term.cols - place_cols) / 2 + 1);

    std::string out;
    out.reserve(b64_buf_.size() + 512);
    out.append("\x1b[?2026h");
    append_move(out, top_row, left_col);

    constexpr size_t kChunk = 4096;
    size_t total = b64_buf_.size();
    size_t offset = 0;
    bool first = true;

    while (offset < total || first) {
        size_t take = std::min(kChunk, total - offset);
        bool more = (offset + take < total);

        out.append("\x1b_G");
        if (first) {
            out.append("a=T,f=24,s=");
            append_int(out, fb.width);
            out.append(",v=");
            append_int(out, fb.height);
            out.append(",i=1,p=1,c=");
            append_int(out, place_cols);
            out.append(",r=");
            append_int(out, place_rows);
            out.append(",C=1,q=2");
            if (compressed) out.append(",o=z");
            if (more) out.append(",m=1");
            first = false;
        } else {
            out.append(more ? "m=1" : "m=0");
        }
        out.push_back(';');
        out.append(b64_buf_.data() + offset, take);
        out.append("\x1b\\");
        offset += take;
    }

    out.append("\x1b[?2026l");
    return out;
}

std::string DisplayBackend::encode_ansi_half_frame(const Framebuffer& fb, const TermSize& term,
                                                   const GameState& game) {
    int view_rows = std::min(std::max(1, term.rows - ansi_hud_rows()), fb.height / 2);
    int cols = std::min(term.cols, fb.width);

    std::string out;
    out.reserve(static_cast<size_t>(cols) * static_cast<size_t>(view_rows) * 16 + 2048);
    out.append("\x1b[?2026h");

    for (int r = 0; r < view_rows; ++r) {
        append_move(out, r + 1, 1);
        int py_top = r * 2;
        int py_bot = py_top + 1;

        int prev_fr = -1, prev_fg = -1, prev_fb = -1;
        int prev_br = -1, prev_bg = -1, prev_bb = -1;

        for (int c = 0; c < cols; ++c) {
            Color top = fb.get_pixel(c, py_top);
            Color bot = fb.get_pixel(c, py_bot);

            if (top.r == bot.r && top.g == bot.g && top.b == bot.b) {
                if (top.r != prev_br || top.g != prev_bg || top.b != prev_bb) {
                    append_bg(out, top.r, top.g, top.b);
                    prev_br = top.r; prev_bg = top.g; prev_bb = top.b;
                }
                out.push_back(' ');
            } else {
                if (top.r != prev_fr || top.g != prev_fg || top.b != prev_fb) {
                    append_fg(out, top.r, top.g, top.b);
                    prev_fr = top.r; prev_fg = top.g; prev_fb = top.b;
                }
                if (bot.r != prev_br || bot.g != prev_bg || bot.b != prev_bb) {
                    append_bg(out, bot.r, bot.g, bot.b);
                    prev_br = bot.r; prev_bg = bot.g; prev_bb = bot.b;
                }
                out.append("\xE2\x96\x80"); // ▀
            }
        }
        out.append("\x1b[0m");
    }

    append_ansi_hud_and_overlays(out, term, game);
    out.append("\x1b[?2026l");
    return out;
}

std::string DisplayBackend::encode_ansi_quad_frame(const Framebuffer& fb, const TermSize& term,
                                                   const GameState& game) {
    int view_rows = std::min(std::max(1, term.rows - ansi_hud_rows()), fb.height / 2);
    int cols = std::min(term.cols, fb.width / 2);

    std::string out;
    out.reserve(static_cast<size_t>(cols) * static_cast<size_t>(view_rows) * 18 + 2048);
    out.append("\x1b[?2026h");

    for (int r = 0; r < view_rows; ++r) {
        append_move(out, r + 1, 1);
        int py = r * 2;
        int prev_fr = -1, prev_fg = -1, prev_fb = -1;
        int prev_br = -1, prev_bg = -1, prev_bb = -1;

        for (int c = 0; c < cols; ++c) {
            int px = c * 2;
            Color block[4] = {
                fb.get_pixel(px, py),
                fb.get_pixel(px + 1, py),
                fb.get_pixel(px, py + 1),
                fb.get_pixel(px + 1, py + 1)
            };
            QuadResult q = solve_quad_cell(block);
            if (q.mask == 0) {
                if (q.bg_r != prev_br || q.bg_g != prev_bg || q.bg_b != prev_bb) {
                    append_bg(out, q.bg_r, q.bg_g, q.bg_b);
                    prev_br = q.bg_r; prev_bg = q.bg_g; prev_bb = q.bg_b;
                }
                out.push_back(' ');
            } else {
                if (q.fg_r != prev_fr || q.fg_g != prev_fg || q.fg_b != prev_fb) {
                    append_fg(out, q.fg_r, q.fg_g, q.fg_b);
                    prev_fr = q.fg_r; prev_fg = q.fg_g; prev_fb = q.fg_b;
                }
                if (q.bg_r != prev_br || q.bg_g != prev_bg || q.bg_b != prev_bb) {
                    append_bg(out, q.bg_r, q.bg_g, q.bg_b);
                    prev_br = q.bg_r; prev_bg = q.bg_g; prev_bb = q.bg_b;
                }
                out.append(kQuadGlyphs[q.mask]);
            }
        }
        out.append("\x1b[0m");
    }

    append_ansi_hud_and_overlays(out, term, game);
    out.append("\x1b[?2026l");
    return out;
}

void DisplayBackend::append_ansi_hud_and_overlays(std::string& out, const TermSize& term,
                                                  const GameState& game) {
    int hud_row1 = std::max(1, term.rows - 1);
    int hud_row2 = std::max(1, term.rows);

    // Top HUD message
    if (!game.hud_message.empty() && game.screen == GameScreen::Playing) {
        append_centered_line(out, 1, term.cols, " " + game.hud_message + " ",
                             "\x1b[1;38;2;255;228;115;48;2;42;16;16m");
    }

    // Bottom 2-row Doom Status Bar
    int ammo = game.player.current_ammo();
    char ammo_buf[16];
    if (ammo < 0) std::snprintf(ammo_buf, sizeof(ammo_buf), "INF");
    else std::snprintf(ammo_buf, sizeof(ammo_buf), "%3d", ammo);

    char line1[256];
    std::snprintf(line1, sizeof(line1),
                  " HP:%3d%% | ARM:%3d%% | AMMO:%s (%s) | KILLS:%d/%d | %s ",
                  game.player.health, game.player.armor, ammo_buf,
                  game.player.weapon_name(), game.kills, game.total_enemies,
                  game.level.code.c_str());

    char line2[256];
    std::snprintf(line2, sizeof(line2),
                  " KEYS:[%c%c%c] | MODE:%s (%dFPS) | [WASD]Move [Arrows]Turn [Space]Fire [E]Use [1-4]Gun [Tab]Map [V]Mode ",
                  game.player.has_blue_key ? 'B' : '-',
                  game.player.has_red_key ? 'R' : '-',
                  game.player.has_yellow_key ? 'Y' : '-',
                  render_mode_name(game.render_mode),
                  static_cast<int>(game.fps + 0.5f));

    auto write_bar_row = [&](int row, const char* txt, const char* style) {
        append_move(out, row, 1);
        out.append(style);
        std::string s(txt);
        if (static_cast<int>(s.size()) > term.cols) {
            s.resize(static_cast<size_t>(term.cols));
        } else {
            s.append(static_cast<size_t>(term.cols - static_cast<int>(s.size())), ' ');
        }
        out.append(s);
        out.append("\x1b[0m");
    };

    const char* hp_bar_style = (game.player.health <= 30)
        ? "\x1b[1;38;2;255;110;100;48;2;46;20;20m"
        : "\x1b[1;38;2;245;215;105;48;2;36;38;44m";
    write_bar_row(hud_row1, line1, hp_bar_style);
    write_bar_row(hud_row2, line2, "\x1b[38;2;185;195;210;48;2;24;26;30m");

    // Screen overlays for Title / Paused / Dead / Intermission / Victory
    int mid = std::max(3, (term.rows - 2) / 2);
    if (game.screen == GameScreen::Title) {
        append_centered_line(out, mid - 5, term.cols,
                             "  ==========================================  ",
                             "\x1b[1;38;2;220;55;35;48;2;18;12;14m");
        append_centered_line(out, mid - 4, term.cols,
                             "                  DOOMTERM                    ",
                             "\x1b[1;38;2;255;68;40;48;2;18;12;14m");
        append_centered_line(out, mid - 3, term.cols,
                             "     Terminal FPS (Kitty Graphics + ANSI)     ",
                             "\x1b[1;38;2;245;200;75;48;2;18;12;14m");
        append_centered_line(out, mid - 2, term.cols,
                             "  ==========================================  ",
                             "\x1b[1;38;2;220;55;35;48;2;18;12;14m");
        append_centered_line(out, mid - 1, term.cols,
                             "  WASD: Move/Strafe    Arrows: Turn           ",
                             "\x1b[38;2;225;228;235;48;2;18;12;14m");
        append_centered_line(out, mid + 0, term.cols,
                             "  Space/Click: Fire    E: Open Door / Exit    ",
                             "\x1b[38;2;225;228;235;48;2;18;12;14m");
        append_centered_line(out, mid + 1, term.cols,
                             "  1-4: Weapons  Tab: Map  V: Switch Renderer  ",
                             "\x1b[38;2;225;228;235;48;2;18;12;14m");
        append_centered_line(out, mid + 2, term.cols,
                             "  Shift: Sprint   P: Pause   Esc/Q: Quit      ",
                             "\x1b[38;2;225;228;235;48;2;18;12;14m");
        append_centered_line(out, mid + 4, term.cols,
                             "       >>> PRESS ENTER OR SPACE TO PLAY <<<   ",
                             "\x1b[1;38;2;255;240;95;48;2;90;24;20m");
    } else if (game.screen == GameScreen::Paused) {
        append_centered_line(out, mid - 1, term.cols, "          PAUSED          ",
                             "\x1b[1;38;2;255;215;65;48;2;24;24;30m");
        append_centered_line(out, mid + 0, term.cols, " ENTER/P: Resume  V: Mode ",
                             "\x1b[38;2;220;225;232;48;2;24;24;30m");
        append_centered_line(out, mid + 1, term.cols, "     ESC / Q: Quit        ",
                             "\x1b[38;2;220;225;232;48;2;24;24;30m");
    } else if (game.screen == GameScreen::Dead) {
        append_centered_line(out, mid - 1, term.cols, "        YOU DIED!        ",
                             "\x1b[1;38;2;255;70;70;48;2;60;10;10m");
        append_centered_line(out, mid + 1, term.cols, " PRESS ENTER TO RESTART  ",
                             "\x1b[1;38;2;255;235;160;48;2;30;14;14m");
    } else if (game.screen == GameScreen::Intermission) {
        int kp = game.total_enemies ? (game.kills * 100 / game.total_enemies) : 100;
        int ip = game.total_items ? (game.items_collected * 100 / game.total_items) : 100;
        int secs = static_cast<int>(game.level_time);
        char b1[96], b2[96], b3[96];
        std::snprintf(b1, sizeof(b1), "   %s FINISHED: %s   ",
                      game.level.code.c_str(), game.level.name.c_str());
        std::snprintf(b2, sizeof(b2), "  KILLS: %d/%d (%d%%)   ITEMS: %d/%d (%d%%)  ",
                      game.kills, game.total_enemies, kp,
                      game.items_collected, game.total_items, ip);
        std::snprintf(b3, sizeof(b3), "  TIME: %02d:%02d   PAR: %02d:%02d  ",
                      secs / 60, secs % 60, game.level.par_seconds / 60, game.level.par_seconds % 60);
        append_centered_line(out, mid - 2, term.cols, b1, "\x1b[1;38;2;255;90;55;48;2;20;18;24m");
        append_centered_line(out, mid + 0, term.cols, b2, "\x1b[38;2;235;238;242;48;2;20;18;24m");
        append_centered_line(out, mid + 1, term.cols, b3, "\x1b[38;2;130;225;255;48;2;20;18;24m");
        append_centered_line(out, mid + 3, term.cols, "   PRESS ENTER FOR NEXT LEVEL   ",
                             "\x1b[1;38;2;255;235;90;48;2;70;24;20m");
    } else if (game.screen == GameScreen::Victory) {
        append_centered_line(out, mid - 2, term.cols, "          VICTORY!          ",
                             "\x1b[1;38;2;255;215;60;48;2;24;16;18m");
        append_centered_line(out, mid + 0, term.cols, " HELLS GATE HAS BEEN SEALED ",
                             "\x1b[38;2;235;238;242;48;2;24;16;18m");
        append_centered_line(out, mid + 2, term.cols, " ENTER: Play Again  Q: Quit ",
                             "\x1b[1;38;2;140;235;255;48;2;24;16;18m");
    }
}

} // namespace doom
