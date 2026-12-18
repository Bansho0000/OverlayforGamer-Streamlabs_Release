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

#include "strings.hpp"
#include "update-logic.hpp"

#include <windows.h>

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace ofgs {

// The only part of this app that uses the network. It asks GitHub for the
// latest release and downloads it. Nothing happens on its own: every request
// follows from one of the calls below. With UpdateMode::Off there are none.

enum class UpdateMode { Notify, Auto, Off };

enum class UpdateState {
	Idle,
	Disabled, // mode is Off
	Checking,
	UpToDate,
	Available,
	Downloading,
	Verifying,    // and unpacking
	ReadyToApply, // take_pending_update(), close the app, launch_pending_update()
	Error,
};

// A genuine new version, ready to be started once this app has ended.
struct PendingUpdate {
	InstallKind kind = InstallKind::Installer;
	std::filesystem::path payload_path; // setup.exe, or the exe of the unpacked new version
	std::filesystem::path staging_root; // Portable: where the new version was unpacked
	std::string target_version;
};

struct UpdateSnapshot {
	UpdateState state = UpdateState::Disabled;
	bool manual = false;         // the user asked for it, not the start of the app
	std::string latest_version;  // empty unless a newer version is known
	int progress_percent = -1;   // 0..100 while Downloading, -1 if unknown
	const Text *error = nullptr; // only with Error
};

// Use it from one thread. No call waits for the network or for files, except
// cancel_and_join() and the destructor, which end everything first.
class Updater {
public:
	// Posts notify_msg to notify_hwnd whenever snapshot() has changed. Starts
	// with UpdateMode::Off until set_mode() is called. A test_endpoint that is
	// not a loopback URL is ignored.
	Updater(HWND notify_hwnd, UINT notify_msg, std::filesystem::path data_dir, std::wstring current_version,
		std::wstring test_endpoint = {});
	~Updater();

	Updater(const Updater &) = delete;
	Updater &operator=(const Updater &) = delete;

	// Off ends what is going on, forgets the version found and deletes its files.
	// Leaving Off does not start a check.
	void set_mode(UpdateMode mode);

	// These do nothing with UpdateMode::Off or while something else is going on.
	void check_on_startup(); // Auto: goes on with the download. Failures of the check are only logged.
	void check_now();
	void start_download(); // needs a version found before

	// Checking becomes Idle; Downloading, Verifying and ReadyToApply become Available.
	void cancel();

	// For good: nothing can be started and no message is posted after this.
	void cancel_and_join();

	UpdateSnapshot snapshot() const;

	// Hands over the result of ReadyToApply, once. After this its files are left alone.
	std::optional<PendingUpdate> take_pending_update();

private:
	class Job;

	struct Release {
		std::string version;
		SelectedAssets assets;
	};

	// These need mutex_.
	bool busy() const;
	void notify() const;
	void start_worker(std::function<void()> work);
	void start_job(UpdateState state, bool manual, std::optional<Release> release);
	void abandon_job();

	// These run on the worker thread.
	template<typename Change> bool publish(const Job &job, Change change);
	void run_job(Job &job, bool manual, std::optional<Release> release);
	bool check(Job &job, bool manual, Release &found);
	const Text *prepare(Job &job, const Release &release, PendingUpdate &out);
	const Text *unpack(Job &job, const std::string &archive, PendingUpdate &out);

	const UINT notify_msg_;
	const std::filesystem::path updates_dir_;
	const std::wstring current_version_;
	std::wstring test_endpoint_; // allows loopback URLs unless empty
	const InstallKind kind_;

	mutable std::mutex mutex_;
	HWND notify_hwnd_;
	std::atomic<UpdateMode> mode_{UpdateMode::Off}; // written with mutex_ held
	UpdateSnapshot snapshot_;
	std::optional<Release> release_; // the newer version found
	std::optional<PendingUpdate> pending_;
	std::shared_ptr<Job> job_; // the running one; a job that was replaced here cannot change anything any more
	std::thread worker_;
};

// Installed by setup.exe, or unpacked from the zip?
InstallKind detect_install_kind();

// To be called last, when the app has let go of its files and its mutex: the
// process it starts waits for this one to end. explicit_data_dir is the value
// of --data-dir if that was given; setup.exe does not get it.
bool launch_pending_update(const PendingUpdate &pending, const std::filesystem::path &explicit_data_dir = {});

// The process started by launch_pending_update() for Portable: the new version
// copies itself over the old one and starts it there. Returns the exit code.
// Tells the user about failures. Needs neither libobs nor a log.
int run_portable_update_applier(DWORD wait_pid, const std::filesystem::path &target_dir,
				const std::filesystem::path &staging_root,
				const std::filesystem::path &explicit_data_dir = {});

// Deletes what an earlier update left in data_dir. Returns at once if there is
// nothing, otherwise retries locked files for up to 2 seconds. Must be done
// before an Updater starts to work. extra_cleanup_dir (--cleanup-dir) is only
// accepted inside data_dir's own folder for updates.
void cleanup_update_files(const std::filesystem::path &data_dir, const std::filesystem::path &extra_cleanup_dir);

} // namespace ofgs
