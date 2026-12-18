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

#include "update-logic.hpp"

#include <obs.hpp>

#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>

#include <algorithm>
#include <charconv>
#include <tuple>

namespace ofgs {

namespace {

constexpr size_t kHashDigits = 64;
constexpr const char *kPackagePrefix = "overlay-for-gamer-streamlabs-";
constexpr const char *kSumsName = "SHA256SUMS.txt";

// Reads digits from pos on. Moves pos behind them.
bool read_number(const std::string &text, size_t &pos, int &out)
{
	const char *const first = text.data() + pos;
	const char *const last = text.data() + text.size();
	// from_chars would accept a minus sign.
	if (first == last || *first < '0' || *first > '9') {
		return false;
	}
	const auto [end, error] = std::from_chars(first, last, out);
	if (error != std::errc() || (*first == '0' && end - first > 1)) {
		return false;
	}
	pos += static_cast<size_t>(end - first);
	return true;
}

std::string to_text(const SemVer &v)
{
	return std::to_string(v.major) + "." + std::to_string(v.minor) + "." + std::to_string(v.patch);
}

struct UrlTarget {
	bool https = false;
	std::wstring host; // lower case
	INTERNET_PORT port = 0;
};

// Uses the parser WinHTTP itself offers, then insists that the URL is written
// in the plainest form: scheme://host[:port], followed by a path or nothing.
// That leaves no room for a second way to read the host.
bool parse_url(const std::wstring &url, UrlTarget &out)
{
	const auto unusual = [](wchar_t c) {
		return c <= L' ' || c >= 0x7F || c == L'\\';
	};
	if (url.empty() || std::any_of(url.begin(), url.end(), unusual)) {
		return false;
	}

	URL_COMPONENTSW parts = {};
	parts.dwStructSize = sizeof(parts);
	parts.dwSchemeLength = static_cast<DWORD>(-1);
	parts.dwHostNameLength = static_cast<DWORD>(-1);
	if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || !parts.lpszScheme || !parts.lpszHostName) {
		return false;
	}
	if (parts.nScheme != INTERNET_SCHEME_HTTP && parts.nScheme != INTERNET_SCHEME_HTTPS) {
		return false;
	}

	// User names ("https://github.com@evil.com/") end here: the host is not
	// directly behind the scheme, or not directly followed by port or path.
	const size_t host_at = parts.dwSchemeLength + 3;
	if (parts.lpszScheme != url.c_str() || url.compare(parts.dwSchemeLength, 3, L"://") != 0 ||
	    parts.lpszHostName != url.c_str() + host_at) {
		return false;
	}
	const size_t host_end = host_at + parts.dwHostNameLength;
	const size_t authority_end = std::min(url.find_first_of(L"/?#", host_at), url.size());
	// WinHttpConnect() would take port 0 for "the usual port".
	if (host_end > authority_end || parts.nPort == 0) {
		return false;
	}
	if (host_end != authority_end &&
	    url.substr(host_end, authority_end - host_end) != L":" + std::to_wstring(parts.nPort)) {
		return false;
	}

	std::wstring host = url.substr(host_at, parts.dwHostNameLength);
	for (wchar_t &c : host) {
		if (c >= L'A' && c <= L'Z') {
			c = static_cast<wchar_t>(c - L'A' + L'a');
		}
		if (!(c >= L'a' && c <= L'z') && !(c >= L'0' && c <= L'9') && c != L'-' && c != L'.') {
			return false;
		}
	}
	if (host.empty() || host.front() == L'.' || host.back() == L'.' || host.find(L"..") != std::wstring::npos) {
		return false;
	}

	out.https = parts.nScheme == INTERNET_SCHEME_HTTPS;
	out.host = host;
	out.port = parts.nPort;
	return true;
}

bool is_loopback(const UrlTarget &target)
{
	return target.host == L"127.0.0.1" || target.host == L"localhost";
}

bool is_github_host(const std::wstring &host)
{
	// Covers objects. and release-assets. too. parse_url() made sure that
	// there is a name in front of the dot.
	static const std::wstring kDownloads = L".githubusercontent.com";
	return host == L"api.github.com" || host == L"github.com" ||
	       (host.size() > kDownloads.size() &&
		host.compare(host.size() - kDownloads.size(), kDownloads.size(), kDownloads) == 0);
}

// Returns text in lower case if it is a SHA-256 in hex, or an empty string.
std::string as_hash(std::string text)
{
	if (text.size() != kHashDigits) {
		return {};
	}
	for (char &c : text) {
		if (c >= 'A' && c <= 'F') {
			c = static_cast<char>(c - 'A' + 'a');
		}
		if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) {
			return {};
		}
	}
	return text;
}

// Empty for missing fields and for fields of another type.
std::string get_text(obs_data_t *data, const char *name)
{
	const char *text = obs_data_get_string(data, name);
	return text ? text : "";
}

struct FileHandle {
	HANDLE handle = INVALID_HANDLE_VALUE;
	~FileHandle()
	{
		if (handle != INVALID_HANDLE_VALUE) {
			CloseHandle(handle);
		}
	}
};

struct Sha256 {
	BCRYPT_ALG_HANDLE algorithm = nullptr;
	BCRYPT_HASH_HANDLE hash = nullptr;
	~Sha256()
	{
		if (hash) {
			BCryptDestroyHash(hash);
		}
		if (algorithm) {
			BCryptCloseAlgorithmProvider(algorithm, 0);
		}
	}
};

} // namespace

bool parse_version(const std::string &text, SemVer &out)
{
	size_t pos = !text.empty() && (text[0] == 'v' || text[0] == 'V') ? 1 : 0;
	SemVer v;
	const auto dot = [&] {
		return pos < text.size() && text[pos++] == '.';
	};
	if (!read_number(text, pos, v.major) || !dot() || !read_number(text, pos, v.minor) || !dot() ||
	    !read_number(text, pos, v.patch) || pos != text.size()) {
		return false;
	}
	out = v;
	return true;
}

bool is_newer_version(const std::string &current, const std::string &candidate)
{
	SemVer a, b;
	return parse_version(current, a) && parse_version(candidate, b) &&
	       std::tie(b.major, b.minor, b.patch) > std::tie(a.major, a.minor, a.patch);
}

bool is_loopback_url(const std::wstring &url)
{
	UrlTarget target;
	return parse_url(url, target) && is_loopback(target);
}

bool is_allowed_update_url(const std::wstring &url, bool allow_loopback)
{
	UrlTarget target;
	if (!parse_url(url, target)) {
		return false;
	}
	if (allow_loopback && is_loopback(target)) {
		return true;
	}
	return target.https && target.port == INTERNET_DEFAULT_HTTPS_PORT && is_github_host(target.host);
}

bool parse_release_json(const std::string &json, ReleaseInfo &out)
{
	out = {};
	const OBSDataAutoRelease root = obs_data_create_from_json(json.c_str());
	if (!root || obs_data_get_bool(root, "draft") || obs_data_get_bool(root, "prerelease")) {
		return false;
	}
	ReleaseInfo release;
	release.tag_name = get_text(root, "tag_name");
	SemVer version;
	if (!parse_version(release.tag_name, version)) {
		return false;
	}
	release.version = to_text(version);
	release.html_url = get_text(root, "html_url");

	const OBSDataArrayAutoRelease assets = obs_data_get_array(root, "assets");
	const size_t count = assets ? obs_data_array_count(assets) : 0;
	for (size_t i = 0; i < count; ++i) {
		const OBSDataAutoRelease item = obs_data_array_item(assets, i);
		if (!item) {
			continue;
		}
		ReleaseAsset asset;
		asset.name = get_text(item, "name");
		asset.download_url = get_text(item, "browser_download_url");
		if (asset.name.empty() || asset.download_url.empty()) {
			continue;
		}
		const std::string digest = get_text(item, "digest");
		if (digest.rfind("sha256:", 0) == 0) {
			asset.digest_sha256 = as_hash(digest.substr(7));
		}
		asset.size = static_cast<uint64_t>(std::max(obs_data_get_int(item, "size"), 0LL));
		release.assets.push_back(std::move(asset));
	}
	out = std::move(release);
	return true;
}

bool select_release_assets(const ReleaseInfo &release, InstallKind kind, SelectedAssets &out)
{
	out = {};
	SemVer version;
	if (!parse_version(release.version, version)) {
		return false;
	}
	const std::string package =
		kPackagePrefix + to_text(version) + (kind == InstallKind::Installer ? "-setup.exe" : ".zip");
	const auto find = [&release](const std::string &name) {
		return std::find_if(release.assets.begin(), release.assets.end(), [&name](const ReleaseAsset &asset) {
			return asset.name == name && !asset.download_url.empty();
		});
	};
	const auto found = find(package);
	if (found == release.assets.end()) {
		return false;
	}
	out.package_asset = *found;
	const auto sums = find(kSumsName);
	if (sums != release.assets.end()) {
		out.sha256sums_url = sums->download_url;
	}
	return true;
}

std::string find_sha256_in_sums(const std::string &sums_text, const std::string &filename)
{
	if (filename.empty()) {
		return {};
	}
	// Some editors put a byte order mark in front.
	size_t pos = sums_text.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;
	while (pos < sums_text.size()) {
		const size_t end = std::min(sums_text.find('\n', pos), sums_text.size());
		std::string line = sums_text.substr(pos, end - pos);
		pos = end + 1;
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}
		if (line.size() <= kHashDigits) {
			continue;
		}
		size_t name_at = line.find_first_not_of(" \t", kHashDigits);
		if (name_at == kHashDigits || name_at == std::string::npos) {
			continue;
		}
		if (line[name_at] == '*') { // "binary file" mark of sha256sum
			++name_at;
		}
		const std::string hash = as_hash(line.substr(0, kHashDigits));
		if (!hash.empty() && line.compare(name_at, std::string::npos, filename) == 0) {
			return hash;
		}
	}
	return {};
}

bool compute_file_sha256(const std::filesystem::path &path, std::string &hex_out)
{
	hex_out.clear();
	// Not an ifstream: that would report a read error as the end of the file.
	FileHandle file;
	file.handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
				  FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (file.handle == INVALID_HANDLE_VALUE) {
		return false;
	}
	Sha256 sha;
	if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&sha.algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) ||
	    !BCRYPT_SUCCESS(BCryptCreateHash(sha.algorithm, &sha.hash, nullptr, 0, nullptr, 0, 0))) {
		return false;
	}
	std::vector<UCHAR> buffer(64 * 1024);
	for (;;) {
		DWORD size = 0;
		if (!ReadFile(file.handle, buffer.data(), static_cast<DWORD>(buffer.size()), &size, nullptr)) {
			return false;
		}
		if (size == 0) {
			break;
		}
		if (!BCRYPT_SUCCESS(BCryptHashData(sha.hash, buffer.data(), size, 0))) {
			return false;
		}
	}
	UCHAR digest[kHashDigits / 2];
	if (!BCRYPT_SUCCESS(BCryptFinishHash(sha.hash, digest, sizeof(digest), 0))) {
		return false;
	}
	for (const UCHAR byte : digest) {
		hex_out += "0123456789abcdef"[byte >> 4];
		hex_out += "0123456789abcdef"[byte & 15];
	}
	return true;
}

} // namespace ofgs
