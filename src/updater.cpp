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

#include "updater.hpp"

#include "obs-host.hpp"
#include "text.hpp"

#include <windows.h>
#include <winhttp.h>

#include <util/base.h>

#include <algorithm>
#include <exception>
#include <fstream>
#include <utility>

namespace fs = std::filesystem;

namespace ofgs {

namespace {

constexpr const wchar_t *kExeName = L"OverlayForGamerStreamlabs.exe";
constexpr const wchar_t *kZipFolder = L"OverlayForGamerStreamlabs"; // the one folder in the zip
constexpr const wchar_t *kUpdatesFolder = L"updates";
constexpr const wchar_t *kStagingFolder = L"staging";
constexpr const wchar_t *kApiHeader = L"Accept: application/vnd.github+json";

constexpr uint64_t kMaxJson = 1024 * 1024;
constexpr uint64_t kMaxSums = 64 * 1024;
constexpr uint64_t kMaxPackage = 512ull * 1024 * 1024;
constexpr int kMaxRedirects = 5;

constexpr DWORD kParentTimeout = 15000;
constexpr DWORD kUnpackTimeout = 5 * 60 * 1000;
constexpr DWORD kCleanupTimeout = 2000;
constexpr DWORD kLockedFileTimeout = 5000;

// ---- files ----------------------------------------------------------------

// Virus scanners and programs that are just ending lock files for a moment.
template<typename Action> bool retry(DWORD timeout_ms, Action action)
{
	const ULONGLONG end = GetTickCount64() + timeout_ms;
	while (!action()) {
		if (GetTickCount64() >= end) {
			return false;
		}
		Sleep(100);
	}
	return true;
}

// True if nothing is left. Links inside are removed, not followed.
bool remove_tree(const fs::path &path, DWORD timeout_ms)
{
	return retry(timeout_ms, [&path] {
		std::error_code ec;
		fs::remove_all(path, ec);
		return fs::symlink_status(path, ec).type() == fs::file_type::not_found;
	});
}

// Both paths must come from canonical() or weakly_canonical().
bool is_inside(const fs::path &path, const fs::path &folder)
{
	return std::mismatch(folder.begin(), folder.end(), path.begin(), path.end()).first == folder.end();
}

bool has_app_files(const fs::path &folder)
{
	std::error_code ec;
	return fs::is_regular_file(folder / kExeName, ec) && fs::is_regular_file(folder / L"obs.dll", ec);
}

fs::path app_folder()
{
	return fs::path(widen(app_dir())).make_preferred();
}

bool is_writable(const fs::path &folder)
{
	HANDLE file = CreateFileW((folder / L".ofgs-write-test").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
				  FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return false;
	}
	CloseHandle(file);
	return true;
}

// ---- processes ------------------------------------------------------------

fs::path system_folder()
{
	wchar_t buffer[MAX_PATH];
	const UINT size = GetSystemDirectoryW(buffer, MAX_PATH);
	return size < MAX_PATH ? fs::path(std::wstring(buffer, size)) : fs::path();
}

// As one argument for CommandLineToArgvW(): backslashes count double only in
// front of a quotation mark.
std::wstring quoted(const std::wstring &argument)
{
	std::wstring out = L"\"";
	size_t backslashes = 0;
	for (const wchar_t c : argument) {
		if (c == L'"') {
			out.append(backslashes + 1, L'\\');
		}
		backslashes = c == L'\\' ? backslashes + 1 : 0;
		out += c;
	}
	out.append(backslashes, L'\\');
	return out + L"\"";
}

// Returns the process, or nullptr.
HANDLE start_process(const fs::path &exe, const std::wstring &arguments, const fs::path &working_dir, DWORD flags)
{
	std::wstring command = quoted(exe.wstring()) + L" " + arguments;
	STARTUPINFOW startup = {};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION info = {};
	if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, flags, nullptr, working_dir.c_str(),
			    &startup, &info)) {
		return nullptr;
	}
	CloseHandle(info.hThread);
	return info.hProcess;
}

bool launch(const fs::path &exe, const std::wstring &arguments, const fs::path &working_dir)
{
	HANDLE process = start_process(exe, arguments, working_dir, 0);
	if (!process) {
		return false;
	}
	CloseHandle(process);
	return true;
}

// Absolute, because the process works in another folder than this one.
std::wstring data_dir_argument(const fs::path &explicit_data_dir)
{
	return explicit_data_dir.empty() ? L"" : L" --data-dir " + quoted(fs::absolute(explicit_data_dir).wstring());
}

// ---- HTTP -----------------------------------------------------------------

struct UrlParts {
	std::wstring host;
	std::wstring resource; // path and query
	INTERNET_PORT port = 0;
	bool https = false;
};

bool split_url(const std::wstring &url, UrlParts &out)
{
	URL_COMPONENTSW parts = {};
	parts.dwStructSize = sizeof(parts);
	parts.dwHostNameLength = static_cast<DWORD>(-1);
	parts.dwUrlPathLength = static_cast<DWORD>(-1);
	if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || !parts.lpszHostName) {
		return false;
	}
	out.host.assign(parts.lpszHostName, parts.dwHostNameLength);
	out.resource = parts.lpszUrlPath ? parts.lpszUrlPath : L""; // up to the end of url
	out.resource.erase(std::min(out.resource.find(L'#'), out.resource.size()));
	if (out.resource.empty() || out.resource[0] != L'/') {
		out.resource.insert(0, L"/");
	}
	out.port = parts.nPort;
	out.https = parts.nScheme == INTERNET_SCHEME_HTTPS;
	return true;
}

// For the log. The URL comes from a server, so only harmless characters pass.
std::string host_name(const std::wstring &url)
{
	UrlParts parts;
	if (!split_url(url, parts)) {
		return "(unreadable)";
	}
	std::string out;
	for (const wchar_t c : parts.host.substr(0, 255)) {
		const bool plain = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') ||
				   c == L'.' || c == L'-';
		out += plain ? static_cast<char>(c) : '?';
	}
	return out;
}

// What a Location header means when it was received from base.
std::wstring absolute_url(const std::wstring &base, const std::wstring &location)
{
	const size_t colon = location.find(L':');
	if (colon != std::wstring::npos && colon < location.find_first_of(L"/?#")) {
		return location;
	}
	const size_t scheme_end = base.find(L"://");
	if (location.empty() || scheme_end == std::wstring::npos) {
		return {};
	}
	if (location.compare(0, 2, L"//") == 0) {
		return base.substr(0, scheme_end + 1) + location;
	}
	const size_t path = std::min(base.find_first_of(L"/?#", scheme_end + 3), base.size());
	if (location[0] == L'/') {
		return base.substr(0, path) + location;
	}
	const std::wstring without_query = base.substr(0, base.find_first_of(L"?#", path));
	if (location[0] == L'?') {
		return without_query + location;
	}
	const size_t slash = without_query.rfind(L'/');
	return (slash < path ? base.substr(0, path) + L"/" : without_query.substr(0, slash + 1)) + location;
}

// Empty if the answer does not have it.
std::wstring get_header(HINTERNET request, DWORD which)
{
	DWORD bytes = 0;
	WinHttpQueryHeaders(request, which, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_OUTPUT_BUFFER, &bytes,
			    WINHTTP_NO_HEADER_INDEX);
	if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
		return {};
	}
	std::wstring value(bytes / sizeof(wchar_t) + 1, L'\0');
	bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
	if (!WinHttpQueryHeaders(request, which, WINHTTP_HEADER_NAME_BY_INDEX, value.data(), &bytes,
				 WINHTTP_NO_HEADER_INDEX)) {
		return {};
	}
	value.resize(bytes / sizeof(wchar_t));
	return value;
}

bool parse_size(const std::wstring &text, uint64_t &out)
{
	if (text.empty() || text.size() > 18 || text.find_first_not_of(L"0123456789") != std::wstring::npos) {
		return false;
	}
	out = std::stoull(text);
	return true;
}

} // namespace

// ---- job ------------------------------------------------------------------

// One check or download, with everything its worker can be waiting for.
// cancel() may come from any thread and ends that wait by closing the handles.
// They are opened and closed with the mutex held: each is closed once, and none
// is opened after cancel(). WinHTTP refuses calls with a closed handle.
class Updater::Job {
public:
	using Receive = std::function<bool(const char *data, size_t size, uint64_t total)>;

	Job(const std::atomic<UpdateMode> &mode, const std::wstring &version, bool allow_loopback)
		: mode_(mode),
		  agent_(L"OverlayForGamerStreamlabs/" + version),
		  allow_loopback_(allow_loopback)
	{
	}
	~Job() { cancel(); }
	Job(const Job &) = delete;
	Job &operator=(const Job &) = delete;

	void cancel()
	{
		std::lock_guard<std::mutex> lock(mutex_);
		cancelled_ = true;
		close(request_);
		close(connection_);
		close(session_);
		if (process_) {
			TerminateProcess(process_, 1);
		}
	}

	bool cancelled() const { return cancelled_; }

	// Gets a file of at most limit bytes and hands it to receive() piece by
	// piece. expected_size and the total given to receive() are 0 if unknown.
	bool fetch(std::wstring url, const wchar_t *header, uint64_t limit, uint64_t expected_size,
		   const Receive &receive, std::string &reason);
	bool fetch_text(const std::wstring &url, const wchar_t *header, uint64_t limit, std::string &out,
			std::string &reason);

	// Runs a program without a window. Returns false if it did not run to its end.
	bool run(const fs::path &exe, const std::wstring &arguments, const fs::path &working_dir, DWORD timeout_ms,
		 DWORD &exit_code);

private:
	static void close(HINTERNET &handle)
	{
		if (handle) {
			WinHttpCloseHandle(handle);
			handle = nullptr;
		}
	}

	HINTERNET open_request(const std::wstring &url);
	HINTERNET send_request(const std::wstring &url, const wchar_t *header);

	const std::atomic<UpdateMode> &mode_;
	const std::wstring agent_;
	const bool allow_loopback_;

	std::mutex mutex_;
	std::atomic<bool> cancelled_{false};
	HINTERNET session_ = nullptr;
	HINTERNET connection_ = nullptr;
	HINTERNET request_ = nullptr;
	HANDLE process_ = nullptr;
};

// The only place that starts WinHTTP. Nothing in here waits for the network.
// set_mode(Off) changes the mode and then comes by in cancel(), so there is no
// WinHttpOpen() any more once it has returned.
HINTERNET Updater::Job::open_request(const std::wstring &url)
{
	UrlParts parts;
	if (!is_allowed_update_url(url, allow_loopback_) || !split_url(url, parts)) {
		SetLastError(ERROR_WINHTTP_INVALID_URL);
		return nullptr;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	if (cancelled_ || mode_ == UpdateMode::Off) {
		SetLastError(ERROR_WINHTTP_OPERATION_CANCELLED);
		return nullptr;
	}
	if (!session_) {
		session_ = WinHttpOpen(agent_.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
				       WINHTTP_NO_PROXY_BYPASS, 0);
		if (!session_ || !WinHttpSetTimeouts(session_, 10000, 10000, 15000, 30000)) {
			return nullptr;
		}
	}
	close(request_);
	close(connection_);
	connection_ = WinHttpConnect(session_, parts.host.c_str(), parts.port, 0);
	if (!connection_) {
		return nullptr;
	}
	request_ = WinHttpOpenRequest(connection_, L"GET", parts.resource.c_str(), nullptr, WINHTTP_NO_REFERER,
				      WINHTTP_DEFAULT_ACCEPT_TYPES, parts.https ? WINHTTP_FLAG_SECURE : 0);
	// Redirects are followed by fetch(), which checks them. Nothing that
	// identifies the user is sent.
	DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
	DWORD disabled = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_REDIRECTS;
	if (!request_ || !WinHttpSetOption(request_, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
	    !WinHttpSetOption(request_, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))) {
		return nullptr;
	}
	return request_;
}

// Returns once the headers of the answer are there, or nullptr.
HINTERNET Updater::Job::send_request(const std::wstring &url, const wchar_t *header)
{
	HINTERNET request = open_request(url);
	if (!request ||
	    !WinHttpSendRequest(request, header ? header : WINHTTP_NO_ADDITIONAL_HEADERS,
				header ? static_cast<DWORD>(-1) : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
	    !WinHttpReceiveResponse(request, nullptr)) {
		return nullptr;
	}
	return request;
}

bool Updater::Job::fetch(std::wstring url, const wchar_t *header, uint64_t limit, uint64_t expected_size,
			 const Receive &receive, std::string &reason)
{
	const auto network_error = [&] {
		const DWORD code = GetLastError(); // before host_name() changes it
		reason = "WinHTTP error " + std::to_string(code) + " (" + host_name(url) + ")";
		return false;
	};

	HINTERNET request = nullptr;
	for (int redirects = 0;; ++redirects) {
		if (!is_allowed_update_url(url, allow_loopback_)) {
			reason = "address not allowed (" + host_name(url) + ")";
			return false;
		}
		request = send_request(url, header);
		if (!request) {
			return network_error();
		}
		const std::wstring status = get_header(request, WINHTTP_QUERY_STATUS_CODE);
		if (status == L"200") {
			break;
		}
		if (status != L"301" && status != L"302" && status != L"307" && status != L"308") {
			reason = "HTTP status " + narrow(status) + " (" + host_name(url) + ")";
			return false;
		}
		if (redirects == kMaxRedirects) {
			reason = "too many redirects";
			return false;
		}
		url = absolute_url(url, get_header(request, WINHTTP_QUERY_LOCATION));
	}

	uint64_t total = expected_size;
	const std::wstring length = get_header(request, WINHTTP_QUERY_CONTENT_LENGTH);
	const bool size_known = !length.empty() || expected_size;
	if (!length.empty() && (!parse_size(length, total) || (expected_size && total != expected_size))) {
		reason = "unexpected size";
		return false;
	}
	if (total > limit) {
		reason = "too large";
		return false;
	}

	std::vector<char> buffer(64 * 1024);
	uint64_t received = 0;
	for (;;) {
		DWORD size = 0;
		if (!WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &size)) {
			return network_error();
		}
		if (size == 0) {
			break;
		}
		received += size;
		if (received > (size_known ? total : limit)) {
			reason = "too large";
			return false;
		}
		if (!receive(buffer.data(), size, total)) {
			reason = "cannot write the file";
			return false;
		}
	}
	if (size_known && received != total) {
		reason = "incomplete";
		return false;
	}
	return !cancelled_;
}

bool Updater::Job::fetch_text(const std::wstring &url, const wchar_t *header, uint64_t limit, std::string &out,
			      std::string &reason)
{
	out.clear();
	const Receive receive = [&out](const char *data, size_t size, uint64_t) {
		out.append(data, size);
		return true;
	};
	return fetch(url, header, limit, 0, receive, reason);
}

bool Updater::Job::run(const fs::path &exe, const std::wstring &arguments, const fs::path &working_dir,
		       DWORD timeout_ms, DWORD &exit_code)
{
	if (cancelled_) {
		return false;
	}
	// Not with the mutex held: starting a process can take a while.
	HANDLE process = start_process(exe, arguments, working_dir, CREATE_NO_WINDOW);
	if (!process) {
		return false;
	}
	{
		std::lock_guard<std::mutex> lock(mutex_);
		process_ = process;
		if (cancelled_) {
			TerminateProcess(process_, 1);
		}
	}
	bool ended = WaitForSingleObject(process, timeout_ms) == WAIT_OBJECT_0;
	if (!ended) {
		TerminateProcess(process, 1);
		WaitForSingleObject(process, kLockedFileTimeout);
	}
	ended = ended && GetExitCodeProcess(process, &exit_code);
	std::lock_guard<std::mutex> lock(mutex_);
	process_ = nullptr;
	CloseHandle(process);
	return ended;
}

// ---- calls from the UI ----------------------------------------------------

Updater::Updater(HWND notify_hwnd, UINT notify_msg, fs::path data_dir, std::wstring current_version,
		 std::wstring test_endpoint)
	: notify_msg_(notify_msg),
	  updates_dir_(fs::absolute(data_dir) / kUpdatesFolder),
	  current_version_(std::move(current_version)),
	  test_endpoint_(std::move(test_endpoint)),
	  kind_(detect_install_kind()),
	  notify_hwnd_(notify_hwnd)
{
	if (!test_endpoint_.empty() && !is_loopback_url(test_endpoint_)) {
		blog(LOG_WARNING, "[overlay-for-gamer] test endpoint ignored: it is not on this computer");
		test_endpoint_.clear();
	}
}

Updater::~Updater()
{
	cancel_and_join();
}

void Updater::set_mode(UpdateMode mode)
{
	std::lock_guard<std::mutex> lock(mutex_);
	const UpdateMode previous = mode_.exchange(mode);
	if ((previous == UpdateMode::Off) == (mode == UpdateMode::Off)) {
		return;
	}
	if (mode == UpdateMode::Off) {
		abandon_job();
		release_.reset();
	}
	snapshot_ = {};
	snapshot_.state = mode == UpdateMode::Off ? UpdateState::Disabled : UpdateState::Idle;
	notify();
}

void Updater::check_on_startup()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (mode_ == UpdateMode::Off || busy()) {
		return;
	}
	start_job(UpdateState::Checking, false, std::nullopt);
}

void Updater::check_now()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (mode_ == UpdateMode::Off || busy()) {
		return;
	}
	start_job(UpdateState::Checking, true, std::nullopt);
}

void Updater::start_download()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (mode_ == UpdateMode::Off || busy() || !release_) {
		return;
	}
	start_job(UpdateState::Downloading, true, release_);
}

void Updater::cancel()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!job_ && !pending_) {
		return;
	}
	const bool checking = snapshot_.state == UpdateState::Checking;
	abandon_job();
	snapshot_.state = checking ? UpdateState::Idle : UpdateState::Available;
	snapshot_.progress_percent = -1;
	notify();
}

void Updater::cancel_and_join()
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		notify_hwnd_ = nullptr;
		mode_ = UpdateMode::Off;
		abandon_job();
		release_.reset();
		snapshot_ = {};
	}
	if (worker_.joinable()) {
		worker_.join();
	}
}

UpdateSnapshot Updater::snapshot() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return snapshot_;
}

std::optional<PendingUpdate> Updater::take_pending_update()
{
	std::lock_guard<std::mutex> lock(mutex_);
	return std::exchange(pending_, std::nullopt);
}

bool Updater::busy() const
{
	// Also after take_pending_update(): the files are still needed then.
	return job_ || snapshot_.state == UpdateState::ReadyToApply;
}

void Updater::notify() const
{
	if (notify_hwnd_) {
		PostMessageW(notify_hwnd_, notify_msg_, 0, 0);
	}
}

// The new thread waits for the one before it. So there is one worker at a time
// and the UI does not have to wait.
void Updater::start_worker(std::function<void()> work)
{
	worker_ = std::thread([previous = std::move(worker_), work = std::move(work)]() mutable {
		if (previous.joinable()) {
			previous.join();
		}
		work();
	});
}

void Updater::start_job(UpdateState state, bool manual, std::optional<Release> release)
{
	snapshot_ = {};
	snapshot_.state = state;
	snapshot_.manual = manual;
	snapshot_.latest_version = release ? release->version : "";
	release_ = release;
	job_ = std::make_shared<Job>(mode_, current_version_, !test_endpoint_.empty());
	notify();
	start_worker([this, job = job_, manual, release = std::move(release)] { run_job(*job, manual, release); });
}

void Updater::abandon_job()
{
	if (job_) {
		job_->cancel(); // its worker deletes what it has downloaded
		job_.reset();
	}
	if (pending_) {
		pending_.reset();
		start_worker([this] { remove_tree(updates_dir_, kCleanupTimeout); });
	}
}

// ---- worker thread --------------------------------------------------------

// Changes the state on behalf of a job. Returns false if the job was cancelled.
template<typename Change> bool Updater::publish(const Job &job, Change change)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (job_.get() != &job) {
		return false;
	}
	change();
	notify();
	return true;
}

void Updater::run_job(Job &job, bool manual, std::optional<Release> release)
{
	const Text *error = &text::kUpdateCheckFailed;
	try {
		if (!release) {
			release.emplace();
			if (!check(job, manual, *release)) {
				return;
			}
		}
		error = &text::kUpdateDownloadFailed;
		PendingUpdate pending;
		error = prepare(job, *release, pending);
		const bool ready = !error && publish(job, [&] {
			pending_ = pending;
			snapshot_.state = UpdateState::ReadyToApply;
			job_.reset();
		});
		if (ready) {
			blog(LOG_INFO, "[overlay-for-gamer] update ready to apply: %s", release->version.c_str());
			return;
		}
	} catch (const std::exception &e) { // out of memory; the app goes on without the update
		blog(LOG_ERROR, "[overlay-for-gamer] update stopped: %s", e.what());
	}
	remove_tree(updates_dir_, kCleanupTimeout);
	publish(job, [&] {
		snapshot_.state = UpdateState::Error;
		snapshot_.progress_percent = -1;
		snapshot_.error = error;
		job_.reset();
	});
}

// Returns true if the job goes on with the download of found.
bool Updater::check(Job &job, bool manual, Release &found)
{
	blog(LOG_INFO, "[overlay-for-gamer] update check started");
	std::wstring url = test_endpoint_;
	if (url.empty()) {
		url = std::wstring(L"https://api.github.com/repos/") + kUpdateOwner + L"/" + kUpdateRepo +
		      L"/releases/latest";
	}
	std::string json, reason;
	ReleaseInfo release;
	bool newer = false;
	if (job.fetch_text(url, kApiHeader, kMaxJson, json, reason)) {
		if (!parse_release_json(json, release)) {
			reason = "the answer is not a release";
		} else {
			newer = is_newer_version(narrow(current_version_), release.version);
			if (newer && !select_release_assets(release, kind_, found.assets)) {
				reason = "version " + release.version + " has no file for this kind of installation";
			}
		}
	}

	if (!reason.empty()) {
		const bool current = publish(job, [&] {
			snapshot_.state = manual ? UpdateState::Error : UpdateState::Idle;
			snapshot_.error = manual ? &text::kUpdateCheckFailed : nullptr;
			job_.reset();
		});
		if (current) {
			blog(LOG_WARNING, "[overlay-for-gamer] update check failed: %s", reason.c_str());
		}
		return false;
	}
	if (!newer) {
		const bool current = publish(job, [&] {
			snapshot_.state = UpdateState::UpToDate;
			job_.reset();
		});
		if (current) {
			blog(LOG_INFO, "[overlay-for-gamer] up to date");
		}
		return false;
	}

	found.version = release.version;
	bool go_on = false;
	const bool current = publish(job, [&] {
		release_ = found;
		snapshot_.latest_version = found.version;
		go_on = !manual && mode_ == UpdateMode::Auto;
		snapshot_.state = go_on ? UpdateState::Downloading : UpdateState::Available;
		if (!go_on) {
			job_.reset();
		}
	});
	if (current) {
		blog(LOG_INFO, "[overlay-for-gamer] update available: %s", found.version.c_str());
	}
	return go_on;
}

// Downloads, verifies and unpacks. Returns the text for the user if that did
// not work; run_job() deletes the files then.
const Text *Updater::prepare(Job &job, const Release &release, PendingUpdate &out)
{
	// After cancel() every call fails. That is not worth a line in the log.
	const auto failed = [&job](const Text &error, const char *what, const std::string &reason) {
		if (!job.cancelled()) {
			blog(LOG_WARNING, "[overlay-for-gamer] %s failed: %s", what, reason.c_str());
		}
		return &error;
	};
	constexpr const char *kDownload = "update download";
	constexpr const char *kVerification = "update verification";

	if (kind_ == InstallKind::Portable && !is_writable(app_folder())) {
		return failed(text::kUpdateNotWritable, kDownload, "the folder of the app is not writable");
	}
	std::error_code ec;
	remove_tree(updates_dir_, kCleanupTimeout);
	fs::create_directories(updates_dir_, ec);
	if (fs::symlink_status(updates_dir_, ec).type() != fs::file_type::directory) {
		return failed(text::kUpdateDownloadFailed, kDownload, "cannot create the folder");
	}

	// The checksum first: without one the download would be for nothing.
	const ReleaseAsset &asset = release.assets.package_asset;
	blog(LOG_INFO, "[overlay-for-gamer] update download started: %s", asset.name.c_str());
	std::string expected, reason;
	if (!release.assets.sha256sums_url.empty()) {
		std::string sums;
		if (job.fetch_text(widen(release.assets.sha256sums_url), nullptr, kMaxSums, sums, reason)) {
			expected = find_sha256_in_sums(sums, asset.name);
			reason = "the file is not listed";
		}
		if (expected.empty() && !job.cancelled()) {
			blog(LOG_WARNING, "[overlay-for-gamer] SHA256SUMS.txt not used: %s", reason.c_str());
		}
	}
	if (expected.empty()) {
		expected = asset.digest_sha256;
	}
	if (expected.empty()) {
		return failed(text::kUpdateVerifyFailed, kVerification, "the release has no checksum");
	}

	const fs::path file = updates_dir_ / widen(asset.name);
	fs::path part = file;
	part += L".part";
	std::ofstream stream(part, std::ios::binary | std::ios::trunc);
	uint64_t received = 0;
	int percent = -1;
	const Job::Receive receive = [&](const char *data, size_t size, uint64_t total) {
		received += size;
		const int now = total ? static_cast<int>(received * 100 / total) : -1;
		if (now != percent) {
			percent = now;
			publish(job, [&] { snapshot_.progress_percent = now; });
		}
		return stream.write(data, static_cast<std::streamsize>(size)).good();
	};
	if (!job.fetch(widen(asset.download_url), nullptr, kMaxPackage, asset.size, receive, reason)) {
		stream.close();
		return failed(text::kUpdateDownloadFailed, kDownload, reason);
	}
	stream.close();
	const auto rename = [&] {
		fs::rename(part, file, ec);
		return !ec;
	};
	if (!stream || !retry(kCleanupTimeout, rename)) {
		return failed(text::kUpdateDownloadFailed, kDownload, "cannot write the file");
	}

	publish(job, [&] {
		snapshot_.state = UpdateState::Verifying;
		snapshot_.progress_percent = -1;
	});
	std::string actual;
	if (!compute_file_sha256(file, actual)) {
		return failed(text::kUpdateVerifyFailed, kVerification, "cannot read the file");
	}
	if (actual != expected) {
		return failed(text::kUpdateVerifyFailed, kVerification, "wrong checksum");
	}
	blog(LOG_INFO, "[overlay-for-gamer] update verified");

	out.kind = kind_;
	out.target_version = release.version;
	out.payload_path = file;
	return kind_ == InstallKind::Portable ? unpack(job, asset.name, out) : nullptr;
}

// archive is the name of a file in updates_dir_. Returns the text for the user
// if it did not work.
const Text *Updater::unpack(Job &job, const std::string &archive, PendingUpdate &out)
{
	const auto failed = [&job](const std::string &reason) {
		if (!job.cancelled()) {
			blog(LOG_WARNING, "[overlay-for-gamer] update could not be unpacked: %s", reason.c_str());
		}
		return &text::kUpdateApplyFailed;
	};
	const fs::path system = system_folder();
	const fs::path staging = updates_dir_ / kStagingFolder;
	std::error_code ec;
	if (system.empty() || !fs::create_directory(staging, ec)) {
		return failed("cannot create the folder");
	}
	// tar.exe only understands paths in the code page of the system, and the
	// name of the user may not fit in there. So it works in the folder and gets
	// plain file names.
	const std::wstring arguments = L"-xf " + quoted(widen(archive)) + L" -C " + quoted(kStagingFolder);
	DWORD exit_code = 0;
	if (!job.run(system / L"tar.exe", arguments, updates_dir_, kUnpackTimeout, exit_code)) {
		return failed("tar.exe did not run to its end");
	}
	if (exit_code != 0) {
		return failed("tar.exe ended with code " + std::to_string(exit_code));
	}
	for (const fs::path &folder : {staging / kZipFolder, staging}) {
		if (has_app_files(folder)) {
			out.payload_path = folder / kExeName;
			out.staging_root = staging;
			return nullptr;
		}
	}
	return failed("the app is not in the archive");
}

// ---- applying -------------------------------------------------------------

namespace {

// Waits for the old app to end and replaces it. All paths are canonical, or
// empty if they do not exist. Nothing is deleted unless everything is as
// launch_pending_update() arranged it.
bool replace_app(DWORD wait_pid, const fs::path &target, const fs::path &staging, const fs::path &source)
{
	if (target.empty() || staging.empty() || source.empty() || !is_inside(source, staging) ||
	    is_inside(source, target) || is_inside(target, staging) || !has_app_files(source)) {
		return false;
	}
	std::error_code ec;
	if (!fs::is_regular_file(target / kExeName, ec)) {
		return false;
	}

	// If there is no such process, the app has already ended.
	if (HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, wait_pid)) {
		const DWORD result = WaitForSingleObject(parent, kParentTimeout);
		CloseHandle(parent);
		if (result != WAIT_OBJECT_0) {
			return false;
		}
	}
	// An exe cannot be written while it runs, for example because the user has
	// started the app again.
	const bool stopped = retry(kLockedFileTimeout, [&target] {
		HANDLE exe = CreateFileW((target / kExeName).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
					 FILE_ATTRIBUTE_NORMAL, nullptr);
		if (exe == INVALID_HANDLE_VALUE) {
			return false;
		}
		CloseHandle(exe);
		return true;
	});
	if (!stopped) {
		return false;
	}

	// The same as [InstallDelete] in packaging/installer.iss. Whatever else is
	// in the folder belongs to the user.
	std::vector<fs::path> old = {target / L"data", target / L"plugin", target / L"licenses"};
	for (fs::directory_iterator it(target, ec), end; !ec && it != end; it.increment(ec)) {
		if (_wcsicmp(it->path().extension().c_str(), L".dll") == 0 && !it->is_directory()) {
			old.push_back(it->path());
		}
	}
	if (ec) {
		return false;
	}
	for (const fs::path &path : old) {
		if (!remove_tree(path, kLockedFileTimeout)) {
			return false;
		}
	}

	for (fs::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
		const fs::path from = it->path();
		const fs::path to = target / from.lexically_relative(source);
		const bool folder = it->is_directory();
		const bool copied = retry(kLockedFileTimeout, [&] {
			std::error_code error;
			if (folder) {
				fs::create_directories(to, error);
			} else {
				fs::copy_file(from, to, fs::copy_options::overwrite_existing, error);
			}
			return !error;
		});
		if (!copied) {
			return false;
		}
	}
	return !ec;
}

} // namespace

InstallKind detect_install_kind()
{
	std::error_code ec;
	return fs::exists(app_folder() / L"unins000.exe", ec) ? InstallKind::Installer : InstallKind::Portable;
}

bool launch_pending_update(const PendingUpdate &pending, const fs::path &explicit_data_dir)
{
	const std::wstring pid = std::to_wstring(GetCurrentProcessId());
	std::wstring arguments;
	if (pending.kind == InstallKind::Installer) {
		arguments = L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /WAITPID=" + pid + L" /RELAUNCH=1";
	} else {
		arguments = L"--apply-portable-update --wait-pid " + pid + L" --target-dir " +
			    quoted(app_folder().wstring()) + L" --staging-root " +
			    quoted(pending.staging_root.wstring()) + data_dir_argument(explicit_data_dir);
	}
	// A folder cannot be deleted while a process works in it, so not in ours.
	return launch(pending.payload_path, arguments, system_folder());
}

int run_portable_update_applier(DWORD wait_pid, const fs::path &target_dir, const fs::path &staging_root,
				const fs::path &explicit_data_dir)
{
	set_language("auto");
	bool ok = false;
	try {
		std::error_code ec;
		const fs::path target = fs::canonical(target_dir, ec);
		const fs::path staging = fs::canonical(staging_root, ec);
		const fs::path source = fs::canonical(app_folder(), ec);
		const std::wstring arguments = L"--updated --cleanup-dir " + quoted(staging_root.wstring()) +
					       data_dir_argument(explicit_data_dir);
		// In its own folder, so that it can delete the staging folder.
		ok = replace_app(wait_pid, target, staging, source) && launch(target / kExeName, arguments, target);
	} catch (const std::exception &) {
		ok = false;
	}
	if (!ok) {
		MessageBoxW(nullptr, text::kUpdateApplyFailed.get(), text::kAppTitle.get(), MB_ICONERROR);
	}
	return ok ? 0 : 1;
}

void cleanup_update_files(const fs::path &data_dir, const fs::path &extra_cleanup_dir)
{
	std::error_code ec;
	if (!extra_cleanup_dir.empty()) {
		// The updates folder itself is not resolved: if it is a link, what it
		// points to must not count as ours.
		const fs::path allowed = fs::weakly_canonical(data_dir, ec) / kUpdatesFolder;
		const fs::path extra = ec ? fs::path() : fs::weakly_canonical(extra_cleanup_dir, ec);
		if (ec || !is_inside(extra, allowed)) {
			blog(LOG_WARNING, "[overlay-for-gamer] --cleanup-dir ignored: it is not in the updates folder");
		}
	}
	// That includes extra_cleanup_dir.
	if (!remove_tree(data_dir / kUpdatesFolder, kCleanupTimeout)) {
		blog(LOG_WARNING, "[overlay-for-gamer] old update files are in use; the next start tries again");
	}
}

} // namespace ofgs
