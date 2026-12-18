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

#include "main-window.hpp"

#include "obs-host.hpp"
#include "resource.h"
#include "strings.hpp"
#include "text.hpp"
#include "theme.hpp"
#include "widgets.hpp"

#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <string>

namespace ofgs {

namespace {

constexpr UINT_PTR kStatusTimer = 1;
constexpr UINT kStatusMs = 1000;
constexpr UINT kMsgUpdateState = WM_APP + 1; // posted by the updater

constexpr int kWidth = 640;
constexpr int kHeight = 800;
constexpr int kMinWidth = 480;
constexpr int kMinHeight = 400;

constexpr int kMargin = 16;
constexpr int kTabHeight = 42;
constexpr int kBannerHeight = 44; // taller if the text needs several lines
constexpr int kHeaderHeight = 70; // switch and status line
constexpr int kFooterHeight = 60;
constexpr int kButtonHeight = 30;
constexpr int kMinButtonWidth = 96;
constexpr int kMinPreviewHeight = 90; // no preview if there is less room
constexpr int kMaxPreviewHeight = 360;

// For the Enter key, which Windows reports with the id of the focused button.
constexpr LONG_PTR kUpdatePrimaryId = 100;
constexpr LONG_PTR kUpdateSecondaryId = 101;
constexpr LONG_PTR kOkId = 102;
constexpr LONG_PTR kCancelId = 103;

UpdateMode to_update_mode(const std::string &setting)
{
	if (setting == AppSettings::kUpdateOff) {
		return UpdateMode::Off;
	}
	return setting == AppSettings::kUpdateAuto ? UpdateMode::Auto : UpdateMode::Notify;
}

} // namespace

MainWindow::MainWindow(std::vector<Channel *> channels, AppSettings &app, std::wstring data_dir,
		       UpdateOptions update_options)
	: channels_(std::move(channels)),
	  app_(app),
	  data_dir_(std::move(data_dir)),
	  update_options_(std::move(update_options)),
	  just_updated_(update_options_.just_updated)
{
}

MainWindow::~MainWindow()
{
	updater_.reset(); // it posts messages to the window
	if (hwnd_) {
		SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
		DestroyWindow(hwnd_);
	}
	if (font_) {
		DeleteObject(font_);
	}
	obs_data_release(snapshot_);
}

bool MainWindow::create(HINSTANCE instance, int show_command)
{
	INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_STANDARD_CLASSES | ICC_TAB_CLASSES | ICC_BAR_CLASSES};
	InitCommonControlsEx(&controls);
	dpi_ = static_cast<int>(GetDpiForSystem());
	update_theme(app_.theme());

	const auto icon = [instance](int metric) {
		const int size = GetSystemMetrics(metric);
		return static_cast<HICON>(
			LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, size, size, LR_SHARED));
	};
	WNDCLASSEXW wc = {sizeof(wc)};
	wc.lpfnWndProc = window_proc;
	wc.hInstance = instance;
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.hIcon = icon(SM_CXICON);
	wc.hIconSm = icon(SM_CXSMICON);
	wc.lpszClassName = kMainWindowClass;
	RegisterClassExW(&wc);

	RECT work = {};
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
	const int height = std::min(px(kHeight), static_cast<int>(work.bottom - work.top));
	hwnd_ = CreateWindowExW(WS_EX_CONTROLPARENT, kMainWindowClass, text::kAppTitle.get(),
				WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, px(kWidth), height,
				nullptr, nullptr, instance, nullptr);
	if (!hwnd_) {
		return false;
	}
	color_title_bar(hwnd_);

	font_ = CreateFontW(-px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
			    CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
	tabs_ = add_child(WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS);
	TabCtrl_SetPadding(tabs_, px(16), px(5));
	for (size_t i = 0; i <= channels_.size(); ++i) {
		TCITEMW item = {};
		TabCtrl_InsertItem(tabs_, static_cast<int>(i), &item); // show_texts adds the title
	}
	set_widget(tabs_, Widget::Tabs, dpi_);
	update_text_ = add_child(L"STATIC", L"", SS_NOPREFIX);
	update_primary_ = add_child(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON);
	update_secondary_ = add_child(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON);
	SetWindowLongPtrW(update_primary_, GWLP_ID, kUpdatePrimaryId);
	SetWindowLongPtrW(update_secondary_, GWLP_ID, kUpdateSecondaryId);
	for (HWND button : {update_primary_, update_secondary_}) {
		set_widget(button, Widget::Button, dpi_, true);
	}
	enabled_ = add_child(L"BUTTON", L"", WS_TABSTOP | BS_AUTOCHECKBOX);
	set_widget(enabled_, Widget::Switch, dpi_);
	status_ = add_child(L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS);
	preview_.create(hwnd_);
	if (!panel_.create(hwnd_, font_, dpi_)) {
		return false;
	}
	how_to_ = add_child(L"STATIC", L"", SS_NOPREFIX);
	ok_ = add_child(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON);
	cancel_ = add_child(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON);
	SetWindowLongPtrW(ok_, GWLP_ID, kOkId);
	SetWindowLongPtrW(cancel_, GWLP_ID, kCancelId);
	for (HWND button : {ok_, cancel_}) {
		set_widget(button, Widget::Button, dpi_);
	}

	panel_.on_changed = [this] {
		update_ok_cancel();
		if (on_changed) {
			on_changed();
		}
	};
	SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
	show_texts();
	select_tab(0);
	ShowWindow(panel_.hwnd(), SW_SHOW);
	SetTimer(hwnd_, kStatusTimer, kStatusMs, nullptr);
	if (!restore_placement(show_command)) {
		ShowWindow(hwnd_, show_command);
	}
	start_updater();
	return true;
}

HWND MainWindow::add_child(const wchar_t *cls, const wchar_t *text, DWORD style)
{
	HWND child = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd_, nullptr,
				     GetModuleHandleW(nullptr), nullptr);
	SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
	return child;
}

// ---- window position ------------------------------------------------------

bool MainWindow::restore_placement(int show_command)
{
	WINDOWPLACEMENT placement = {sizeof(placement)};
	bool maximized = false;
	// The screen it was on may be gone.
	if (!app_.window(placement.rcNormalPosition, maximized, dpi_) ||
	    !MonitorFromRect(&placement.rcNormalPosition, MONITOR_DEFAULTTONULL)) {
		return false;
	}
	const bool normal = show_command == SW_SHOWNORMAL || show_command == SW_SHOWDEFAULT;
	placement.showCmd = static_cast<UINT>(normal && maximized ? SW_SHOWMAXIMIZED : show_command);
	return SetWindowPlacement(hwnd_, &placement) != FALSE;
}

void MainWindow::remember_placement()
{
	WINDOWPLACEMENT placement = {sizeof(placement)};
	if (GetWindowPlacement(hwnd_, &placement)) {
		const bool maximized =
			placement.showCmd == SW_SHOWMAXIMIZED ||
			(placement.showCmd == SW_SHOWMINIMIZED && (placement.flags & WPF_RESTORETOMAXIMIZED));
		app_.set_window(placement.rcNormalPosition, maximized, dpi_);
	}
}

// ---- contents -------------------------------------------------------------

// Texts that do not depend on the selected tab.
void MainWindow::show_texts()
{
	SetWindowTextW(hwnd_, text::kAppTitle.get());
	SetWindowTextW(preview_.hwnd(), text::kPreview.get());
	for (size_t i = 0; i <= channels_.size(); ++i) {
		const Text &title = i < channels_.size() ? channels_[i]->info().title : text::kApp;
		TCITEMW item = {};
		item.mask = TCIF_TEXT;
		item.pszText = const_cast<wchar_t *>(title.get());
		TabCtrl_SetItem(tabs_, static_cast<int>(i), &item);
	}
	InvalidateRect(tabs_, nullptr, FALSE);
	SetWindowTextW(ok_, text::kOkButton.get());
	SetWindowTextW(cancel_, text::kCancelButton.get());
	show_banner();
}

void MainWindow::select_tab(size_t index)
{
	selected_ = index;
	TabCtrl_SetCurSel(tabs_, static_cast<int>(index));
	const Channel *channel = current();
	if (!channel) {
		panel_.attach(app_content());
	} else if (channel->source()) {
		attach_source(channel->source());
	} else {
		panel_.detach(text::kTurnOnHint.get());
	}
	show_current();
}

// Like opening OBS's properties window: the settings are copied for Cancel.
// Leaving the tab (or the app) without OK or Cancel keeps the changes, as
// the app has always done: the plugin confirms them when the panel lets go of
// its property list.
void MainWindow::attach_source(obs_source_t *source)
{
	panel_.attach(source);
	obs_data_t *settings = obs_source_get_settings(source);
	obs_data_release(snapshot_);
	snapshot_ = obs_data_create();
	obs_data_apply(snapshot_, settings);
	const char *json = obs_data_get_json(settings);
	snapshot_json_ = json ? json : "";
	obs_data_release(settings);
	update_ok_cancel();
}

// OK and Cancel can be pressed when the settings differ from the copy.
void MainWindow::update_ok_cancel()
{
	const Channel *channel = current();
	bool changed = false;
	if (channel && channel->source() && snapshot_) {
		obs_data_t *settings = obs_source_get_settings(channel->source());
		const char *json = obs_data_get_json(settings);
		changed = snapshot_json_ != (json ? json : "");
		obs_data_release(settings);
	}
	for (HWND button : {ok_, cancel_}) {
		if ((IsWindowEnabled(button) != FALSE) != changed) {
			if (!changed && GetFocus() == button) {
				SetFocus(tabs_);
			}
			EnableWindow(button, changed);
		}
	}
}

// keep: OK. Otherwise Cancel, which does what OBS's Cancel does: the settings
// become the copy again. Then the property list goes away, which tells the
// plugin to confirm (or, after Cancel, to drop) its draft and to end its
// edit mode, and the tab is opened anew.
void MainWindow::finish_changes(bool keep)
{
	Channel *channel = current();
	if (!channel || !channel->source() || !snapshot_) {
		return;
	}
	obs_source_t *source = channel->source();
	panel_.commit_edit();
	if (!keep) {
		obs_data_t *settings = obs_source_get_settings(source);
		obs_data_clear(settings);
		obs_data_release(settings);
		obs_source_update(source, snapshot_);
	}
	panel_.detach();
	attach_source(source);
	if (on_changed) {
		on_changed();
	}
}

// Everything around the list of settings.
void MainWindow::show_current()
{
	const Channel *channel = current();
	if (channel) {
		SetWindowTextW(enabled_, channel->info().send_label.get());
		Button_SetCheck(enabled_, channel->enabled() ? BST_CHECKED : BST_UNCHECKED);
		SetWindowTextW(how_to_, channel->info().how_to_add.get());
	} else {
		const std::wstring version =
			text::kVersion.str() + OFGS_VERSION + L"\n" + text::kSavedAutomatically.get();
		SetWindowTextW(how_to_, version.c_str());
	}
	ShowWindow(enabled_, channel ? SW_SHOW : SW_HIDE);
	ShowWindow(status_, channel ? SW_SHOW : SW_HIDE);
	last_time_ = 0;
	update_status();
	preview_.show(channel ? channel->sender() : nullptr, channel ? channel->source() : nullptr);
	layout();
}

PanelContent MainWindow::app_content()
{
	PanelContent content;
	content.settings = app_.data();
	content.apply = [this] {
		apply_app_settings();
	};
	content.properties = [this] {
		const auto add_list = [](obs_properties_t *properties, const char *name, const Text &label) {
			return obs_properties_add_list(properties, name, narrow(label.get()).c_str(),
						       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
		};
		const auto add_item = [](obs_property_t *list, const wchar_t *label, const char *value) {
			obs_property_list_add_string(list, narrow(label).c_str(), value);
		};
		obs_properties_t *properties = obs_properties_create();
		obs_property_t *languages = add_list(properties, AppSettings::kLanguage, text::kLanguage);
		add_item(languages, text::kMatchWindows.get(), AppSettings::kAuto);
		add_item(languages, L"日本語", "ja-JP");
		add_item(languages, L"English", "en-US");

		obs_property_t *themes = add_list(properties, AppSettings::kTheme, text::kTheme);
		add_item(themes, text::kMatchWindows.get(), AppSettings::kAuto);
		add_item(themes, text::kLight.get(), "light");
		add_item(themes, text::kDark.get(), "dark");

		add_update_properties(properties);

		const auto open_folder = [](obs_properties_t *, obs_property_t *, void *param) {
			auto *self = static_cast<MainWindow *>(param);
			self->wait_for([self] {
				ShellExecuteW(self->hwnd_, L"open", self->data_dir_.c_str(), nullptr, nullptr,
					      SW_SHOWNORMAL);
			});
			return false;
		};
		obs_properties_add_button2(properties, "open_data_folder", narrow(text::kOpenDataFolder.get()).c_str(),
					   open_folder, this);
		return properties;
	};
	return content;
}

void MainWindow::apply_app_settings()
{
	const Language before = language();
	set_language(app_.language());
	if (language() != before) {
		set_obs_locale(locale_name());
		for (Channel *channel : channels_) {
			channel->reload_skin();
		}
		show_texts();
		show_current();
		panel_.reload();
	}
	apply_theme();
	if (updater_) {
		updater_->set_mode(to_update_mode(app_.update_mode()));
	}
}

void MainWindow::apply_theme()
{
	if (update_theme(app_.theme())) {
		color_title_bar(hwnd_);
		panel_.recolor();
		recolor_widget(update_primary_, Widget::Button);
		recolor_widget(update_secondary_, Widget::Button);
		recolor_widget(ok_, Widget::Button);
		recolor_widget(cancel_, Widget::Button);
		update_status(); // its colour
		RedrawWindow(hwnd_, nullptr, nullptr, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
	}
}

void MainWindow::toggle_current()
{
	Channel &channel = *current();
	const bool enable = Button_GetCheck(enabled_) == BST_CHECKED;
	panel_.detach(); // the source and the sender may go away
	preview_.show(nullptr);
	if (!channel.set_enabled(enable)) {
		wait_for([this] {
			MessageBoxW(hwnd_, text::kSendStartFailed.get(), text::kAppTitle.get(), MB_ICONERROR);
		});
	}
	select_tab(selected_);
	if (on_changed) {
		on_changed();
	}
}

void MainWindow::update_status()
{
	if (!current()) {
		return;
	}
	std::wstring text = L"● ";
	COLORREF color = palette().bad;
	const OverlaySender *sender = current()->sender();
	if (!sender) {
		text = L"○ " + text::kNotSending.str();
		color = palette().quiet;
		last_time_ = 0;
	} else {
		const uint64_t frames = sender->frames_sent();
		const ULONGLONG now = GetTickCount64();
		switch (sender->state()) {
		case SendState::Sending:
			text += text::kSending.str() + std::to_wstring(sender->width()) + L" × " +
				std::to_wstring(sender->height());
			if (last_time_ != 0 && now > last_time_) {
				const uint64_t elapsed = now - last_time_;
				text += text::kPerSecondBefore.str() +
					std::to_wstring(((frames - last_frames_) * 1000 + elapsed / 2) / elapsed) +
					text::kPerSecondAfter.get();
			}
			text += current()->info().sending_hint.get();
			color = palette().good;
			break;
		case SendState::NoPicture:
			text += text::kNoPicture.get();
			break;
		case SendState::TooLarge:
			text += text::kTooLarge.get();
			break;
		case SendState::Failed:
			text += text::kSendFailed.get();
			break;
		}
		last_frames_ = frames;
		last_time_ = now;
	}

	wchar_t shown[256];
	GetWindowTextW(status_, shown, 256);
	if (text != shown || color != status_color_) {
		status_color_ = color;
		SetWindowTextW(status_, text.c_str());
		InvalidateRect(status_, nullptr, TRUE);
	}
}

void MainWindow::update_preview()
{
	preview_.set_active(!IsIconic(hwnd_) && (GetWindowLongPtrW(preview_.hwnd(), GWL_STYLE) & WS_VISIBLE));
}

void MainWindow::layout()
{
	RECT client;
	GetClientRect(hwnd_, &client);
	const int width = client.right;
	const int left = px(kMargin);
	const int inner = std::max(width - 2 * left, 0);
	const Channel *channel = current();

	int y = px(kTabHeight);
	MoveWindow(tabs_, 0, 0, width, y, TRUE);
	const int banner_before = std::exchange(banner_height_, layout_banner(y, width));
	y += banner_height_;
	if (channel) {
		const int switch_width = std::min(inner, widget_width(enabled_, Widget::Switch, dpi_));
		MoveWindow(enabled_, left, y + px(10), switch_width, px(26), TRUE);
		MoveWindow(status_, left, y + px(42), inner, px(22), TRUE);
		y += px(kHeaderHeight);
	} else {
		y += px(8);
	}
	footer_top_ = std::max(static_cast<int>(client.bottom) - px(kFooterHeight), y);

	// OK and Cancel at the bottom right of the settings.
	const bool with_buttons = channel && channel->source();
	int bottom = footer_top_;
	if (with_buttons) {
		const int button_w = std::max({widget_width(ok_, Widget::Button, dpi_),
					       widget_width(cancel_, Widget::Button, dpi_), px(kMinButtonWidth)});
		const int button_y = std::max(footer_top_ - px(kButtonHeight + 10), y);
		MoveWindow(cancel_, width - left - button_w, button_y, button_w, px(kButtonHeight), TRUE);
		MoveWindow(ok_, width - left - 2 * button_w - px(8), button_y, button_w, px(kButtonHeight), TRUE);
		bottom = std::max(button_y - px(6), y);
	}
	ShowWindow(ok_, with_buttons ? SW_SHOWNA : SW_HIDE);
	ShowWindow(cancel_, with_buttons ? SW_SHOWNA : SW_HIDE);

	const int preview_height = std::min((bottom - y) * 2 / 5, px(kMaxPreviewHeight));
	const bool with_preview = channel && channel->sender() && preview_height >= px(kMinPreviewHeight);
	if (with_preview) {
		MoveWindow(preview_.hwnd(), left, y, inner, preview_height, TRUE);
		y += preview_height + px(4);
	}
	ShowWindow(preview_.hwnd(), with_preview ? SW_SHOWNA : SW_HIDE);
	update_preview();

	MoveWindow(panel_.hwnd(), 0, y, width, std::max(bottom - y, 0), TRUE);
	MoveWindow(how_to_, left, footer_top_ + px(10), inner, px(kFooterHeight - 14), TRUE);
	// With the banner the controls move over each other, which leaves traces.
	const UINT children = banner_height_ != banner_before ? RDW_ALLCHILDREN : 0;
	RedrawWindow(hwnd_, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | children);
}

// ---- updates of the app ---------------------------------------------------

void MainWindow::start_updater()
{
	updater_ = std::make_unique<Updater>(hwnd_, kMsgUpdateState, data_dir_, OFGS_VERSION,
					     update_options_.test_endpoint);
	updater_->set_mode(to_update_mode(app_.update_mode()));
	if (!update_options_.just_updated) { // otherwise a wrong version number would update forever
		updater_->check_on_startup();
	}
}

void MainWindow::on_update_state()
{
	if (!updater_ || waiting_) {
		return;
	}
	const UpdateSnapshot before = std::exchange(update_, updater_->snapshot());
	if (update_.state != UpdateState::Idle) {
		just_updated_ = false;
	}
	show_banner();
	// Not for every percent of a download.
	if (!current() && (update_.state != before.state || update_.latest_version != before.latest_version)) {
		panel_.reload();
	}
	if (update_.state == UpdateState::ReadyToApply) {
		close_for_update();
	}
}

void MainWindow::close_for_update()
{
	pending_update_ = updater_->take_pending_update();
	if (!pending_update_) {
		return; // cancelled at the last moment
	}
	remember_placement();
	if (on_changed) {
		on_changed();
	}
	DestroyWindow(hwnd_);
}

// For calls that handle messages until they are done. The news of the updater
// have to wait: they may close the window or replace the button that was clicked.
void MainWindow::wait_for(const std::function<void()> &call)
{
	waiting_ = true;
	call();
	waiting_ = false;
	PostMessageW(hwnd_, kMsgUpdateState, 0, 0);
}

void MainWindow::add_update_properties(obs_properties_t *properties)
{
	const bool off = app_.update_mode() == AppSettings::kUpdateOff;
	obs_property_t *modes = obs_properties_add_list(properties, AppSettings::kUpdateMode,
							narrow(text::kUpdateMode.get()).c_str(), OBS_COMBO_TYPE_LIST,
							OBS_COMBO_FORMAT_STRING);
	const std::pair<const Text &, const char *> choices[] = {
		{text::kUpdateModeNotify, AppSettings::kUpdateNotify},
		{text::kUpdateModeAuto, AppSettings::kUpdateAuto},
		{text::kUpdateModeOff, AppSettings::kUpdateOff},
	};
	for (const auto &[label, value] : choices) {
		obs_property_list_add_string(modes, narrow(label.get()).c_str(), value);
	}

	std::wstring status;
	bool busy = false;
	switch (off ? UpdateState::Disabled : update_.state) {
	case UpdateState::Idle:
		break;
	case UpdateState::Disabled:
		status = text::kUpdateStatusOff.get();
		break;
	case UpdateState::Checking:
		status = text::kUpdateStatusChecking.get();
		busy = true;
		break;
	case UpdateState::UpToDate:
		status = text::kUpdateStatusUpToDate.get();
		break;
	case UpdateState::Available:
		status = text::kUpdateAvailableBefore.str() + widen(update_.latest_version) +
			 text::kUpdateAvailableAfter.get();
		break;
	case UpdateState::Downloading:
		status = text::kBannerDownloadingUnknown.get();
		busy = true;
		break;
	case UpdateState::Verifying:
		status = text::kBannerVerifying.get();
		busy = true;
		break;
	case UpdateState::ReadyToApply:
		status = text::kBannerApplying.get();
		busy = true;
		break;
	case UpdateState::Error:
		status = update_.error->get();
		break;
	}
	if (!status.empty()) {
		obs_property_t *info = obs_properties_add_text(properties, "update_status_info", narrow(status).c_str(),
							       OBS_TEXT_INFO);
		if (!off && update_.state == UpdateState::Error) {
			obs_property_text_set_info_type(info, OBS_TEXT_INFO_ERROR);
		}
	}

	const auto check_now = [](obs_properties_t *, obs_property_t *, void *param) {
		auto *self = static_cast<MainWindow *>(param);
		self->banner_dismissed_ = false;
		self->updater_->check_now();
		return false;
	};
	obs_property_t *button = obs_properties_add_button2(
		properties, "check_update_now", narrow(text::kCheckUpdateNow.get()).c_str(), check_now, this);
	obs_property_set_enabled(button, !off && !busy);
}

void MainWindow::show_banner()
{
	std::wstring text;
	const Text *primary = nullptr;
	const Text *secondary = nullptr;
	switch (update_.state) {
	case UpdateState::Available:
		text = text::kBannerAvailableBefore.str() + widen(update_.latest_version) +
		       text::kBannerAvailableAfter.get();
		primary = &text::kUpdateButton;
		secondary = &text::kLaterButton;
		break;
	case UpdateState::Downloading:
		text = update_.progress_percent < 0
			       ? text::kBannerDownloadingUnknown.str()
			       : text::kBannerDownloadingBefore.str() + std::to_wstring(update_.progress_percent) +
					 text::kBannerDownloadingAfter.get();
		secondary = &text::kCancelButton;
		break;
	case UpdateState::Verifying:
		text = text::kBannerVerifying.get();
		secondary = &text::kCancelButton;
		break;
	case UpdateState::ReadyToApply:
		text = text::kBannerApplying.get();
		break;
	case UpdateState::Error:
		text = update_.error->get();
		secondary = &text::kCloseButton;
		break;
	default:
		if (just_updated_) {
			text = text::kBannerUpdatedBefore.str() + OFGS_VERSION + text::kBannerUpdatedAfter.get();
			secondary = &text::kCloseButton;
		}
		break;
	}
	if (banner_dismissed_) { // until the user starts something new
		text.clear();
		primary = secondary = nullptr;
	}

	wchar_t shown[256];
	GetWindowTextW(update_text_, shown, 256);
	if (text != shown) {
		SetWindowTextW(update_text_, text.c_str());
	}
	ShowWindow(update_text_, text.empty() ? SW_HIDE : SW_SHOWNA);
	show_banner_button(update_primary_, primary);
	show_banner_button(update_secondary_, secondary);

	if (IsIconic(hwnd_)) {
		return; // laid out when the window comes back
	}
	RECT client;
	GetClientRect(hwnd_, &client);
	if (layout_banner(px(kTabHeight), client.right) != banner_height_) {
		layout();
	}
}

// Without a label the button is hidden.
void MainWindow::show_banner_button(HWND button, const Text *label)
{
	if (!label) {
		if (GetFocus() == button) {
			SetFocus(GetNextDlgTabItem(hwnd_, button, FALSE));
		}
		ShowWindow(button, SW_HIDE);
		return;
	}
	wchar_t shown[64];
	GetWindowTextW(button, shown, 64);
	if (label->str() != shown) {
		SetWindowTextW(button, label->get());
	}
	ShowWindow(button, SW_SHOWNA);
}

// Returns the height of the banner, 0 if it is hidden.
int MainWindow::layout_banner(int top, int width)
{
	const auto visible = [](HWND control) {
		return (GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) != 0;
	};
	if (!visible(update_text_)) {
		return 0;
	}
	// All buttons are about as wide, so that a double click on one does not hit
	// the one that replaces its neighbour.
	const auto button_width = [this, &visible](HWND button) {
		return visible(button) ? std::max(widget_width(button, Widget::Button, dpi_), px(kMinButtonWidth)) : 0;
	};
	const int primary = button_width(update_primary_);
	const int secondary = button_width(update_secondary_);
	int right = width - px(kMargin);
	const int secondary_x = right - secondary;
	right = secondary_x - (secondary ? px(8) : 0);
	const int primary_x = right - primary;
	right = primary_x - (primary ? px(8) : 0);

	wchar_t text[256];
	GetWindowTextW(update_text_, text, 256);
	const int left = px(kMargin);
	RECT box = {0, 0, std::max(right - left, 1), 0};
	HDC dc = GetDC(hwnd_);
	HGDIOBJ old = SelectObject(dc, font_);
	DrawTextW(dc, text, -1, &box, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
	SelectObject(dc, old);
	ReleaseDC(hwnd_, dc);

	const int height = std::max(static_cast<int>(box.bottom) + px(16), px(kBannerHeight));
	const int button_y = top + (height - px(kButtonHeight)) / 2;
	SetWindowPos(update_text_, nullptr, left, top + (height - box.bottom) / 2, std::max(right - left, 0),
		     box.bottom,
		     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS); // its lines may break elsewhere now
	MoveWindow(update_primary_, primary_x, button_y, primary, px(kButtonHeight), TRUE);
	MoveWindow(update_secondary_, secondary_x, button_y, secondary, px(kButtonHeight), TRUE);
	return height;
}

void MainWindow::banner_clicked(HWND button)
{
	// What the button said when it was clicked counts.
	const bool downloading = update_.state == UpdateState::Downloading || update_.state == UpdateState::Verifying;
	if (button == update_primary_) {
		updater_->start_download();
	} else if (downloading) {
		updater_->cancel();
	} else {
		banner_dismissed_ = true;
		show_banner();
	}
}

// ---- messages -------------------------------------------------------------

bool MainWindow::handle_key(const MSG &message)
{
	if (message.message != WM_KEYDOWN || message.wParam != VK_TAB || GetKeyState(VK_CONTROL) >= 0) {
		return false;
	}
	const size_t count = channels_.size() + 1;
	select_tab((selected_ + (GetKeyState(VK_SHIFT) < 0 ? count - 1 : 1)) % count);
	SetFocus(tabs_); // the control that had it may be gone
	return true;
}

LRESULT MainWindow::handle(UINT message, WPARAM wparam, LPARAM lparam)
{
	switch (message) {
	case WM_SIZE:
		if (wparam != SIZE_MINIMIZED) {
			layout();
		}
		update_preview();
		return 0;
	case WM_GETMINMAXINFO: {
		auto *info = reinterpret_cast<MINMAXINFO *>(lparam);
		info->ptMinTrackSize = {px(kMinWidth), px(kMinHeight)};
		return 0;
	}
	case WM_ERASEBKGND: {
		RECT box;
		GetClientRect(hwnd_, &box);
		FillRect(reinterpret_cast<HDC>(wparam), &box, window_brush());
		return 1;
	}
	case WM_PAINT: {
		PAINTSTRUCT paint;
		HDC dc = BeginPaint(hwnd_, &paint);
		RECT line;
		GetClientRect(hwnd_, &line);
		RECT banner = line;
		banner.top = px(kTabHeight);
		banner.bottom = banner.top + banner_height_;
		FillRect(dc, &banner, field_brush());
		SetDCBrushColor(dc, palette().line);
		banner.top = banner.bottom - std::min(banner_height_, 1);
		FillRect(dc, &banner, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		line.top = footer_top_;
		line.bottom = line.top + 1;
		FillRect(dc, &line, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		EndPaint(hwnd_, &paint);
		return 0;
	}
	case WM_SETTINGCHANGE: // Windows was switched between light and dark
	case WM_SYSCOLORCHANGE:
		apply_theme();
		break;
	case WM_TIMER:
		if (!IsIconic(hwnd_)) {
			update_status();
			update_ok_cancel(); // a drag in the preview changes the settings too
		}
		return 0;
	case WM_COMMAND:
		if (reinterpret_cast<HWND>(lparam) == enabled_ && HIWORD(wparam) == BN_CLICKED) {
			toggle_current();
		} else if ((reinterpret_cast<HWND>(lparam) == update_primary_ ||
			    reinterpret_cast<HWND>(lparam) == update_secondary_) &&
			   HIWORD(wparam) == BN_CLICKED) {
			banner_clicked(reinterpret_cast<HWND>(lparam));
		} else if ((reinterpret_cast<HWND>(lparam) == ok_ || reinterpret_cast<HWND>(lparam) == cancel_) &&
			   HIWORD(wparam) == BN_CLICKED) {
			finish_changes(reinterpret_cast<HWND>(lparam) == ok_);
		} else if (LOWORD(wparam) == IDOK) { // Enter key
			panel_.commit_edit();
		}
		return 0;
	case WM_NOTIFY: {
		const auto *header = reinterpret_cast<const NMHDR *>(lparam);
		if (header->hwndFrom == tabs_ && header->code == TCN_SELCHANGE) {
			select_tab(static_cast<size_t>(TabCtrl_GetCurSel(tabs_)));
		}
		return 0;
	}
	case kMsgUpdateState:
		on_update_state();
		return 0;
	case WM_DEVICECHANGE: // a gamepad may have been plugged in or removed
		panel_.reload_soon();
		return TRUE;
	case WM_CTLCOLORSTATIC: {
		HDC dc = reinterpret_cast<HDC>(wparam);
		const HWND control = reinterpret_cast<HWND>(lparam);
		if (control == update_text_) {
			SetTextColor(dc, update_.state == UpdateState::Error ? palette().bad : palette().text);
			SetBkColor(dc, palette().field);
			return reinterpret_cast<LRESULT>(field_brush());
		}
		SetTextColor(dc, control == status_ ? status_color_ : palette().quiet);
		SetBkColor(dc, palette().window);
		return reinterpret_cast<LRESULT>(window_brush());
	}
	case WM_ENDSESSION:
		if (wparam && on_changed) {
			remember_placement();
			panel_.detach(); // confirms the changes, as closing the app does
			on_changed();    // Windows ends the process after this message
		}
		return 0;
	case WM_CLOSE:
		remember_placement();
		break;
	case WM_DESTROY:
		KillTimer(hwnd_, kStatusTimer);
		updater_.reset(); // ends a download
		preview_.show(nullptr);
		panel_.detach();
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(hwnd_, message, wparam, lparam);
}

LRESULT CALLBACK MainWindow::window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
	auto *self = reinterpret_cast<MainWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
	if (!self) {
		return DefWindowProcW(hwnd, message, wparam, lparam);
	}
	const LRESULT result = self->handle(message, wparam, lparam);
	if (message == WM_NCDESTROY) {
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
		self->hwnd_ = nullptr;
	}
	return result;
}

} // namespace ofgs
