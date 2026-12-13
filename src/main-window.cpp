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

constexpr int kWidth = 640;
constexpr int kHeight = 800;
constexpr int kMinWidth = 480;
constexpr int kMinHeight = 400;

constexpr int kMargin = 16;
constexpr int kTabHeight = 42;
constexpr int kHeaderHeight = 70; // switch and status line
constexpr int kFooterHeight = 60;
constexpr int kMinPreviewHeight = 90; // no preview if there is less room
constexpr int kMaxPreviewHeight = 360;

} // namespace

MainWindow::MainWindow(std::vector<Channel *> channels, AppSettings &app, std::wstring data_dir)
	: channels_(std::move(channels)),
	  app_(app),
	  data_dir_(std::move(data_dir))
{
}

MainWindow::~MainWindow()
{
	if (hwnd_) {
		SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
		DestroyWindow(hwnd_);
	}
	if (font_) {
		DeleteObject(font_);
	}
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
	enabled_ = add_child(L"BUTTON", L"", WS_TABSTOP | BS_AUTOCHECKBOX);
	set_widget(enabled_, Widget::Switch, dpi_);
	status_ = add_child(L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS);
	preview_.create(hwnd_);
	if (!panel_.create(hwnd_, font_, dpi_)) {
		return false;
	}
	how_to_ = add_child(L"STATIC", L"", SS_NOPREFIX);

	panel_.on_changed = [this] {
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
}

void MainWindow::select_tab(size_t index)
{
	selected_ = index;
	TabCtrl_SetCurSel(tabs_, static_cast<int>(index));
	const Channel *channel = current();
	if (!channel) {
		panel_.attach(app_content());
	} else if (channel->source()) {
		panel_.attach(channel->source());
	} else {
		panel_.detach(text::kTurnOnHint.get());
	}
	show_current();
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
	preview_.show(channel ? channel->sender() : nullptr);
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

		const auto open_folder = [](obs_properties_t *, obs_property_t *, void *param) {
			const auto *self = static_cast<const MainWindow *>(param);
			ShellExecuteW(self->hwnd_, L"open", self->data_dir_.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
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
}

void MainWindow::apply_theme()
{
	if (update_theme(app_.theme())) {
		color_title_bar(hwnd_);
		panel_.recolor();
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
		MessageBoxW(hwnd_, text::kSendStartFailed.get(), text::kAppTitle.get(), MB_ICONERROR);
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
	if (channel) {
		const int switch_width = std::min(inner, widget_width(enabled_, Widget::Switch, dpi_));
		MoveWindow(enabled_, left, y + px(10), switch_width, px(26), TRUE);
		MoveWindow(status_, left, y + px(42), inner, px(22), TRUE);
		y += px(kHeaderHeight);
	} else {
		y += px(8);
	}
	footer_top_ = std::max(static_cast<int>(client.bottom) - px(kFooterHeight), y);

	const int preview_height = std::min((footer_top_ - y) * 2 / 5, px(kMaxPreviewHeight));
	const bool with_preview = channel && channel->sender() && preview_height >= px(kMinPreviewHeight);
	if (with_preview) {
		MoveWindow(preview_.hwnd(), left, y, inner, preview_height, TRUE);
		y += preview_height + px(4);
	}
	ShowWindow(preview_.hwnd(), with_preview ? SW_SHOWNA : SW_HIDE);
	update_preview();

	MoveWindow(panel_.hwnd(), 0, y, width, footer_top_ - y, TRUE);
	MoveWindow(how_to_, left, footer_top_ + px(10), inner, px(kFooterHeight - 14), TRUE);
	InvalidateRect(hwnd_, nullptr, TRUE);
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
		line.top = footer_top_;
		line.bottom = line.top + 1;
		SetDCBrushColor(dc, palette().line);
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
		}
		return 0;
	case WM_COMMAND:
		if (reinterpret_cast<HWND>(lparam) == enabled_ && HIWORD(wparam) == BN_CLICKED) {
			toggle_current();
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
	case WM_DEVICECHANGE: // a gamepad may have been plugged in or removed
		panel_.reload_soon();
		return TRUE;
	case WM_CTLCOLORSTATIC: {
		HDC dc = reinterpret_cast<HDC>(wparam);
		const HWND control = reinterpret_cast<HWND>(lparam);
		SetTextColor(dc, control == status_ ? status_color_ : palette().quiet);
		SetBkColor(dc, palette().window);
		return reinterpret_cast<LRESULT>(window_brush());
	}
	case WM_ENDSESSION:
		if (wparam && on_changed) {
			remember_placement();
			on_changed(); // Windows ends the process after this message
		}
		return 0;
	case WM_CLOSE:
		remember_placement();
		break;
	case WM_DESTROY:
		KillTimer(hwnd_, kStatusTimer);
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
