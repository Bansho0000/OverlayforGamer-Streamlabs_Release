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

#include <windows.h>

#include <string>
#include <vector>

namespace ofgs {

// Settings of the app itself, kept in the same file.
class AppSettings {
public:
	AppSettings();
	~AppSettings();

	AppSettings(const AppSettings &) = delete;
	AppSettings &operator=(const AppSettings &) = delete;

	void load(const std::string &path);

	std::string language() const;    // "auto", "ja-JP" or "en-US"
	std::string theme() const;       // "auto", "light" or "dark"
	std::string update_mode() const; // "notify", "auto" or "off"; anything else in the file counts as "notify"

	// Where the window was. Returns false if that is unknown, or no longer
	// useful because the display scaling is different now.
	bool window(RECT &box, bool &maximized, int dpi) const;
	void set_window(const RECT &box, bool maximized, int dpi);

	obs_data_t *data() const { return data_; }

	static constexpr const char *kLanguage = "language";
	static constexpr const char *kTheme = "theme";
	static constexpr const char *kAuto = "auto";
	static constexpr const char *kUpdateMode = "update_mode";
	static constexpr const char *kUpdateNotify = "notify";
	static constexpr const char *kUpdateAuto = "auto";
	static constexpr const char *kUpdateOff = "off";

private:
	obs_data_t *data_ = nullptr;
};

// Reads settings.json into the channels and switches them on as saved.
// Without a file (first start) the input overlay is switched on.
// Returns false if a channel that should be on could not be started.
bool load_settings(const std::string &path, const std::vector<Channel *> &channels);

void save_settings(const std::string &path, const std::vector<Channel *> &channels, const AppSettings &app);

} // namespace ofgs
