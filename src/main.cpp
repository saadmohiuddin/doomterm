#include "display.hpp"
#include "game.hpp"
#include "renderer3d.hpp"
#include "terminal.hpp"
#include "textures.hpp"
#include "types.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>

namespace {

struct Config {
    doom::RenderMode renderer = doom::RenderMode::Auto;
    int kitty_w = 384;
    int kitty_h = 240;
    int target_fps = 60;
    int start_level = 0;
    bool use_zlib = true;
    bool enable_mouse = true;
    bool benchmark = false;
};

void print_help(const char* prog) {
    std::printf(
        "DOOMTERM - Terminal First-Person Shooter (Kitty Graphics + ANSI Block Modes)\n"
        "\n"
        "Usage: %s [options]\n"
        "\n"
        "Options:\n"
        "  -r, --renderer <mode>  Renderer: auto (default), kitty, ansi, quad\n"
        "  --width <px>           Kitty framebuffer width  (default: 384)\n"
        "  --height <px>          Kitty framebuffer height (default: 240)\n"
        "  --fps <n>              Target FPS (default: 60)\n"
        "  --level <1-3>          Starting level (1=E1M1, 2=E1M2, 3=E1M3)\n"
        "  --no-zlib              Disable zlib compression for Kitty protocol\n"
        "  --no-mouse             Disable SGR mouse click/drag input\n"
        "  --benchmark            Run headless render+encode benchmark and exit\n"
        "  -h, --help             Show this help message\n"
        "\n"
        "Controls:\n"
        "  W/A/S/D or Up/Down     Move and strafe\n"
        "  Left/Right or J/L      Turn camera\n"
        "  Shift                  Sprint\n"
        "  Space / Ctrl / Click   Fire weapon\n"
        "  E / F                  Open doors, secret walls, and exit switch\n"
        "  1 / 2 / 3 / 4 or [/]   Select weapon (Chainsaw, Pistol, Shotgun, Plasma)\n"
        "  Tab / M                Toggle automap\n"
        "  V                      Cycle renderer live (KITTY -> ANSI-HALF -> ANSI-QUAD)\n"
        "  P / Esc / Q            Pause / Quit\n",
        prog);
}

bool parse_renderer(const std::string& val, doom::RenderMode& out) {
    if (val == "auto") { out = doom::RenderMode::Auto; return true; }
    if (val == "kitty") { out = doom::RenderMode::Kitty; return true; }
    if (val == "ansi" || val == "half" || val == "ansi-half") {
        out = doom::RenderMode::AnsiHalf;
        return true;
    }
    if (val == "quad" || val == "ansi-quad") {
        out = doom::RenderMode::AnsiQuad;
        return true;
    }
    return false;
}

int run_benchmark(const Config& cfg) {
    using clock = std::chrono::steady_clock;
    doom::AssetBank assets;
    assets.generate_all();

    doom::GameState game;
    game.start_new_game(cfg.start_level);

    doom::Renderer3D renderer;
    doom::DisplayBackend display;
    display.set_use_zlib(cfg.use_zlib);

    doom::TermSize term{120, 40, 120 * 9, 40 * 18};
    constexpr int kFrames = 120;

    auto bench_mode = [&](doom::RenderMode mode, const char* label) {
        game.render_mode = mode;
        doom::Framebuffer fb;
        size_t total_bytes = 0;

        auto t0 = clock::now();
        for (int i = 0; i < kFrames; ++i) {
            game.player.angle += 0.03f;
            game.world_time += 1.0f / 60.0f;
            std::string frame;
            if (mode == doom::RenderMode::Kitty) {
                fb.resize(cfg.kitty_w, cfg.kitty_h);
                renderer.render(fb, game, assets, true);
                frame = display.encode_kitty_frame(fb, term);
            } else if (mode == doom::RenderMode::AnsiHalf) {
                int vr = std::max(1, term.rows - doom::DisplayBackend::ansi_hud_rows());
                fb.resize(term.cols, vr * 2);
                renderer.render(fb, game, assets, false);
                frame = display.encode_ansi_half_frame(fb, term, game);
            } else {
                int vr = std::max(1, term.rows - doom::DisplayBackend::ansi_hud_rows());
                fb.resize(term.cols * 2, vr * 2);
                renderer.render(fb, game, assets, false);
                frame = display.encode_ansi_quad_frame(fb, term, game);
            }
            total_bytes += frame.size();
        }
        auto t1 = clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        double avg_ms = ms / kFrames;
        double avg_kb = static_cast<double>(total_bytes) / (kFrames * 1024.0);
        std::printf("%-12s | %dx%d px | avg %.2f ms/frame (%.0f max FPS) | avg %.1f KB/frame\n",
                    label, fb.width, fb.height, avg_ms, 1000.0 / std::max(0.01, avg_ms), avg_kb);
    };

    std::printf("DOOMTERM Headless Benchmark (%d frames each, term %dx%d, zlib=%s)\n",
                kFrames, term.cols, term.rows, cfg.use_zlib ? "on" : "off");
    bench_mode(doom::RenderMode::Kitty, "KITTY");
    bench_mode(doom::RenderMode::AnsiHalf, "ANSI-HALF");
    bench_mode(doom::RenderMode::AnsiQuad, "ANSI-QUAD");
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    Config cfg;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next_val = [&](const std::string& flag) -> std::string {
            auto eq = arg.find('=');
            if (eq != std::string::npos) return arg.substr(eq + 1);
            if (i + 1 < argc) return argv[++i];
            std::fprintf(stderr, "Missing value for %s\n", flag.c_str());
            std::exit(1);
        };

        if (arg == "-h" || arg == "--help") {
            print_help(argv[0]);
            return 0;
        } else if (arg == "-r" || arg == "--renderer" || arg.rfind("--renderer=", 0) == 0) {
            std::string v = next_val("--renderer");
            if (!parse_renderer(v, cfg.renderer)) {
                std::fprintf(stderr, "Unknown renderer '%s' (use auto, kitty, ansi, quad)\n", v.c_str());
                return 1;
            }
        } else if (arg == "--width" || arg.rfind("--width=", 0) == 0) {
            cfg.kitty_w = std::clamp(std::atoi(next_val("--width").c_str()), 160, 1280);
        } else if (arg == "--height" || arg.rfind("--height=", 0) == 0) {
            cfg.kitty_h = std::clamp(std::atoi(next_val("--height").c_str()), 100, 800);
        } else if (arg == "--fps" || arg.rfind("--fps=", 0) == 0) {
            cfg.target_fps = std::clamp(std::atoi(next_val("--fps").c_str()), 15, 120);
        } else if (arg == "--level" || arg.rfind("--level=", 0) == 0) {
            cfg.start_level = std::clamp(std::atoi(next_val("--level").c_str()) - 1, 0,
                                         doom::get_level_count() - 1);
        } else if (arg == "--no-zlib") {
            cfg.use_zlib = false;
        } else if (arg == "--no-mouse") {
            cfg.enable_mouse = false;
        } else if (arg == "--benchmark") {
            cfg.benchmark = true;
        } else {
            std::fprintf(stderr, "Unknown argument: %s (try --help)\n", arg.c_str());
            return 1;
        }
    }

    if (cfg.benchmark) {
        return run_benchmark(cfg);
    }

    doom::AssetBank assets;
    assets.generate_all();

    doom::Terminal term;
    if (!term.init(cfg.enable_mouse)) {
        std::fprintf(stderr, "doomterm requires an interactive TTY terminal. Use --benchmark for headless mode.\n");
        return 1;
    }

    doom::TermCapabilities caps = term.probe_capabilities();
    if (caps.supports_kitty_keyboard) {
        term.enable_kitty_keyboard();
    }

    doom::RenderMode active_mode = cfg.renderer;
    if (active_mode == doom::RenderMode::Auto) {
        active_mode = caps.supports_kitty_graphics ? doom::RenderMode::Kitty
                                                   : doom::RenderMode::AnsiHalf;
    }

    doom::GameState game;
    game.load_map(cfg.start_level, false);
    game.screen = doom::GameScreen::Title;
    game.render_mode = active_mode;
    game.kitty_keyboard_active = caps.supports_kitty_keyboard;

    doom::Renderer3D renderer;
    doom::DisplayBackend display;
    display.set_use_zlib(cfg.use_zlib);

    doom::Framebuffer fb;
    doom::TermSize tsize = term.query_size();
    doom::InputState input;

    using clock = std::chrono::steady_clock;
    const auto frame_dur = std::chrono::microseconds(1000000 / cfg.target_fps);
    auto last_time = clock::now();
    float fps_smooth = static_cast<float>(cfg.target_fps);

    bool running = true;
    while (running && !term.should_exit()) {
        auto frame_start = clock::now();
        float dt = std::chrono::duration<float>(frame_start - last_time).count();
        last_time = frame_start;
        if (dt > 0.0001f) {
            fps_smooth = fps_smooth * 0.90f + (1.0f / dt) * 0.10f;
        }
        game.fps = fps_smooth;

        if (term.consume_resized()) {
            tsize = term.query_size();
            doom::Terminal::write_str(display.build_clear_sequence());
        }

        term.poll_input(input, dt, game.screen == doom::GameScreen::Playing);
        if (input.quit) {
            running = false;
            break;
        }

        if (input.renderer_cycle) {
            if (active_mode == doom::RenderMode::Kitty) active_mode = doom::RenderMode::AnsiHalf;
            else if (active_mode == doom::RenderMode::AnsiHalf) active_mode = doom::RenderMode::AnsiQuad;
            else active_mode = doom::RenderMode::Kitty;
            game.render_mode = active_mode;
            game.set_message(std::string("RENDERER: ") + doom::render_mode_name(active_mode), 2.0f);
            doom::Terminal::write_str(display.build_clear_sequence());
        }

        game.update(input, dt);

        std::string frame_out;
        if (active_mode == doom::RenderMode::Kitty) {
            fb.resize(cfg.kitty_w, cfg.kitty_h);
            renderer.render(fb, game, assets, true);
            frame_out = display.encode_kitty_frame(fb, tsize);
        } else if (active_mode == doom::RenderMode::AnsiHalf) {
            int vr = std::max(1, tsize.rows - doom::DisplayBackend::ansi_hud_rows());
            fb.resize(tsize.cols, vr * 2);
            renderer.render(fb, game, assets, false);
            frame_out = display.encode_ansi_half_frame(fb, tsize, game);
        } else {
            int vr = std::max(1, tsize.rows - doom::DisplayBackend::ansi_hud_rows());
            fb.resize(tsize.cols * 2, vr * 2);
            renderer.render(fb, game, assets, false);
            frame_out = display.encode_ansi_quad_frame(fb, tsize, game);
        }

        doom::Terminal::write_str(frame_out);

        auto next_tick = frame_start + frame_dur;
        if (clock::now() < next_tick) {
            std::this_thread::sleep_until(next_tick);
        }
    }

    term.shutdown();
    return 0;
}
