/*
Overlay for Gamer (Streamlabs)
Copyright (C) 2026 Overlay for Gamer Contributors

SPDX-License-Identifier: GPL-2.0-or-later

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "overlay-renderer.hpp"

#include "obs-host.hpp"

namespace ofgs {

OverlayRenderer::~OverlayRenderer()
{
	gs_texrender_destroy(on_black_);
	gs_texrender_destroy(on_white_);
	gs_texrender_destroy(result_);
	gs_effect_destroy(effect_);
}

bool OverlayRenderer::create()
{
	char *error = nullptr;
	effect_ = gs_effect_create_from_file((app_dir() + "/data/recover-alpha.effect").c_str(), &error);
	if (!effect_) {
		blog(LOG_ERROR, "[overlay-for-gamer] effect error: %s", error ? error : "(file not found)");
	}
	bfree(error);
	if (!effect_) {
		return false;
	}
	param_black_ = gs_effect_get_param_by_name(effect_, "image");
	param_white_ = gs_effect_get_param_by_name(effect_, "on_white");
	on_black_ = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	on_white_ = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	// _UNORM: Spout receivers cannot open the typeless format of GS_BGRA.
	result_ = gs_texrender_create(GS_BGRA_UNORM, GS_ZS_NONE);
	return true;
}

gs_texture_t *OverlayRenderer::render(obs_source_t *source, uint32_t w, uint32_t h)
{
	if (!draw_source_on(on_black_, source, 0.0f, w, h) || !draw_source_on(on_white_, source, 1.0f, w, h) ||
	    !recover_alpha(w, h)) {
		return nullptr;
	}
	return gs_texrender_get_texture(result_);
}

bool OverlayRenderer::draw_source_on(gs_texrender_t *target, obs_source_t *source, float background, uint32_t w,
				     uint32_t h)
{
	gs_texrender_reset(target);
	if (!gs_texrender_begin(target, w, h)) {
		return false;
	}
	vec4 color;
	vec4_set(&color, background, background, background, 1.0f);
	gs_clear(GS_CLEAR_COLOR, &color, 0.0f, 0);
	gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);

	gs_blend_state_push();
	gs_reset_blend_state();
	obs_source_video_render(source);
	gs_blend_state_pop();

	gs_texrender_end(target);
	return true;
}

bool OverlayRenderer::recover_alpha(uint32_t w, uint32_t h)
{
	gs_texrender_reset(result_);
	if (!gs_texrender_begin(result_, w, h)) {
		return false;
	}
	gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);

	gs_blend_state_push();
	gs_enable_blending(false);
	gs_effect_set_texture(param_black_, gs_texrender_get_texture(on_black_));
	gs_effect_set_texture(param_white_, gs_texrender_get_texture(on_white_));
	while (gs_effect_loop(effect_, "Draw")) {
		gs_draw_sprite(nullptr, 0, w, h);
	}
	gs_blend_state_pop();

	gs_texrender_end(result_);
	return true;
}

} // namespace ofgs
