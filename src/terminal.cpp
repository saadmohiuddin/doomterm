#include "terminal.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace doom {

namespace {

std::atomic<bool> g_resized{false};
std::atomic<bool> g_sig_exit{false};
Terminal* g_active_terminal = nullptr;

void handle_sigwinch(int) {
    g_resized.store(true);
}

void handle_sigexit(int) {
    g_sig_exit.store(true);
}

void emergency_cleanup() {
    if (g_active_terminal) {
        g_active_terminal->shutdown();
    }
}

// Synthetic key codes for non-ASCII keys
enum SpecialKey : int {
    KEY_UP    = 300,
    KEY_DOWN  = 301,
    KEY_RIGHT = 302,
    KEY_LEFT  = 303,
    KEY_LSHIFT = 304,
    KEY_RSHIFT = 305,
    KEY_LCTRL  = 306,
    KEY_RCTRL  = 307
};

int map_kitty_codepoint(int cp) {
    if (cp >= 'A' && cp <= 'Z') return cp + ('a' - 'A');
    if (cp == 57441) return KEY_LSHIFT;
    if (cp == 57447) return KEY_RSHIFT;
    if (cp == 57442) return KEY_LCTRL;
    if (cp == 57448) return KEY_RCTRL;
    return cp;
}

bool env_contains(const char* name, const char* substr) {
    const char* v = std::getenv(name);
    if (!v) return false;
    std::string s(v);
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s.find(substr) != std::string::npos;
}

} // namespace

Terminal::Terminal() = default;

Terminal::~Terminal() {
    shutdown();
}

void Terminal::write_all(const char* data, size_t len) {
    size_t written = 0;
    while (written < len) {
        ssize_t n = ::write(STDOUT_FILENO, data + written, len - written);
        if (n > 0) {
            written += static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd{STDOUT_FILENO, POLLOUT, 0};
            ::poll(&pfd, 1, 10);
        } else {
            break;
        }
    }
}

bool Terminal::init(bool enable_mouse) {
    if (active_) return true;
    if (!::isatty(STDIN_FILENO) || !::isatty(STDOUT_FILENO)) {
        return false;
    }

    if (::tcgetattr(STDIN_FILENO, &orig_termios_) != 0) {
        return false;
    }

    struct termios raw = orig_termios_;
    raw.c_iflag &= static_cast<tcflag_t>(~(BRKINT | ICRNL | INPCK | ISTRIP | IXON));
    raw.c_oflag &= static_cast<tcflag_t>(~(OPOST));
    raw.c_cflag |= static_cast<tcflag_t>(CS8);
    raw.c_lflag &= static_cast<tcflag_t>(~(ECHO | ICANON | IEXTEN | ISIG));
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;

    if (::tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) {
        return false;
    }

    active_ = true;
    mouse_enabled_ = enable_mouse;
    g_active_terminal = this;
    std::atexit(emergency_cleanup);

    std::signal(SIGWINCH, handle_sigwinch);
    std::signal(SIGINT, handle_sigexit);
    std::signal(SIGTERM, handle_sigexit);
    std::signal(SIGHUP, handle_sigexit);

    // Enter alternate screen, hide cursor, clear screen
    std::string init_seq = "\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H";
    if (mouse_enabled_) {
        // Button press/release + drag motion + SGR extended mouse coordinates
        init_seq += "\x1b[?1000h\x1b[?1002h\x1b[?1006h";
    }
    write_str(init_seq);
    return true;
}

void Terminal::shutdown() {
    if (!active_) return;
    active_ = false;
    if (g_active_terminal == this) g_active_terminal = nullptr;

    std::string end_seq;
    // Delete any Kitty graphics images
    end_seq += "\x1b_Ga=d,d=a,q=2;\x1b\\";
    if (kitty_kbd_enabled_) {
        end_seq += "\x1b[<u";
        kitty_kbd_enabled_ = false;
    }
    if (mouse_enabled_) {
        end_seq += "\x1b[?1006l\x1b[?1002l\x1b[?1000l";
        mouse_enabled_ = false;
    }
    // Reset attributes, show cursor, leave alternate screen
    end_seq += "\x1b[0m\x1b[?25h\x1b[?1049l";
    write_str(end_seq);

    ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios_);
}

TermCapabilities Terminal::probe_capabilities() {
    TermCapabilities caps;
    caps.is_tty = (::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO));
    caps.is_ghostty = env_contains("TERM_PROGRAM", "ghostty") ||
                      (std::getenv("GHOSTTY_RESOURCES_DIR") != nullptr) ||
                      env_contains("TERM", "ghostty");
    bool env_kitty = (std::getenv("KITTY_WINDOW_ID") != nullptr) ||
                     env_contains("TERM", "kitty") ||
                     env_contains("TERM_PROGRAM", "wezterm");

    if (!active_) {
        caps.supports_kitty_graphics = caps.is_ghostty || env_kitty;
        caps.supports_kitty_keyboard = caps.is_ghostty || env_kitty;
        return caps;
    }

    // Query: 1x1 Kitty graphics test + Kitty keyboard query + Primary DA1 sentinel
    const char* query = "\x1b_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA\x1b\\\x1b[?u\x1b[c";
    write_all(query, std::strlen(query));

    std::string reply;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(140);
    while (std::chrono::steady_clock::now() < deadline) {
        struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
        int r = ::poll(&pfd, 1, 20);
        if (r > 0 && (pfd.revents & POLLIN)) {
            char tmp[256];
            ssize_t n = ::read(STDIN_FILENO, tmp, sizeof(tmp));
            if (n > 0) {
                reply.append(tmp, static_cast<size_t>(n));
                // Stop once DA1 response terminator 'c' after "\x1b[?" arrives
                size_t da = reply.find("\x1b[?");
                if (da != std::string::npos && reply.find('c', da) != std::string::npos) {
                    break;
                }
            }
        }
    }

    if (reply.find("\x1b_Gi=31;OK") != std::string::npos) {
        caps.supports_kitty_graphics = true;
    }
    // Check for Kitty keyboard response: \x1b[?<digits>u
    for (size_t pos = 0; (pos = reply.find("\x1b[?", pos)) != std::string::npos; ++pos) {
        size_t i = pos + 3;
        while (i < reply.size() && std::isdigit(static_cast<unsigned char>(reply[i]))) ++i;
        if (i > pos + 3 && i < reply.size() && reply[i] == 'u') {
            caps.supports_kitty_keyboard = true;
            break;
        }
    }

    // Fallback to env hints if Ghostty/Kitty detected in env
    if (caps.is_ghostty || env_kitty) {
        if (!caps.supports_kitty_graphics && reply.empty()) {
            caps.supports_kitty_graphics = true;
        }
    }
    return caps;
}

void Terminal::enable_kitty_keyboard() {
    if (!active_ || kitty_kbd_enabled_) return;
    // Flags: 1 (disambiguate) | 2 (report press/repeat/release) | 8 (report all keys as escapes)
    const char* seq = "\x1b[>11u";
    write_all(seq, std::strlen(seq));
    kitty_kbd_enabled_ = true;
}

TermSize Terminal::query_size() {
    TermSize sz;
    struct winsize ws{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0) sz.cols = ws.ws_col;
        if (ws.ws_row > 0) sz.rows = ws.ws_row;
        sz.xpixel = ws.ws_xpixel;
        sz.ypixel = ws.ws_ypixel;
    }
    return sz;
}

bool Terminal::consume_resized() {
    return g_resized.exchange(false);
}

bool Terminal::should_exit() const {
    return g_sig_exit.load();
}

void Terminal::poll_input(InputState& state, float dt, bool in_playing_screen) {
    state.clear_triggers();
    if (g_sig_exit.load()) {
        state.quit = true;
        return;
    }

    // Drain all available bytes non-blocking
    char buf[512];
    while (true) {
        ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
        if (n > 0) {
            rx_buf_.append(buf, static_cast<size_t>(n));
        } else {
            break;
        }
    }

    process_buffer(state, in_playing_screen);
    apply_held_keys(state, dt);
}

void Terminal::process_buffer(InputState& state, bool in_playing_screen) {
    size_t i = 0;
    const size_t n = rx_buf_.size();

    while (i < n) {
        unsigned char ch = static_cast<unsigned char>(rx_buf_[i]);

        // Ignore unexpected APC sequences (e.g., stray Kitty graphics replies)
        if (ch == 0x1B && i + 1 < n && rx_buf_[i + 1] == '_') {
            size_t end = rx_buf_.find("\x1b\\", i + 2);
            if (end == std::string::npos) break; // wait for rest
            i = end + 2;
            continue;
        }

        // CSI sequences: \x1b[...
        if (ch == 0x1B && i + 1 < n && rx_buf_[i + 1] == '[') {
            size_t j = i + 2;
            while (j < n) {
                unsigned char c = static_cast<unsigned char>(rx_buf_[j]);
                if (c >= 0x40 && c <= 0x7E) break;
                ++j;
            }
            if (j >= n) {
                // Incomplete sequence — keep tail for next poll unless huge
                if (n - i < 48) break;
                ++i;
                continue;
            }

            char final_ch = rx_buf_[j];
            std::string body = rx_buf_.substr(i + 2, j - (i + 2));
            i = j + 1;

            // SGR Mouse: \x1b[<btn;col;rowM or m
            if (!body.empty() && body[0] == '<' && (final_ch == 'M' || final_ch == 'm')) {
                int btn = 0, col = 0, row = 0;
                if (std::sscanf(body.c_str() + 1, "%d;%d;%d", &btn, &col, &row) == 3) {
                    bool is_motion = (btn & 32) != 0;
                    int base_btn = btn & 3;
                    if (!is_motion && base_btn == 0) {
                        if (final_ch == 'M') {
                            mouse_down_ = true;
                            state.fire_pressed = true;
                            last_mouse_col_ = col;
                        } else {
                            mouse_down_ = false;
                            last_mouse_col_ = -1;
                        }
                    } else if (is_motion) {
                        if (last_mouse_col_ >= 0) {
                            int dc = col - last_mouse_col_;
                            state.mouse_turn += static_cast<float>(dc) * 0.055f;
                        }
                        last_mouse_col_ = col;
                    }
                }
                continue;
            }

            // Parse optional Kitty parameters: p1[:sub];mods[:event]
            int p1 = 0;
            int mods = 1;
            int ev = 1; // 1=press, 2=repeat, 3=release
            bool has_p1 = false;
            {
                size_t semi = body.find(';');
                std::string part1 = (semi == std::string::npos) ? body : body.substr(0, semi);
                std::string part2 = (semi == std::string::npos) ? "" : body.substr(semi + 1);
                if (!part1.empty()) {
                    size_t col_pos = part1.find(':');
                    std::string first_num = (col_pos == std::string::npos) ? part1 : part1.substr(0, col_pos);
                    if (!first_num.empty() && std::isdigit(static_cast<unsigned char>(first_num[0]))) {
                        p1 = std::atoi(first_num.c_str());
                        has_p1 = true;
                    }
                }
                if (!part2.empty()) {
                    size_t col_pos = part2.find(':');
                    if (col_pos == std::string::npos) {
                        mods = std::atoi(part2.c_str());
                    } else {
                        mods = std::atoi(part2.substr(0, col_pos).c_str());
                        ev = std::atoi(part2.substr(col_pos + 1).c_str());
                    }
                }
            }

            if (final_ch == 'u' && has_p1) {
                int code = map_kitty_codepoint(p1);
                handle_key_event(code, mods, ev, state, in_playing_screen);
            } else if (final_ch == 'A') {
                handle_key_event(KEY_UP, mods, ev, state, in_playing_screen);
            } else if (final_ch == 'B') {
                handle_key_event(KEY_DOWN, mods, ev, state, in_playing_screen);
            } else if (final_ch == 'C') {
                handle_key_event(KEY_RIGHT, mods, ev, state, in_playing_screen);
            } else if (final_ch == 'D') {
                handle_key_event(KEY_LEFT, mods, ev, state, in_playing_screen);
            }
            continue;
        }

        // Lone Escape
        if (ch == 0x1B) {
            if (i + 1 == n) {
                handle_key_event(27, 1, 1, state, in_playing_screen);
                ++i;
            } else if (rx_buf_[i + 1] == 'O' && i + 2 < n) {
                // SS3 arrows
                char c2 = rx_buf_[i + 2];
                if (c2 == 'A') handle_key_event(KEY_UP, 1, 1, state, in_playing_screen);
                else if (c2 == 'B') handle_key_event(KEY_DOWN, 1, 1, state, in_playing_screen);
                else if (c2 == 'C') handle_key_event(KEY_RIGHT, 1, 1, state, in_playing_screen);
                else if (c2 == 'D') handle_key_event(KEY_LEFT, 1, 1, state, in_playing_screen);
                i += 3;
            } else {
                handle_key_event(27, 1, 1, state, in_playing_screen);
                ++i;
            }
            continue;
        }

        // Ctrl+C
        if (ch == 3) {
            state.quit = true;
            ++i;
            continue;
        }

        // Regular ASCII byte
        int lower = std::tolower(ch);
        int mods = (ch >= 'A' && ch <= 'Z') ? 2 : 1;
        handle_key_event(lower, mods, 1, state, in_playing_screen);
        ++i;
    }

    rx_buf_.erase(0, i);
}

void Terminal::handle_key_event(int code, int mods, int event_type,
                                InputState& state, bool in_playing_screen) {
    bool is_press = (event_type == 1);
    bool is_release = (event_type == 3);
    bool ctrl = ((mods - 1) & 4) != 0;
    bool shift = ((mods - 1) & 1) != 0;

    if (ctrl && code == 'c') {
        state.quit = true;
        return;
    }

    // Track continuous hold states
    if (kitty_kbd_enabled_) {
        if (code >= 0 && code < 512) {
            kitty_held_[code] = !is_release;
        }
        // Also update sprint from shift modifier on active presses
        if (!is_release && shift && (code == 'w' || code == 'a' || code == 's' || code == 'd')) {
            kitty_held_[KEY_LSHIFT] = true;
        }
    } else if (!is_release) {
        // Legacy mode: refresh short hold decay timer
        legacy_hold_[code] = 0.165f;
        if (shift) legacy_hold_[KEY_LSHIFT] = 0.165f;
    }

    // One-shot triggers fire only on initial press
    if (!is_press) return;

    switch (code) {
        case 'q':
            state.quit = true;
            break;
        case 27: // Escape
            if (in_playing_screen) state.pause_toggle = true;
            else state.quit = true;
            break;
        case 'p':
            state.pause_toggle = true;
            break;
        case 13: // Enter
        case 10:
            state.confirm = true;
            break;
        case ' ':
            state.fire_pressed = true;
            break;
        case 'e':
        case 'f':
            state.use_pressed = true;
            break;
        case 9: // Tab
        case 'm':
            state.map_toggle = true;
            break;
        case 'v':
            state.renderer_cycle = true;
            break;
        case '1': state.weapon_select = 0; break;
        case '2': state.weapon_select = 1; break;
        case '3': state.weapon_select = 2; break;
        case '4': state.weapon_select = 3; break;
        case '[': state.weapon_prev = true; break;
        case ']': state.weapon_next = true; break;
        default: break;
    }
}

void Terminal::apply_held_keys(InputState& state, float dt) {
    auto is_down = [&](int code) -> bool {
        if (kitty_kbd_enabled_) {
            return (code >= 0 && code < 512) ? kitty_held_[code] : false;
        }
        auto it = legacy_hold_.find(code);
        return it != legacy_hold_.end() && it->second > 0.0f;
    };

    if (!kitty_kbd_enabled_) {
        for (auto it = legacy_hold_.begin(); it != legacy_hold_.end(); ) {
            it->second -= dt;
            if (it->second <= 0.0f) it = legacy_hold_.erase(it);
            else ++it;
        }
    }

    state.forward      = is_down('w') || is_down(KEY_UP);
    state.backward     = is_down('s') || is_down(KEY_DOWN);
    state.strafe_left  = is_down('a');
    state.strafe_right = is_down('d');
    state.turn_left    = is_down(KEY_LEFT) || is_down('j') || is_down(',');
    state.turn_right   = is_down(KEY_RIGHT) || is_down('l') || is_down('.');
    state.fire         = is_down(' ') || is_down(KEY_LCTRL) || is_down(KEY_RCTRL) || mouse_down_;
    state.sprint       = is_down(KEY_LSHIFT) || is_down(KEY_RSHIFT);
}

} // namespace doom
