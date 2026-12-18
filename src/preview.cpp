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

#include <windowsx.h>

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

void Preview::show(const OverlaySender *sender, obs_source_t *source)
{
	end_interaction();
	// Returns only when no drawing is going on, so sender_ can be changed.
	obs_display_remove_draw_callback(display_, on_draw, this);
	sender_ = sender;
	source_ = sender ? source : nullptr;
	if (sender_) {
		obs_display_add_draw_callback(display_, on_draw, this);
	}
}

// ---- mouse ----------------------------------------------------------------

bool Preview::interactive() const
{
	return source_ && (obs_source_get_output_flags(source_) & OBS_SOURCE_INTERACTION) != 0;
}

// Window pixels to pixels of the source, placed as draw() places the picture.
bool Preview::to_source(LPARAM lparam, obs_mouse_event &event, WPARAM keys) const
{
	RECT client;
	GetClientRect(hwnd_, &client);
	const float w = static_cast<float>(sender_ ? sender_->width() : 0);
	const float h = static_cast<float>(sender_ ? sender_->height() : 0);
	const float cx = static_cast<float>(client.right);
	const float cy = static_cast<float>(client.bottom);
	const float room_x = cx - 2 * kMargin;
	const float room_y = cy - 2 * kMargin;
	if (w <= 0 || h <= 0 || room_x <= 0 || room_y <= 0) {
		return false;
	}
	const float scale = std::min({1.0f, room_x / w, room_y / h});
	const float left = std::floor((cx - w * scale) / 2);
	const float top = std::floor((cy - h * scale) / 2);
	event.x = static_cast<int32_t>(std::floor((static_cast<float>(GET_X_LPARAM(lparam)) - left) / scale));
	event.y = static_cast<int32_t>(std::floor((static_cast<float>(GET_Y_LPARAM(lparam)) - top) / scale));
	event.modifiers = 0;
	if (keys & MK_SHIFT) {
		event.modifiers |= INTERACT_SHIFT_KEY;
	}
	if (keys & MK_CONTROL) {
		event.modifiers |= INTERACT_CONTROL_KEY;
	}
	if (GetKeyState(VK_MENU) < 0) {
		event.modifiers |= INTERACT_ALT_KEY;
	}
	if (keys & MK_LBUTTON) {
		event.modifiers |= INTERACT_MOUSE_LEFT;
	}
	if (keys & MK_MBUTTON) {
		event.modifiers |= INTERACT_MOUSE_MIDDLE;
	}
	if (keys & MK_RBUTTON) {
		event.modifiers |= INTERACT_MOUSE_RIGHT;
	}
	return true;
}

// Only the left button is handed over: that is all the plugin uses.
void Preview::mouse(UINT message, WPARAM wparam, LPARAM lparam)
{
	if (!interactive()) {
		return;
	}
	obs_mouse_event event = {};
	if (message == WM_MOUSELEAVE) {
		tracking_ = false;
		if (GetCapture() != hwnd_) {
			obs_source_send_mouse_move(source_, &event, true);
		}
		return;
	}
	if (!to_source(lparam, event, wparam)) {
		return;
	}
	if (!tracking_) {
		TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, hwnd_, 0};
		tracking_ = TrackMouseEvent(&track) != FALSE;
	}
	switch (message) {
	case WM_LBUTTONDOWN:
		SetCapture(hwnd_); // the drag goes on outside the preview
		if (!focused_) {
			focused_ = true;
			obs_source_send_focus(source_, true);
		}
		obs_source_send_mouse_click(source_, &event, MOUSE_LEFT, false, 1);
		break;
	case WM_LBUTTONUP:
		obs_source_send_mouse_click(source_, &event, MOUSE_LEFT, true, 1);
		if (GetCapture() == hwnd_) {
			ReleaseCapture();
		}
		break;
	case WM_MOUSEMOVE:
		obs_source_send_mouse_move(source_, &event, false);
		break;
	}
}

// The source loses the mouse: a drag stops where it is.
void Preview::end_interaction()
{
	if (focused_ && source_) {
		obs_source_send_focus(source_, false);
	}
	focused_ = false;
	if (hwnd_ && GetCapture() == hwnd_) {
		ReleaseCapture();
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
	case WM_LBUTTONDOWN:
	case WM_LBUTTONUP:
	case WM_MOUSEMOVE:
	case WM_MOUSELEAVE:
		if (self) {
			self->mouse(message, wparam, lparam);
		}
		return 0;
	case WM_CAPTURECHANGED: // e.g. another window took the mouse during a drag
		if (self && reinterpret_cast<HWND>(lparam) != hwnd && self->focused_) {
			self->focused_ = false;
			if (self->source_) {
				obs_source_send_focus(self->source_, false);
			}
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
