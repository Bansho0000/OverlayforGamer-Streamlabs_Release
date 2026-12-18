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

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ofgs {

// The decisions of the auto update that need no network: which version is
// newer, which URL may be contacted and whether a downloaded file is genuine.

// Where the releases are published.
inline constexpr const wchar_t *kUpdateOwner = L"Bansho0000";
inline constexpr const wchar_t *kUpdateRepo = L"OverlayforGamer-Streamlabs_Release";

struct SemVer {
	int major = 0;
	int minor = 0;
	int patch = 0;
};

// Accepts exactly "X.Y.Z", with an optional "v" or "V" in front. Anything else,
// including leading zeros and numbers too large for int, returns false.
bool parse_version(const std::string &text, SemVer &out);

// False if one of the two is not a version.
bool is_newer_version(const std::string &current, const std::string &candidate);

// http or https to exactly "127.0.0.1" or "localhost", on any port.
bool is_loopback_url(const std::wstring &url);

// Must be asked before every connection, also for each redirect. Only GitHub's
// hosts over https on port 443; allow_loopback (tests) adds is_loopback_url().
// The answer holds for the host WinHttpCrackUrl() finds in the same string.
bool is_allowed_update_url(const std::wstring &url, bool allow_loopback = false);

struct ReleaseAsset {
	std::string name;
	std::string download_url;  // as received: check it with is_allowed_update_url()
	std::string digest_sha256; // 64 lower case hex digits, or empty
	uint64_t size = 0;         // 0 if unknown
};

struct ReleaseInfo {
	std::string version; // "X.Y.Z"
	std::string tag_name;
	std::string html_url; // as received
	std::vector<ReleaseAsset> assets;
};

// Reads the answer of the GitHub API. Returns false for drafts, prereleases,
// tags that are not a version and anything that is not a release.
bool parse_release_json(const std::string &json, ReleaseInfo &out);

enum class InstallKind { Installer, Portable };

struct SelectedAssets {
	ReleaseAsset package_asset; // -setup.exe or .zip
	std::string sha256sums_url; // empty if the release has no SHA256SUMS.txt
};

// Returns false if the release has no package for this kind of installation.
// The name of the chosen package is always the one built from the version, so
// it is safe to use as a file name.
bool select_release_assets(const ReleaseInfo &release, InstallKind kind, SelectedAssets &out);

// The hash of filename in lower case, or an empty string if it is not listed.
std::string find_sha256_in_sums(const std::string &sums_text, const std::string &filename);

// hex_out becomes 64 lower case hex digits, or empty if the file cannot be read
// to its end. Nobody else may have the file open for writing.
bool compute_file_sha256(const std::filesystem::path &path, std::string &hex_out);

} // namespace ofgs
