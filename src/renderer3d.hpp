#pragma once

#include "game.hpp"
#include "textures.hpp"
#include "types.hpp"
#include <vector>

namespace doom {

class Renderer3D {
public:
    void render(Framebuffer& fb, const GameState& game, const AssetBank& assets,
                bool draw_pixel_hud);

private:
    std::vector<float> zbuffer_;

    void render_world(Framebuffer& fb, int view_h, const GameState& game, const AssetBank& assets);
    void render_sprites(Framebuffer& fb, int view_h, float plane_len,
                        const GameState& game, const AssetBank& assets);
    void render_weapon(Framebuffer& fb, int view_h, const GameState& game, const AssetBank& assets);
    void render_automap(Framebuffer& fb, int view_h, const GameState& game);
    void render_pixel_hud(Framebuffer& fb, int view_h, const GameState& game, const AssetBank& assets);
    void render_pixel_overlays(Framebuffer& fb, int view_h, const GameState& game);
};

} // namespace doom
