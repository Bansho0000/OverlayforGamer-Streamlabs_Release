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

namespace ofgs {

// Windows' own controls cannot be drawn dark in a supported way. They keep
// doing their work here (mouse, keyboard, screen readers), but this file draws
// them, in the colours of theme.hpp.
enum class Widget {
	Button,
	CheckBox,
	Switch,   // a checkbox drawn as an on/off switch
	ComboBox, // needs kComboStyle, and its parent must call the two functions below
	Slider,
	Tabs,
};

constexpr DWORD kComboStyle = CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;

// Once, before and after all windows.
void start_drawing();
void stop_drawing();

// on_field: the control is on an area in the colour of fields, not of the window.
void set_widget(HWND control, Widget kind, int dpi, bool on_field = false);

// Call after the theme changed.
void recolor_widget(HWND control, Widget kind);

// Width a button, checkbox or switch needs for its text.
int widget_width(HWND control, Widget kind, int dpi);

void set_combo_height(HWND combo, int height, int dpi);
void draw_combo_item(const DRAWITEMSTRUCT &item, int dpi); // for WM_DRAWITEM

// Outline and background for an EDIT control placed inside box.
void draw_edit_frame(HDC dc, const RECT &box, bool focused, int dpi);

} // namespace ofgs
