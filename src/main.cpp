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
#include "update-logic.hpp"
#include "updater.hpp"
#include "widgets.hpp"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <share.h>

#include <util/base.h>

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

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

// ---- command line ---------------------------------------------------------

struct Options {
	std::filesystem::path data_dir;    // development only; empty unless given
	std::filesystem::path cleanup_dir; // left by the update that started the app
	ofgs::UpdateOptions update;

	// This process is not the app, but replaces the portable one.
	bool apply_portable_update = false;
	DWORD wait_pid = 0;
	std::filesystem::path target_dir;
	std::filesystem::path staging_root;
};

// Returns 0, which is never an app, if the text is not a process id.
DWORD parse_pid(const wchar_t *text)
{
	wchar_t *end = nullptr;
	errno = 0;
	const DWORD pid = wcstoul(text, &end, 10);
	return *text >= L'0' && *text <= L'9' && *end == L'\0' && errno == 0 ? pid : 0;
}

Options parse_command_line()
{
	Options options;
	int argc = 0;
	LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	for (int i = 1; argv && i < argc; ++i) {
		const std::wstring name = argv[i];
		if (name == L"--updated") {
			options.update.just_updated = true;
		} else if (name == L"--apply-portable-update") {
			options.apply_portable_update = true;
		} else if (i + 1 == argc) {
			break; // the others need a value
		} else if (name == L"--data-dir") {
			options.data_dir = argv[++i];
		} else if (name == L"--cleanup-dir") {
			options.cleanup_dir = argv[++i];
		} else if (name == L"--update-endpoint") {
			options.update.test_endpoint = argv[++i];
		} else if (name == L"--wait-pid") {
			options.wait_pid = parse_pid(argv[++i]);
		} else if (name == L"--target-dir") {
			options.target_dir = argv[++i];
		} else if (name == L"--staging-root") {
			options.staging_root = argv[++i];
		}
	}
	LocalFree(argv);
	return options;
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
std::filesystem::path data_dir(const Options &options)
{
	const std::filesystem::path dir = options.data_dir.empty() ? roaming_dir() / L"OverlayforGamer-Streamlabs"
								   : options.data_dir;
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

int update_failed()
{
	MessageBoxW(nullptr, ofgs::text::kUpdateApplyFailed.get(), ofgs::text::kAppTitle.get(), MB_ICONERROR);
	return 1;
}

// Returns an error message for the user, or an empty string. pending_update is
// what to start after the app has ended, if anything.
std::wstring run(HINSTANCE instance, int show_command, const std::filesystem::path &dir,
		 const ofgs::UpdateOptions &update, std::optional<ofgs::PendingUpdate> &pending_update)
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

	ofgs::MainWindow window(channels, app, dir.wstring(), update);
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
	pending_update = window.take_pending_update();
	return {};
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_command)
{
	Options options = parse_command_line();
	if (options.apply_portable_update) {
		if (options.wait_pid == 0) { // nobody knows whether the old app has ended
			ofgs::set_language("auto");
			return update_failed();
		}
		return ofgs::run_portable_update_applier(options.wait_pid, options.target_dir, options.staging_root,
							 options.data_dir);
	}

	HANDLE single = CreateMutexW(nullptr, TRUE, kSingleInstance);
	if (GetLastError() == ERROR_ALREADY_EXISTS) {
		if (HWND running = FindWindowW(ofgs::kMainWindowClass, nullptr)) {
			ShowWindow(running, SW_RESTORE);
			SetForegroundWindow(running);
		}
		return 0;
	}

	const std::filesystem::path dir = data_dir(options);
	// Readable by others (Notepad etc.) while the app is running.
	g_log = _wfsopen((dir / L"log.txt").c_str(), L"w", _SH_DENYWR);
	base_set_log_handler(write_log, nullptr);

	if (!options.update.test_endpoint.empty() && !ofgs::is_loopback_url(options.update.test_endpoint)) {
		blog(LOG_WARNING, "[overlay-for-gamer] --update-endpoint ignored: it is not on this computer");
		options.update.test_endpoint.clear();
	}
	// Only here: a second instance must not delete what the first one downloads.
	ofgs::cleanup_update_files(dir, options.cleanup_dir);

	ofgs::start_drawing();
	std::optional<ofgs::PendingUpdate> pending_update;
	const std::wstring error = run(instance, show_command, dir, options.update, pending_update);
	ofgs::stop_drawing();
	ofgs::stop_obs();

	if (!error.empty()) {
		const std::wstring log = ofgs::text::kLog.str() + (dir / L"log.txt").wstring();
		MessageBoxW(nullptr, (error + L"\n\n" + log).c_str(), ofgs::text::kAppTitle.get(), MB_ICONERROR);
	}
	base_set_log_handler(nullptr, nullptr);
	if (g_log) {
		fclose(g_log);
		g_log = nullptr;
	}
	CloseHandle(single);
	if (!error.empty()) {
		return 1;
	}
	// Last, because the update needs the files and the mutex of this app.
	if (pending_update && !ofgs::launch_pending_update(*pending_update, options.data_dir)) {
		return update_failed();
	}
	return 0;
}
