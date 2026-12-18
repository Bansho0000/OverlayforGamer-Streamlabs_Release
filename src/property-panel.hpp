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

#include "widgets.hpp"

#include <windows.h>

#include <obs.h>

#include <functional>
#include <string>
#include <vector>

namespace ofgs {

// What a panel shows and changes.
struct PanelContent {
	std::function<obs_properties_t *()> properties; // asked again after changes
	obs_data_t *settings = nullptr;                 // the panel keeps its own reference
	std::function<void()> apply;                    // settings were changed
	obs_source_t *source = nullptr;                 // for buttons of the plugin
};

// A scrolling list of Windows controls built from the properties the plugin
// publishes for a source (obs_properties_*). Nothing here knows about skins or
// gamepads, so settings added to the plugin appear by themselves. (The only
// exception is the English names of skins, see strings.hpp.)
// Handles the property types the plugin uses: info text, string list,
// sliders, checkbox, button and file path.
// Like OBS's properties window, the panel keeps one property list of a source
// alive while it is attached: the plugin takes the destruction of the last one
// as "the window was closed" and confirms its changes then.
class PropertyPanel {
public:
	~PropertyPanel();

	bool create(HWND parent, HFONT font, int dpi);
	HWND hwnd() const { return hwnd_; }

	// The caller keeps the source alive until it calls attach or detach.
	void attach(obs_source_t *source);
	void attach(PanelContent content);
	// Shows only message, e.g. why there is nothing to set.
	void detach(const std::wstring &message = {});

	// Asks for the properties again right now (the language changed), or as soon
	// as an open list is closed.
	void reload();

	// The theme changed.
	void recolor();

	// Asks the plugin for its properties again a little later (for lists that
	// depend on the outside world, such as connected gamepads).
	void reload_soon();

	// Takes over a number that is still being typed.
	void commit_edit();

	// Called after changed settings were handed to the source.
	std::function<void()> on_changed;

private:
	struct Row {
		std::string name;
		obs_property_type type = OBS_PROPERTY_INVALID;
		HWND label = nullptr;
		HWND control = nullptr;         // combo box, track bar, checkbox or button
		HWND edit = nullptr;            // number next to a track bar
		Widget widget = Widget::Button; // how control is drawn
		RECT edit_frame = {};
		int height = 0;
		bool error = false; // info text: drawn as an error message
	};

	static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
	static void on_update_properties(void *param, calldata_t *data);
	static LRESULT CALLBACK child_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id,
					   DWORD_PTR ref);
	LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);

	int px(int value) const { return MulDiv(value, dpi_, 96); }
	bool busy() const;
	void apply();
	void reload_properties();
	std::wstring signature() const;
	void refresh();
	void rebuild();
	void clear_rows();
	HWND add_child(const wchar_t *cls, const wchar_t *text, DWORD style);
	void add_control(Row &row, Widget widget, const wchar_t *cls, const wchar_t *text, DWORD style);
	void add_tooltip(HWND control, const std::wstring &text);
	int text_height(const std::wstring &text, int width, UINT format) const;
	void add_row(obs_property_t *property);
	void sync_values();
	void sync_row(const Row &row, obs_property_t *property);
	void measure_labels();
	void layout();
	void paint();
	void scroll_to(int position);
	void ensure_visible(HWND child);

	Row *find_row(HWND control);
	void on_command(HWND control, int code);
	void read_combo(const Row &row);
	void choose_available_color();
	void read_slider(const Row &row);
	void read_edit(const Row &row);
	void set_number(const Row &row, double value);
	void choose_path(const Row &row);
	void changed(const Row &row);

	HWND hwnd_ = nullptr;
	HWND tooltip_ = nullptr;
	HFONT font_ = nullptr;
	int dpi_ = 96;
	int scroll_ = 0;
	int content_height_ = 0;
	int widest_label_ = 0;
	bool syncing_ = false;
	bool dialog_open_ = false; // a file dialog of a path row

	PanelContent content_;
	obs_source_t *signal_source_ = nullptr; // asks for a reload through "update_properties"
	std::wstring message_;
	obs_data_t *settings_ = nullptr;
	obs_properties_t *props_ = nullptr;
	std::wstring shown_signature_;
	std::vector<Row> rows_;
};

} // namespace ofgs
