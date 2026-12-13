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

#include "preview.hpp"

#include "overlay-sender.hpp"
#include "strings.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ofgs {

namespace {

constexpr const wchar_t *kClassName = L"OfgsPreview";

// Medium greys, the same in the light and dark theme: both light and dark
// skins have to be visible on them.
constexpr uint32_t kGreyA = 0xFF5B606C;
constexpr uint32_t kGreyB = 0xFF666C79;
constexpr uint32_t kCell = 10;
constexpr float kMargin = 12.0f;

} // namespace

Preview::~Preview()
{
	show(nullptr);
	obs_display_destroy(display_);
	if (checkerboard_) {
		obs_enter_graphics();
		gs_texture_destroy(checkerboard_);
		obs_leave_graphics();
	}
	if (hwnd_) {
		SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
		DestroyWindow(hwnd_);
	}
}

void Preview::create(HWND parent)
{
	HINSTANCE instance = GetModuleHandleW(nullptr);
	WNDCLASSW wc = {};
	wc.lpfnWndProc = window_proc;
	wc.hInstance = instance;
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.lpszClassName = kClassName;
	RegisterClassW(&wc);
	hwnd_ = CreateWindowExW(0, kClassName, text::kPreview.get(), WS_CHILD, 0, 0, 1, 1, parent, nullptr, instance,
				nullptr);
	if (!hwnd_) {
		return;
	}
	SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

	constexpr uint32_t size = 2 * kCell;
	std::vector<uint32_t> pixels(size * size);
	for (uint32_t y = 0; y < size; ++y) {
		for (uint32_t x = 0; x < size; ++x) {
			pixels[y * size + x] = (x / kCell) == (y / kCell) ? kGreyA : kGreyB;
		}
	}
	const auto *data = reinterpret_cast<const uint8_t *>(pixels.data());
	obs_enter_graphics();
	checkerboard_ = gs_texture_create(size, size, GS_BGRA, 1, &data, 0);
	obs_leave_graphics();

	gs_init_data init = {};
	init.window.hwnd = hwnd_;
	init.cx = 1;
	init.cy = 1;
	init.format = GS_BGRA;
	init.zsformat = GS_ZS_NONE;
	display_ = obs_display_create(&init, 0);
	if (!display_) {
		blog(LOG_WARNING, "[overlay-for-gamer] no preview: cannot create the display");
	}
	obs_display_set_enabled(display_, false);
}

void Preview::show(const OverlaySender *sender)
{
	// Returns only when no drawing is going on, so sender_ can be changed.
	obs_display_remove_draw_callback(display_, on_draw, this);
	sender_ = sender;
	if (sender_) {
		obs_display_add_draw_callback(display_, on_draw, this);
	}
}

void Preview::set_active(bool active)
{
	obs_display_set_enabled(display_, active && sender_);
}

// Graphics thread, right after the sender has drawn its picture.
void Preview::on_draw(void *param, uint32_t cx, uint32_t cy)
{
	static_cast<Preview *>(param)->draw(cx, cy);
}

void Preview::draw_background(uint32_t cx, uint32_t cy)
{
	if (!checkerboard_) {
		return;
	}
	constexpr float size = 2.0f * kCell;
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_REPEAT);
	vec2 scale;
	vec2_set(&scale, static_cast<float>(cx) / size, static_cast<float>(cy) / size);
	gs_effect_set_vec2(gs_effect_get_param_by_name(effect, "scale"), &scale);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), checkerboard_);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(checkerboard_, 0, cx, cy);
	}
}

void Preview::draw(uint32_t cx, uint32_t cy)
{
	gs_blend_state_push();
	gs_reset_blend_state();
	draw_background(cx, cy);

	gs_texture_t *texture = sender_->texture();
	const float w = texture ? static_cast<float>(gs_texture_get_width(texture)) : 0.0f;
	const float h = texture ? static_cast<float>(gs_texture_get_height(texture)) : 0.0f;
	const float room_x = static_cast<float>(cx) - 2 * kMargin;
	const float room_y = static_cast<float>(cy) - 2 * kMargin;
	if (w > 0 && h > 0 && room_x > 0 && room_y > 0) {
		const float scale = std::min({1.0f, room_x / w, room_y / h});
		// The area filter keeps small text readable when the picture shrinks.
		gs_effect_t *effect = obs_get_base_effect(scale < 1.0f ? OBS_EFFECT_AREA : OBS_EFFECT_DEFAULT);
		if (gs_eparam_t *param = gs_effect_get_param_by_name(effect, "base_dimension")) {
			vec2 size;
			vec2_set(&size, w, h);
			gs_effect_set_vec2(param, &size);
		}
		if (gs_eparam_t *param = gs_effect_get_param_by_name(effect, "base_dimension_i")) {
			vec2 size;
			vec2_set(&size, 1.0f / w, 1.0f / h);
			gs_effect_set_vec2(param, &size);
		}
		gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), texture);

		gs_matrix_push();
		gs_matrix_translate3f(std::floor((static_cast<float>(cx) - w * scale) / 2),
				      std::floor((static_cast<float>(cy) - h * scale) / 2), 0.0f);
		gs_matrix_scale3f(scale, scale, 1.0f);
		while (gs_effect_loop(effect, "Draw")) {
			gs_draw_sprite(texture, 0, 0, 0);
		}
		gs_matrix_pop();
	}
	gs_blend_state_pop();
}

LRESULT CALLBACK Preview::window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
	auto *self = reinterpret_cast<Preview *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
	switch (message) {
	case WM_ERASEBKGND:
		return 1; // the graphics card draws everything
	case WM_PAINT:
		ValidateRect(hwnd, nullptr);
		return 0;
	case WM_SIZE:
		if (self && LOWORD(lparam) && HIWORD(lparam)) {
			obs_display_resize(self->display_, LOWORD(lparam), HIWORD(lparam));
		}
		return 0;
	case WM_DESTROY: // closed together with the main window
		if (self) {
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
			self->show(nullptr);
			obs_display_destroy(self->display_);
			self->display_ = nullptr;
			self->hwnd_ = nullptr;
		}
		break;
	}
	return DefWindowProcW(hwnd, message, wparam, lparam);
}

} // namespace ofgs
