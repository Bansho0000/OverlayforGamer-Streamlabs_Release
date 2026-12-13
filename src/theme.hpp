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

#include <string>

namespace ofgs {

struct Palette {
	COLORREF window;
	COLORREF text;
	COLORREF quiet;    // less important text
	COLORREF disabled; // text of controls that cannot be used
	COLORREF field;    // inside of buttons, lists and number boxes
	COLORREF hot;      // the same under the mouse pointer
	COLORREF pressed;
	COLORREF border;    // outline of controls
	COLORREF line;      // divider between areas
	COLORREF accent;    // switched on, selected, focused
	COLORREF on_accent; // drawn on top of accent
	COLORREF good;
	COLORREF bad;
	bool dark;
};

// The colours in use. Windows' own colours while a contrast theme is on.
const Palette &palette();
HBRUSH window_brush();
HBRUSH field_brush();

// setting: "auto" (follow Windows), "light" or "dark". Returns true if the
// colours changed and everything has to be drawn again.
bool update_theme(const std::string &setting);

// Parts Windows draws itself: the title bar, and scroll bars and tool tips.
void color_title_bar(HWND window);
void color_system_parts(HWND control);

} // namespace ofgs
