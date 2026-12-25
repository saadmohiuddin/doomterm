#pragma once

#include "types.hpp"
#include <termios.h>
#include <unordered_map>

namespace doom {

struct TermSize {
    int cols = 80;
    int rows = 24;
    int xpixel = 0;
    int ypixel = 0;
};

struct TermCapabilities {
    bool supports_kitty_graphics = false;
    bool supports_kitty_keyboard = false;
    bool is_ghostty = false;
    bool is_tty = false;
};

class Terminal {
public:
    Terminal();
    ~Terminal();

    bool init(bool enable_mouse);
    void shutdown();

    TermCapabilities probe_capabilities();
    void enable_kitty_keyboard();
    TermSize query_size();
    bool consume_resized();
    bool should_exit() const;

    void poll_input(InputState& state, float dt, bool in_playing_screen);

    static void write_all(const char* data, size_t len);
    static void write_str(const std::string& s) { write_all(s.data(), s.size()); }

private:
    bool active_ = false;
    bool mouse_enabled_ = false;
    bool kitty_kbd_enabled_ = false;
    struct termios orig_termios_{};

    std::string rx_buf_;
    // Hold-decay timers for legacy (non-Kitty-keyboard) terminals
    std::unordered_map<int, float> legacy_hold_;
    bool kitty_held_[512]{};

    // Mouse state
    bool mouse_down_ = false;
    int last_mouse_col_ = -1;

    void process_buffer(InputState& state, bool in_playing_screen);
    void handle_key_event(int code, int mods, int event_type,
                          InputState& state, bool in_playing_screen);
    void apply_held_keys(InputState& state, float dt);
};

} // namespace doom
