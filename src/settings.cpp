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

#include "settings.hpp"

namespace ofgs {

namespace {

constexpr const char *kEnabled = "enabled";
constexpr const char *kSettings = "settings";
constexpr const char *kFirstSkin = "fps-wide-liquid-glass";
constexpr const char *kApp = "app";
constexpr const char *kWindow = "window";

// Falls back to the copy made by the previous save if the file is broken.
obs_data_t *read_file(const std::string &path)
{
	return obs_data_create_from_json_file_safe(path.c_str(), "bak");
}

} // namespace

AppSettings::AppSettings() : data_(obs_data_create())
{
	obs_data_set_default_string(data_, kLanguage, kAuto);
	obs_data_set_default_string(data_, kTheme, kAuto);
	obs_data_set_default_string(data_, kUpdateMode, kUpdateNotify);
}

AppSettings::~AppSettings()
{
	obs_data_release(data_);
}

void AppSettings::load(const std::string &path)
{
	if (obs_data_t *root = read_file(path)) {
		if (obs_data_t *app = obs_data_get_obj(root, kApp)) {
			obs_data_apply(data_, app);
			obs_data_release(app);
		}
		obs_data_release(root);
	}
}

std::string AppSettings::language() const
{
	return obs_data_get_string(data_, kLanguage);
}

std::string AppSettings::theme() const
{
	return obs_data_get_string(data_, kTheme);
}

std::string AppSettings::update_mode() const
{
	const std::string mode = obs_data_get_string(data_, kUpdateMode);
	return mode == kUpdateAuto || mode == kUpdateOff ? mode : kUpdateNotify;
}

bool AppSettings::window(RECT &box, bool &maximized, int dpi) const
{
	obs_data_t *window = obs_data_get_obj(data_, kWindow);
	if (!window) {
		return false;
	}
	const auto number = [window](const char *name) {
		return static_cast<LONG>(obs_data_get_int(window, name));
	};
	box = {number("left"), number("top"), number("right"), number("bottom")};
	maximized = obs_data_get_bool(window, "maximized");
	const bool usable = number("dpi") == dpi && box.right > box.left && box.bottom > box.top;
	obs_data_release(window);
	return usable;
}

void AppSettings::set_window(const RECT &box, bool maximized, int dpi)
{
	obs_data_t *window = obs_data_create();
	obs_data_set_int(window, "left", box.left);
	obs_data_set_int(window, "top", box.top);
	obs_data_set_int(window, "right", box.right);
	obs_data_set_int(window, "bottom", box.bottom);
	obs_data_set_bool(window, "maximized", maximized);
	obs_data_set_int(window, "dpi", dpi);
	obs_data_set_obj(data_, kWindow, window);
	obs_data_release(window);
}

bool load_settings(const std::string &path, const std::vector<Channel *> &channels)
{
	obs_data_t *root = read_file(path);
	bool ok = true;
	for (Channel *channel : channels) {
		const bool is_overlay = channel == channels.front();
		obs_data_t *entry = root ? obs_data_get_obj(root, channel->info().key) : nullptr;
		bool enabled = is_overlay;
		if (entry) {
			enabled = obs_data_get_bool(entry, kEnabled);
			if (obs_data_t *settings = obs_data_get_obj(entry, kSettings)) {
				channel->set_settings(settings);
				obs_data_release(settings);
			}
			obs_data_release(entry);
		} else if (is_overlay) {
			obs_data_set_string(channel->settings(), "skin_id", kFirstSkin);
		}
		ok = channel->set_enabled(enabled) && ok;
	}
	obs_data_release(root);
	return ok;
}

void save_settings(const std::string &path, const std::vector<Channel *> &channels, const AppSettings &app)
{
	obs_data_t *root = obs_data_create();
	for (const Channel *channel : channels) {
		obs_data_t *entry = obs_data_create();
		obs_data_set_bool(entry, kEnabled, channel->enabled());
		obs_data_set_obj(entry, kSettings, channel->settings());
		obs_data_set_obj(root, channel->info().key, entry);
		obs_data_release(entry);
	}
	obs_data_set_obj(root, kApp, app.data());
	if (!obs_data_save_json_safe(root, path.c_str(), "tmp", "bak")) {
		blog(LOG_ERROR, "[overlay-for-gamer] cannot save settings: %s", path.c_str());
	}
	obs_data_release(root);
}

} // namespace ofgs
