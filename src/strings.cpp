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

#include "strings.hpp"

#include "text.hpp"

#include <windows.h>

#include <algorithm>

namespace ofgs {

namespace {

Language g_language = Language::Japanese;

// Shapes a skin can have; a design adds "-<design name>" to the id.
struct Shape {
	const char *id;
	const char *name;
};
constexpr Shape kShapes[] = {
	{"ow-wasd-keyboard", "Keyboard Compact"},
	{"ow-wasd", "Keyboard + Mouse Compact"},
	{"fps-wide-keyboard", "Keyboard Wide"},
	{"fps-wide", "Keyboard + Mouse Wide"},
	{"keyboard-65", "Keyboard 65%"},
	{"arrows-space", "Space + Arrow Keys"},
	{"mouse-only", "Mouse Only"},
	{"ps-basic", "Gamepad Layout 1"},
	{"xbox-basic", "Gamepad Layout 2"},
	{"leverless", "Leverless"},
	{"arcade-stick", "Arcade Stick"},
	{"history-basic", "Input History Basic"},
};

bool is_ascii(const std::string &text)
{
	return std::all_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}

// "cyber-white" -> "Cyber White"
std::string title_case(const std::string &id)
{
	std::string out;
	size_t start = 0;
	while (start < id.size()) {
		const size_t end = std::min(id.find_first_of("-_ ", start), id.size());
		std::string word = id.substr(start, end - start);
		start = end + 1;
		if (word.empty()) {
			continue;
		}
		const bool short_form = word == "hud" || word == "rpg" || word == "os" || word == "gt";
		const size_t upper = short_form ? word.size() : 1;
		std::transform(word.begin(), word.begin() + static_cast<std::ptrdiff_t>(upper), word.begin(),
			       [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
		out += (out.empty() ? "" : " ") + word;
	}
	return out;
}

bool keeps_its_name(const std::string &id, const std::string &name)
{
	return g_language == Language::Japanese || is_ascii(name) || id.empty() || !is_ascii(id);
}

} // namespace

void set_language(const std::string &setting)
{
	if (setting == "ja-JP") {
		g_language = Language::Japanese;
	} else if (setting == "en-US") {
		g_language = Language::English;
	} else {
		g_language = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_JAPANESE ? Language::Japanese
											: Language::English;
	}
}

Language language()
{
	return g_language;
}

const char *locale_name()
{
	return g_language == Language::Japanese ? "ja-JP" : "en-US";
}

std::wstring skin_display_name(const std::string &id, const std::string &name)
{
	if (keeps_its_name(id, name)) {
		return widen(name);
	}
	for (const Shape &shape : kShapes) {
		const std::string prefix = std::string(shape.id) + "-";
		if (id == shape.id) {
			return widen(shape.name);
		}
		if (id.compare(0, prefix.size(), prefix) == 0) {
			return widen(std::string(shape.name) + " (" + title_case(id.substr(prefix.size())) + ")");
		}
	}
	return widen(title_case(id));
}

std::wstring color_display_name(const std::string &id, const std::string &name)
{
	return widen(keeps_its_name(id, name) ? name : title_case(id));
}

} // namespace ofgs
