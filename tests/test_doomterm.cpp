#include "display.hpp"
#include "game.hpp"
#include "renderer3d.hpp"
#include "textures.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <zlib.h>

namespace {

std::vector<uint8_t> base64_decode(const std::string& in) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<uint8_t> out;
    int buf = 0, bits = -8;
    for (char c : in) {
        if (c == '=') break;
        int v = val(c);
        if (v < 0) continue;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<uint8_t>((buf >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

void test_kitty_protocol_roundtrip(const doom::AssetBank& assets) {
    doom::GameState game;
    game.start_new_game(0);
    doom::Renderer3D renderer;
    doom::Framebuffer fb;
    fb.resize(320, 200);
    renderer.render(fb, game, assets, true);

    doom::DisplayBackend display;
    doom::TermSize term{100, 35, 900, 630};

    // 1. Zlib compressed Kitty frame
    display.set_use_zlib(true);
    std::string pkt = display.encode_kitty_frame(fb, term);
    assert(pkt.rfind("\x1b[?2026h", 0) == 0);
    assert(pkt.find("\x1b[?2026l") == pkt.size() - 8);
    assert(pkt.find("a=T,f=24,s=320,v=200,i=1,p=1") != std::string::npos);
    assert(pkt.find("o=z") != std::string::npos);

    // Reassemble all Kitty APC chunks and verify zlib decompression recovers EXACT fb.rgb!
    std::string joined_b64;
    size_t pos = 0;
    int chunks = 0;
    while ((pos = pkt.find("\x1b_G", pos)) != std::string::npos) {
        size_t semi = pkt.find(';', pos);
        size_t end = pkt.find("\x1b\\", semi);
        assert(semi != std::string::npos && end != std::string::npos);
        joined_b64.append(pkt.substr(semi + 1, end - (semi + 1)));
        pos = end + 2;
        ++chunks;
    }
    assert(chunks >= 1);
    auto compressed = base64_decode(joined_b64);
    std::vector<uint8_t> recovered(fb.rgb.size());
    uLongf dest_len = static_cast<uLongf>(recovered.size());
    int zrc = uncompress(recovered.data(), &dest_len, compressed.data(),
                         static_cast<uLong>(compressed.size()));
    assert(zrc == Z_OK);
    assert(dest_len == fb.rgb.size());
    assert(recovered == fb.rgb);

    // 2. Uncompressed Kitty frame
    display.set_use_zlib(false);
    std::string raw_pkt = display.encode_kitty_frame(fb, term);
    assert(raw_pkt.find("o=z") == std::string::npos);
    assert(raw_pkt.find("a=T,f=24,s=320,v=200") != std::string::npos);
    std::printf("[PASS] Kitty Graphics Protocol chunking + zlib + base64 roundtrip (%d chunks)\n", chunks);
}

void test_ansi_backends(const doom::AssetBank& assets) {
    doom::GameState game;
    game.start_new_game(1); // E1M2
    doom::Renderer3D renderer;
    doom::DisplayBackend display;
    doom::TermSize term{100, 32, 900, 576};

    // Half-block ANSI
    doom::Framebuffer fb;
    fb.resize(term.cols, (term.rows - 2) * 2);
    renderer.render(fb, game, assets, false);
    std::string half = display.encode_ansi_half_frame(fb, term, game);
    assert(half.rfind("\x1b[?2026h", 0) == 0);
    assert(half.find("\xE2\x96\x80") != std::string::npos); // ▀ present
    assert(half.find("\x1b[38;2;") != std::string::npos);
    assert(half.find("E1M2") != std::string::npos);
    assert(half.find("\x1b[?2026l") == half.size() - 8);

    // Quadrant-block ANSI
    fb.resize(term.cols * 2, (term.rows - 2) * 2);
    renderer.render(fb, game, assets, false);
    std::string quad = display.encode_ansi_quad_frame(fb, term, game);
    assert(quad.rfind("\x1b[?2026h", 0) == 0);
    assert(quad.find("\x1b[38;2;") != std::string::npos);
    assert(quad.find("E1M2") != std::string::npos);
    assert(quad.find("\x1b[?2026l") == quad.size() - 8);

    std::printf("[PASS] ANSI Half-Block (%zu bytes) & ANSI Quadrant-Block (%zu bytes)\n",
                half.size(), quad.size());
}

void test_gameplay_and_maps() {
    for (int lvl = 0; lvl < doom::get_level_count(); ++lvl) {
        doom::GameState game;
        game.start_new_game(lvl);
        assert(game.level.enemies.size() >= 15);
        assert(!game.level.pickups.empty());
        assert(!game.level.doors.empty());

        // Verify shooting straight ahead at spawn hits an enemy right away on E1M1 & E1M3
        if (lvl == 0 || lvl == 2) {
            doom::InputState fire_inp;
            fire_inp.fire_pressed = true;
            fire_inp.fire = true;
            game.update(fire_inp, 1.0f / 60.0f);
            assert(game.player.hitmarker_timer > 0.0f);
        }

        // Move, turn, shoot, toggle automap across 60 simulated frames
        doom::InputState inp;
        inp.forward = true;
        inp.turn_right = true;
        for (int i = 0; i < 60; ++i) {
            inp.fire_pressed = (i == 10 || i == 30);
            inp.use_pressed = (i == 20);
            game.update(inp, 1.0f / 60.0f);
            assert(game.player.pos.x > 0.0f && game.player.pos.x < game.level.width);
            assert(game.player.pos.y > 0.0f && game.player.pos.y < game.level.height);
        }
    }
    std::printf("[PASS] Gameplay simulation, immediate spawn targets & all %d levels validated\n",
                doom::get_level_count());
}

} // namespace

int main() {
    doom::AssetBank assets;
    assets.generate_all();
    test_kitty_protocol_roundtrip(assets);
    test_ansi_backends(assets);
    test_gameplay_and_maps();
    std::printf("All tests passed!\n");
    return 0;
}
