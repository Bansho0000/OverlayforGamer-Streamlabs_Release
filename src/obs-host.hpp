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

#include <obs.h>

#include <string>

namespace ofgs {

// Folder of the running exe, UTF-8, '/' separators, no trailing slash.
std::string app_dir();

// Starts libobs without any OBS Studio window or settings. config_dir is where
// the plugin looks for skins added by the user. On failure returns false and
// fills error (technical detail, English).
bool start_obs(const std::string &config_dir, std::string &error, const char *locale = "ja-JP");

// Switches the plugin to another language while it is running.
void set_obs_locale(const char *locale);

// Loads one plugin DLL. Returns false if libobs refuses it.
bool load_module(const std::string &dll_path, const std::string &data_path);

// Creates the "input overlay" source of the bundled plugin.
obs_source_t *create_overlay(const std::string &skin_id, const std::string &theme_id);

void stop_obs();

} // namespace ofgs
