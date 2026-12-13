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

#include "channel.hpp"
#include "main-window.hpp"
#include "obs-host.hpp"
#include "settings.hpp"
#include "strings.hpp"
#include "text.hpp"
#include "widgets.hpp"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <share.h>

#include <util/base.h>

#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>

namespace {

// Also used by the installer (AppMutex) to notice that the app is running.
constexpr const wchar_t *kSingleInstance = L"OverlayForGamerStreamlabs-running";

// ---- log file -------------------------------------------------------------

FILE *g_log = nullptr;
std::mutex g_log_mutex;

void write_log(int level, const char *format, va_list args, void *)
{
	if (level > LOG_INFO || !g_log) {
		return;
	}
	std::lock_guard<std::mutex> lock(g_log_mutex);
	vfprintf(g_log, format, args);
	fputc('\n', g_log);
	fflush(g_log);
}

// ---- folders --------------------------------------------------------------

std::filesystem::path roaming_dir()
{
	PWSTR roaming = nullptr;
	std::filesystem::path dir;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) {
		dir = roaming;
	}
	CoTaskMemFree(roaming);
	return dir;
}

// Settings and log. Development only: --data-dir <folder> uses another one.
std::filesystem::path data_dir()
{
	std::filesystem::path dir = roaming_dir() / L"OverlayforGamer-Streamlabs";
	int argc = 0;
	LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	for (int i = 1; argv && i + 1 < argc; ++i) {
		if (wcscmp(argv[i], L"--data-dir") == 0) {
			dir = argv[i + 1];
		}
	}
	LocalFree(argv);
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);
	return dir;
}

// The plugin looks for added skins in <this>/overlay-for-gamer/skins. It is the
// folder OBS Studio uses, so skins bought for OBS work here without copying and
// the instructions that come with them stay correct.
std::string plugin_config_dir()
{
	return (roaming_dir() / L"obs-studio" / L"plugin_config").generic_u8string();
}

// ---- app ------------------------------------------------------------------

// Returns an error message for the user, or an empty string.
std::wstring run(HINSTANCE instance, int show_command, const std::filesystem::path &dir)
{
	const std::string settings_path = (dir / L"settings.json").generic_u8string();
	ofgs::AppSettings app;
	app.load(settings_path);
	ofgs::set_language(app.language());

	std::string detail;
	if (!ofgs::start_obs(plugin_config_dir(), detail, ofgs::locale_name())) {
		return ofgs::text::kVideoFailed.str() + L"\n(" + ofgs::widen(detail) + L")";
	}

	const std::string plugin_dir = ofgs::app_dir() + "/plugin/";
	if (!ofgs::load_module(plugin_dir + "overlay-for-gamer.dll", plugin_dir + "overlay-for-gamer")) {
		return ofgs::text::kPluginFailed.get();
	}

	ofgs::Channel overlay(ofgs::kOverlayChannel);
	ofgs::Channel history(ofgs::kHistoryChannel);
	const std::vector<ofgs::Channel *> channels = {&overlay, &history};
	if (!ofgs::load_settings(settings_path, channels)) {
		return ofgs::text::kSendStartFailed.get();
	}

	ofgs::MainWindow window(channels, app, dir.wstring());
	window.on_changed = [&] {
		ofgs::save_settings(settings_path, channels, app);
	};
	if (!window.create(instance, show_command)) {
		return ofgs::text::kWindowFailed.get();
	}

	MSG message;
	while (GetMessageW(&message, nullptr, 0, 0) > 0) {
		if (window.handle_key(message)) {
			continue;
		}
		if (!IsDialogMessageW(window.hwnd(), &message)) { // Tab key
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}
	}
	ofgs::save_settings(settings_path, channels, app);
	return {};
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_command)
{
	HANDLE single = CreateMutexW(nullptr, TRUE, kSingleInstance);
	if (GetLastError() == ERROR_ALREADY_EXISTS) {
		if (HWND running = FindWindowW(ofgs::kMainWindowClass, nullptr)) {
			ShowWindow(running, SW_RESTORE);
			SetForegroundWindow(running);
		}
		return 0;
	}

	const std::filesystem::path dir = data_dir();
	// Readable by others (Notepad etc.) while the app is running.
	g_log = _wfsopen((dir / L"log.txt").c_str(), L"w", _SH_DENYWR);
	base_set_log_handler(write_log, nullptr);

	ofgs::start_drawing();
	const std::wstring error = run(instance, show_command, dir);
	ofgs::stop_drawing();
	ofgs::stop_obs();

	if (!error.empty()) {
		const std::wstring log = ofgs::text::kLog.str() + (dir / L"log.txt").wstring();
		MessageBoxW(nullptr, (error + L"\n\n" + log).c_str(), ofgs::text::kAppTitle.get(), MB_ICONERROR);
	}
	base_set_log_handler(nullptr, nullptr);
	if (g_log) {
		fclose(g_log);
	}
	CloseHandle(single);
	return error.empty() ? 0 : 1;
}
