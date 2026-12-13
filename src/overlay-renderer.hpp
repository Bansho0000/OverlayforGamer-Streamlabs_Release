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

#pragma once

#include <obs.h>

namespace ofgs {

// Draws a source of the plugin into a texture with correct transparency.
// All functions must be called inside the graphics context.
class OverlayRenderer {
public:
	OverlayRenderer() = default;
	~OverlayRenderer();

	OverlayRenderer(const OverlayRenderer &) = delete;
	OverlayRenderer &operator=(const OverlayRenderer &) = delete;

	bool create();

	// Straight (non-premultiplied) alpha, BGRA. The texture stays valid until
	// the next call. Returns nullptr on failure.
	gs_texture_t *render(obs_source_t *source, uint32_t w, uint32_t h);

private:
	bool draw_source_on(gs_texrender_t *target, obs_source_t *source, float background, uint32_t w, uint32_t h);
	bool recover_alpha(uint32_t w, uint32_t h);

	gs_effect_t *effect_ = nullptr;
	gs_eparam_t *param_black_ = nullptr;
	gs_eparam_t *param_white_ = nullptr;
	gs_texrender_t *on_black_ = nullptr;
	gs_texrender_t *on_white_ = nullptr;
	gs_texrender_t *result_ = nullptr;
};

} // namespace ofgs
