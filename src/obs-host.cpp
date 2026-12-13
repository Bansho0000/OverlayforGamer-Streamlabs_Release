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

#include "obs-host.hpp"

#include <windows.h>

#include <algorithm>

namespace ofgs {

namespace {

#ifdef OFGS_STREAMLABS_LIBOBS
// receive-test runs on the libobs that ships with Streamlabs Desktop, whose
// obs_video_info has two extra fields.
struct VideoInfo {
	bool initialized;
	const char *graphics_module;
	uint32_t fps_num, fps_den, fps_type;
	uint32_t base_width, base_height;
	uint32_t output_width, output_height;
	video_format output_format;
	uint32_t adapter;
	bool gpu_conversion;
	video_colorspace colorspace;
	video_range_type range;
	obs_scale_type scale_type;
};
#else
using VideoInfo = obs_video_info;
#endif

bool g_video_running = false;

} // namespace

std::string app_dir()
{
	wchar_t wide[4096];
	const DWORD len = GetModuleFileNameW(nullptr, wide, 4096);
	char utf8[4096 * 3];
	const int n = WideCharToMultiByte(CP_UTF8, 0, wide, static_cast<int>(len), utf8, sizeof(utf8),
					  nullptr, nullptr);
	std::string path(utf8, static_cast<size_t>(std::max(n, 0)));
	std::replace(path.begin(), path.end(), '\\', '/');
	return path.substr(0, path.find_last_of('/'));
}

bool start_obs(const std::string &config_dir, std::string &error, const char *locale)
{
	if (!obs_startup(locale, config_dir.c_str(), nullptr)) {
		error = "obs_startup failed";
		return false;
	}

#pragma warning(push)
#pragma warning(disable : 4996) // deprecated, but still the only way to set it
	obs_add_data_path((app_dir() + "/data/libobs/").c_str());
#pragma warning(pop)

	// The canvas itself is never shown or recorded, so keep it tiny.
	VideoInfo ovi = {};
	ovi.graphics_module = "libobs-d3d11";
	ovi.fps_num = 60;
	ovi.fps_den = 1;
	ovi.base_width = ovi.output_width = 64;
	ovi.base_height = ovi.output_height = 64;
	ovi.output_format = VIDEO_FORMAT_NV12;
	ovi.adapter = 0;
	ovi.gpu_conversion = true;
	ovi.colorspace = VIDEO_CS_709;
	ovi.range = VIDEO_RANGE_PARTIAL;
	ovi.scale_type = OBS_SCALE_BILINEAR;
	const int result = obs_reset_video(reinterpret_cast<obs_video_info *>(&ovi));
	if (result != OBS_VIDEO_SUCCESS) {
		blog(LOG_ERROR, "[overlay-for-gamer] obs_reset_video failed: %d", result);
		error = "obs_reset_video failed: " + std::to_string(result);
		return false;
	}
	g_video_running = true;
	return true;
}

void set_obs_locale(const char *locale)
{
	// On the graphics thread: sources are updated there and look up texts
	// while this call replaces them.
	const auto task = [](void *param) {
		obs_set_locale(static_cast<const char *>(param));
	};
	obs_queue_task(OBS_TASK_GRAPHICS, task, const_cast<char *>(locale), true);
}

bool load_module(const std::string &dll_path, const std::string &data_path)
{
	obs_module_t *module = nullptr;
	const int result = obs_open_module(&module, dll_path.c_str(), data_path.c_str());
	if (result != MODULE_SUCCESS) {
		blog(LOG_ERROR, "[overlay-for-gamer] cannot open module (%d): %s", result, dll_path.c_str());
		return false;
	}
	return obs_init_module(module);
}

obs_source_t *create_overlay(const std::string &skin_id, const std::string &theme_id)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "skin_id", skin_id.c_str());
	obs_data_set_string(settings, "theme_id", theme_id.c_str());
	obs_source_t *source = obs_source_create_private("ofg_input_overlay", "overlay", settings);
	obs_data_release(settings);
	return source;
}

void stop_obs()
{
	// Sources are destroyed on another thread; the plugin DLL must not be
	// unloaded before that is done. obs_wait_for_destroy_queue() cannot be
	// used: it returns at once when audio was never set up, as in this app.
	if (g_video_running) {
		const auto nothing = [](void *) {};
		obs_queue_task(OBS_TASK_GRAPHICS, nothing, nullptr, true);
		obs_queue_task(OBS_TASK_DESTROY, nothing, nullptr, true);
		g_video_running = false;
	}
	obs_shutdown();
}

} // namespace ofgs
