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

#include "theme.hpp"

#include <dwmapi.h>
#include <uxtheme.h>

#include <cstring>

namespace ofgs {

namespace {

constexpr Palette kLight = {
	RGB(0xF7, 0xF8, 0xFA), // window
	RGB(0x1A, 0x1D, 0x26), // text
	RGB(0x5C, 0x63, 0x73), // quiet
	RGB(0x9A, 0xA0, 0xAD), // disabled
	RGB(0xFF, 0xFF, 0xFF), // field
	RGB(0xEE, 0xF1, 0xF5), // hot
	RGB(0xE1, 0xE5, 0xEC), // pressed
	RGB(0x8A, 0x90, 0xA0), // border
	RGB(0xDD, 0xE0, 0xE7), // line
	RGB(0x0B, 0x7A, 0x70), // accent
	RGB(0xFF, 0xFF, 0xFF), // on_accent
	RGB(0x10, 0x6E, 0x32), // good
	RGB(0xB0, 0x00, 0x20), // bad
	false,
};

// The navy and turquoise of the app icon.
constexpr Palette kDark = {
	RGB(0x1B, 0x1E, 0x27), // window
	RGB(0xEC, 0xEE, 0xF4), // text
	RGB(0xA3, 0xAA, 0xBC), // quiet
	RGB(0x6B, 0x73, 0x89), // disabled
	RGB(0x27, 0x2B, 0x37), // field
	RGB(0x30, 0x35, 0x44), // hot
	RGB(0x3A, 0x40, 0x52), // pressed
	RGB(0x70, 0x78, 0x8F), // border
	RGB(0x2F, 0x34, 0x42), // line
	RGB(0x45, 0xD6, 0xC8), // accent
	RGB(0x0B, 0x1F, 0x1D), // on_accent
	RGB(0x6F, 0xD6, 0x8B), // good
	RGB(0xFF, 0x8F, 0x9B), // bad
	true,
};

Palette g_palette = kLight;
HBRUSH g_window_brush = CreateSolidBrush(kLight.window);
HBRUSH g_field_brush = CreateSolidBrush(kLight.field);

bool contrast_theme_is_on()
{
	HIGHCONTRASTW info = {sizeof(info)};
	return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(info), &info, 0) &&
	       (info.dwFlags & HCF_HIGHCONTRASTON);
}

Palette contrast_palette()
{
	const COLORREF window = GetSysColor(COLOR_WINDOW);
	const COLORREF text = GetSysColor(COLOR_WINDOWTEXT);
	const COLORREF accent = GetSysColor(COLOR_HIGHLIGHT);
	const int brightness = GetRValue(window) + GetGValue(window) + GetBValue(window);
	return {window, text, text,   GetSysColor(COLOR_GRAYTEXT),      window, window, window,
		text,   text, accent, GetSysColor(COLOR_HIGHLIGHTTEXT), text,   text,   brightness < 3 * 128};
}

bool windows_apps_are_dark()
{
	DWORD light = 1;
	DWORD size = sizeof(light);
	RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
		     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
	return light == 0;
}

} // namespace

const Palette &palette()
{
	return g_palette;
}

HBRUSH window_brush()
{
	return g_window_brush;
}

HBRUSH field_brush()
{
	return g_field_brush;
}

bool update_theme(const std::string &setting)
{
	Palette wanted = kLight;
	if (contrast_theme_is_on()) {
		wanted = contrast_palette();
	} else if (setting == "dark" || (setting != "light" && windows_apps_are_dark())) {
		wanted = kDark;
	}
	if (memcmp(&wanted, &g_palette, offsetof(Palette, dark)) == 0) {
		return false;
	}
	g_palette = wanted;
	DeleteObject(g_window_brush);
	DeleteObject(g_field_brush);
	g_window_brush = CreateSolidBrush(wanted.window);
	g_field_brush = CreateSolidBrush(wanted.field);
	return true;
}

void color_title_bar(HWND window)
{
	// Older Windows versions do not know these attributes and ignore them.
	const BOOL dark = g_palette.dark ? TRUE : FALSE;
	DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
	const COLORREF caption = contrast_theme_is_on() ? DWMWA_COLOR_DEFAULT : g_palette.window;
	DwmSetWindowAttribute(window, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
}

void color_system_parts(HWND control)
{
	SetWindowTheme(control, g_palette.dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
}

} // namespace ofgs
