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
#include "updater.hpp"

#include <windows.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ofgs {

constexpr const wchar_t *kMainWindowClass = L"OverlayForGamerStreamlabs";

// From the command line.
struct UpdateOptions {
	std::wstring test_endpoint; // a loopback URL, or empty
	bool just_updated = false;  // the app was started by its own update
};

// One tab per channel: an on/off switch, what is being sent, and its settings.
// The last tab has the settings of the app itself.
class MainWindow {
public:
	MainWindow(std::vector<Channel *> channels, AppSettings &app, std::wstring data_dir,
		   UpdateOptions update_options);
	~MainWindow();

	MainWindow(const MainWindow &) = delete;
	MainWindow &operator=(const MainWindow &) = delete;

	bool create(HINSTANCE instance, int show_command);
	HWND hwnd() const { return hwnd_; }

	// Shortcuts of the whole window (Ctrl+Tab). Returns true if it was one.
	bool handle_key(const MSG &message);

	// The update to start once the app has ended, if the window was closed for
	// one. To be asked after the message loop.
	std::optional<PendingUpdate> take_pending_update() { return std::exchange(pending_update_, std::nullopt); }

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
	void attach_source(obs_source_t *source);
	void update_ok_cancel();
	void finish_changes(bool keep);
	void show_texts();
	void show_current();
	PanelContent app_content();
	void apply_app_settings();
	void apply_theme();
	void toggle_current();
	void update_status();
	void update_preview();
	void layout();

	// Updates of the app.
	void start_updater();
	void on_update_state();
	void close_for_update();
	void wait_for(const std::function<void()> &call);
	void add_update_properties(obs_properties_t *properties);
	void show_banner();
	void show_banner_button(HWND button, const Text *label);
	int layout_banner(int top, int width);
	void banner_clicked(HWND button);

	std::vector<Channel *> channels_;
	AppSettings &app_;
	std::wstring data_dir_;
	UpdateOptions update_options_;
	std::optional<PendingUpdate> pending_update_;
	std::unique_ptr<Updater> updater_; // only while the window exists
	UpdateSnapshot update_;            // what the window shows
	bool just_updated_;                // until something else is to be shown
	bool banner_dismissed_ = false;
	bool waiting_ = false; // see wait_for()
	size_t selected_ = 0;
	uint64_t last_frames_ = 0;
	ULONGLONG last_time_ = 0;

	HWND hwnd_ = nullptr;
	HWND tabs_ = nullptr;
	HWND update_text_ = nullptr; // the banner; hidden if there is nothing to tell
	HWND update_primary_ = nullptr;
	HWND update_secondary_ = nullptr;
	HWND enabled_ = nullptr;
	HWND status_ = nullptr;
	HWND how_to_ = nullptr;
	HWND ok_ = nullptr;     // below the settings of a channel, as in OBS's properties window
	HWND cancel_ = nullptr;
	obs_data_t *snapshot_ = nullptr; // what Cancel goes back to: the settings when the tab was opened
	std::string snapshot_json_;
	Preview preview_;
	PropertyPanel panel_;
	HFONT font_ = nullptr;
	COLORREF status_color_ = 0;
	int banner_height_ = 0;
	int footer_top_ = 0;
	int dpi_ = 96;
};

} // namespace ofgs
