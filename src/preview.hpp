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

#include <windows.h>

#include <obs.h>

namespace ofgs {

class OverlaySender;

// A child window that shows the picture being sent, on a checkerboard where it
// is transparent. Draws the finished texture of the sender, nothing is drawn
// twice.
class Preview {
public:
	Preview() = default;
	~Preview();

	Preview(const Preview &) = delete;
	Preview &operator=(const Preview &) = delete;

	// Without a preview the app still works, so a failure is only logged.
	void create(HWND parent);
	HWND hwnd() const { return hwnd_; }

	// nullptr for nothing. Must be called before a shown sender goes away.
	void show(const OverlaySender *sender);

	// Costs no GPU time while not active.
	void set_active(bool active);

private:
	static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
	static void on_draw(void *param, uint32_t cx, uint32_t cy);
	void draw(uint32_t cx, uint32_t cy);
	void draw_background(uint32_t cx, uint32_t cy);

	HWND hwnd_ = nullptr;
	obs_display_t *display_ = nullptr;
	gs_texture_t *checkerboard_ = nullptr;
	const OverlaySender *sender_ = nullptr;
};

} // namespace ofgs
