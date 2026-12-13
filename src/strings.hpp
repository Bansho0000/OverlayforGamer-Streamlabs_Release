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

#include <string>

namespace ofgs {

enum class Language { Japanese, English };

// Setting values: "auto" (follow Windows), "ja-JP", "en-US".
void set_language(const std::string &setting);
Language language();
const char *locale_name(); // of the current language, as libobs expects it

// Every text of this app, in both languages. Texts that belong to the overlay
// (settings, error messages) come from the plugin's own locale files.
struct Text {
	const wchar_t *ja;
	const wchar_t *en;

	const wchar_t *get() const { return language() == Language::Japanese ? ja : en; }
	std::wstring str() const { return get(); }
};

namespace text {

inline constexpr Text kAppTitle = {L"Overlay for Gamer（Streamlabs用）", L"Overlay for Gamer for Streamlabs"};

// tabs
inline constexpr Text kOverlay = {L"入力表示", L"Input Overlay"};
inline constexpr Text kHistory = {L"入力履歴", L"Input History"};
inline constexpr Text kApp = {L"アプリの設定", L"App Settings"};

inline constexpr Text kSendOverlay = {L"この入力表示を Streamlabs に送る", L"Send this input overlay to Streamlabs"};
inline constexpr Text kSendHistory = {L"この入力履歴を Streamlabs に送る", L"Send this input history to Streamlabs"};
inline constexpr Text kHowToOverlay = {
	L"Streamlabs で「ソースを追加」→「Spout2 のキャプチャ」を追加すると映ります。\n"
	L"配信中は、このアプリを開いたままにしてください（最小化してもかまいません）。",
	L"In Streamlabs, choose \"Add Source\", then \"Spout2 capture\".\n"
	L"Keep this app open while you stream. Minimizing it is fine.",
};
inline constexpr Text kHowToHistory = {
	L"Streamlabs で「Spout2 のキャプチャ」をもう 1 つ追加し、\n"
	L"その設定の「Spout Senders」で「Overlay for Gamer - History」を選んでください。",
	L"In Streamlabs, add a second \"Spout2 capture\" source and set its\n"
	L"\"Spout Senders\" option to \"Overlay for Gamer - History\".",
};

// status line
inline constexpr Text kNotSending = {L"送信していません", L"Not sending"};
inline constexpr Text kSending = {L"送信中：", L"Sending: "};
inline constexpr Text kPerSecondBefore = {L"、毎秒 ", L", "};
inline constexpr Text kPerSecondAfter = {L" 枚", L" frames per second"};
inline constexpr Text kHistoryHint = {L"（ボタンを押すと絵が出ます）", L" (appears when you press buttons)"};
inline constexpr Text kNoPicture = {
	L"送る絵がありません（スキンを選び直してください）",
	L"Nothing to send. Choose another skin.",
};
inline constexpr Text kTooLarge = {
	L"絵が大きすぎて送れません（「大きさ」や「最大表示数」を小さくしてください）",
	L"The picture is too large to send. Lower \"Scale\" or \"Max Entries\".",
};
inline constexpr Text kSendFailed = {
	L"映像を送れていません（アプリを起動し直してください）",
	L"The picture is not being sent. Restart this app.",
};
inline constexpr Text kTurnOnHint = {
	L"上のスイッチをオンにすると、ここでスキンや大きさを選べます。",
	L"Turn on the switch above to choose a skin, size and more here.",
};

// controls
inline constexpr Text kPreview = {L"プレビュー", L"Preview"};
inline constexpr Text kNotFoundSuffix = {L"（見つかりません）", L" (not found)"};

// app settings
inline constexpr Text kLanguage = {L"言語 (Language)", L"Language"};
inline constexpr Text kTheme = {L"画面の色", L"Theme"};
inline constexpr Text kMatchWindows = {L"Windows に合わせる", L"Match Windows"};
inline constexpr Text kLight = {L"ライト", L"Light"};
inline constexpr Text kDark = {L"ダーク", L"Dark"};
inline constexpr Text kOpenDataFolder = {L"設定とログのフォルダを開く", L"Open Settings and Log Folder"};
inline constexpr Text kVersion = {L"バージョン ", L"Version "};
inline constexpr Text kSavedAutomatically = {L"設定は自動で保存されます。", L"Settings are saved automatically."};

// errors
inline constexpr Text kVideoFailed = {
	L"映像の準備に失敗しました。グラフィックボードのドライバーを更新すると直ることがあります。",
	L"Could not prepare the graphics. Updating your graphics driver may help.",
};
inline constexpr Text kPluginFailed = {
	L"overlay-for-gamer.dll を読み込めませんでした。アプリを入れ直してください。",
	L"Could not load overlay-for-gamer.dll. Please reinstall this app.",
};
inline constexpr Text kSendStartFailed = {
	L"映像の送信を始められませんでした。アプリを起動し直してください。",
	L"Could not start sending. Please restart this app.",
};
inline constexpr Text kWindowFailed = {L"画面を作れませんでした。", L"Could not create the window."};
inline constexpr Text kLog = {L"ログ：", L"Log: "};

} // namespace text

// The plugin's skins only have Japanese names. In English this makes a name
// from the skin or colour id, e.g. "fps-wide-liquid-glass" becomes
// "Keyboard + Mouse Wide (Liquid Glass)". Names that are already readable in
// English, and everything while the app is in Japanese, stay as they are.
std::wstring skin_display_name(const std::string &id, const std::string &name);
std::wstring color_display_name(const std::string &id, const std::string &name);

} // namespace ofgs
