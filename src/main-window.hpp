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

#include "channel.hpp"
#include "preview.hpp"
#include "property-panel.hpp"
#include "settings.hpp"

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

namespace ofgs {

constexpr const wchar_t *kMainWindowClass = L"OverlayForGamerStreamlabs";

// One tab per channel: an on/off switch, what is being sent, and its settings.
// The last tab has the settings of the app itself.
class MainWindow {
public:
	MainWindow(std::vector<Channel *> channels, AppSettings &app, std::wstring data_dir);
	~MainWindow();

	MainWindow(const MainWindow &) = delete;
	MainWindow &operator=(const MainWindow &) = delete;

	bool create(HINSTANCE instance, int show_command);
	HWND hwnd() const { return hwnd_; }

	// Shortcuts of the whole window (Ctrl+Tab). Returns true if it was one.
	bool handle_key(const MSG &message);

	// Called whenever something worth saving changed.
	std::function<void()> on_changed;

private:
	static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
	LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);

	int px(int value) const { return MulDiv(value, dpi_, 96); }
	HWND add_child(const wchar_t *cls, const wchar_t *text, DWORD style);
	// The channel of the selected tab, or nullptr for the app settings.
	Channel *current() { return selected_ < channels_.size() ? channels_[selected_] : nullptr; }
	bool restore_placement(int show_command);
	void remember_placement();
	void select_tab(size_t index);
	void show_texts();
	void show_current();
	PanelContent app_content();
	void apply_app_settings();
	void apply_theme();
	void toggle_current();
	void update_status();
	void update_preview();
	void layout();

	std::vector<Channel *> channels_;
	AppSettings &app_;
	std::wstring data_dir_;
	size_t selected_ = 0;
	uint64_t last_frames_ = 0;
	ULONGLONG last_time_ = 0;

	HWND hwnd_ = nullptr;
	HWND tabs_ = nullptr;
	HWND enabled_ = nullptr;
	HWND status_ = nullptr;
	HWND how_to_ = nullptr;
	Preview preview_;
	PropertyPanel panel_;
	HFONT font_ = nullptr;
	COLORREF status_color_ = 0;
	int footer_top_ = 0;
	int dpi_ = 96;
};

} // namespace ofgs
