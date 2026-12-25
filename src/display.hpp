#pragma once

#include "game.hpp"
#include "terminal.hpp"
#include "types.hpp"
#include <string>
#include <vector>

namespace doom {

class DisplayBackend {
public:
    void set_use_zlib(bool v) { use_zlib_ = v; }
    bool use_zlib() const { return use_zlib_; }

    // Clear terminal and delete Kitty images (call on resize or mode change)
    std::string build_clear_sequence();

    // Encode a Kitty Graphics Protocol frame (24-bit RGB, optional zlib o=z)
    std::string encode_kitty_frame(const Framebuffer& fb, const TermSize& term);

    // Encode an ANSI Half-Block TrueColor frame + native text Doom HUD & overlays
    std::string encode_ansi_half_frame(const Framebuffer& fb, const TermSize& term,
                                       const GameState& game);

    // Encode an ANSI 2x2 Quadrant-Block TrueColor frame + native text Doom HUD & overlays
    std::string encode_ansi_quad_frame(const Framebuffer& fb, const TermSize& term,
                                       const GameState& game);

    static int ansi_hud_rows() { return 2; }

private:
    bool use_zlib_ = true;
    std::vector<uint8_t> zlib_buf_;
    std::string b64_buf_;

    void base64_encode(const uint8_t* data, size_t len, std::string& out);
    void append_ansi_hud_and_overlays(std::string& out, const TermSize& term,
                                      const GameState& game);
};

} // namespace doom
