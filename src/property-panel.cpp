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

#include "property-panel.hpp"

#include "strings.hpp"
#include "text.hpp"
#include "theme.hpp"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <utility>
#include <vector>

namespace ofgs {

namespace {

constexpr const wchar_t *kClassName = L"OfgsPropertyPanel";

constexpr UINT_PTR kApplyTimer = 1;   // hand the changed settings to the source
constexpr UINT_PTR kRefreshTimer = 2; // the source has used them: show the outcome
constexpr UINT_PTR kReloadTimer = 3;  // fetch the property list again
constexpr UINT kApplyMs = 120;
constexpr UINT kRefreshMs = 250;
constexpr UINT kReloadMs = 1500; // the plugin needs up to 1 s to find gamepads
constexpr UINT kMsgReload = WM_APP + 1; // posted when the source asks for new properties

constexpr int kMargin = 16;
constexpr int kMinLabelWidth = 140; // grows with the longest label, up to half the panel
constexpr int kLabelGap = 12;
constexpr int kControlHeight = 30;
constexpr int kEditWidth = 60;
constexpr int kRowGap = 8;

// SS_NOTIFY: otherwise labels never show their tool tip.
constexpr DWORD kLabelStyle = SS_NOPREFIX | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOTIFY;

struct NumberRange {
	double min, max, step;
	bool is_float;

	int steps() const { return static_cast<int>(std::lround((max - min) / step)); }
	int to_position(double value) const { return static_cast<int>(std::lround((value - min) / step)); }
	double to_value(int position) const { return std::clamp(min + position * step, min, max); }
};

NumberRange range_of(obs_property_t *p)
{
	if (obs_property_get_type(p) == OBS_PROPERTY_FLOAT) {
		return {obs_property_float_min(p), obs_property_float_max(p),
			std::max(obs_property_float_step(p), 0.0001), true};
	}
	return {static_cast<double>(obs_property_int_min(p)), static_cast<double>(obs_property_int_max(p)),
		static_cast<double>(std::max(obs_property_int_step(p), 1)), false};
}

std::wstring text_of(const char *utf8)
{
	return utf8 ? widen(utf8) : std::wstring();
}

std::wstring format_number(const NumberRange &range, double value)
{
	wchar_t text[64];
	swprintf_s(text, range.is_float ? L"%.2f" : L"%.0f", value);
	return text;
}

std::wstring window_text(HWND hwnd)
{
	std::wstring text(static_cast<size_t>(GetWindowTextLengthW(hwnd)) + 1, L'\0');
	text.resize(static_cast<size_t>(GetWindowTextW(hwnd, text.data(), static_cast<int>(text.size()))));
	return text;
}

void set_text_if_changed(HWND hwnd, const std::wstring &text)
{
	if (window_text(hwnd) != text) {
		SetWindowTextW(hwnd, text.c_str());
	}
}

std::wstring item_text(obs_property_t *p, size_t index)
{
	const char *name = obs_property_list_item_name(p, index);
	const char *value = obs_property_list_item_string(p, index);
	if (!name || !value) {
		return text_of(name);
	}
	const std::string property = obs_property_name(p);
	if (property == "skin_id") {
		return skin_display_name(value, name);
	}
	if (property == "theme_id") {
		return color_display_name(value, name);
	}
	return widen(name);
}

// Every entry remembers its index in the property: the order can differ.
void fill_combo(HWND combo, obs_property_t *p)
{
	std::vector<std::pair<std::wstring, size_t>> items;
	for (size_t i = 0; i < obs_property_list_item_count(p); ++i) {
		std::wstring name = item_text(p, i);
		if (obs_property_list_item_disabled(p, i)) {
			name += text::kNotFoundSuffix.get();
		}
		items.emplace_back(std::move(name), i);
	}
	// The plugin sorts skins by their Japanese names.
	if (language() != Language::Japanese && strcmp(obs_property_name(p), "skin_id") == 0) {
		std::sort(items.begin(), items.end());
	}
	for (const auto &[name, index] : items) {
		ComboBox_SetItemData(combo, ComboBox_AddString(combo, name.c_str()), index);
	}
}

// OBS writes file filters the way Qt does: "Name (*.a *.b);;All (*.*)".
// The Windows dialog wants "Name (*.a *.b)\0*.a;*.b\0...\0".
std::wstring dialog_filter(const char *qt_filter)
{
	const std::wstring all = text_of(qt_filter);
	std::wstring out;
	size_t start = 0;
	while (start < all.size()) {
		size_t end = all.find(L";;", start);
		if (end == std::wstring::npos) {
			end = all.size();
		}
		const std::wstring entry = all.substr(start, end - start);
		const size_t open = entry.rfind(L'(');
		const size_t close = entry.rfind(L')');
		if (open != std::wstring::npos && close != std::wstring::npos && close > open + 1) {
			std::wstring patterns = entry.substr(open + 1, close - open - 1);
			std::replace(patterns.begin(), patterns.end(), L' ', L';');
			out += entry + L'\0' + patterns + L'\0';
		}
		start = end + 2;
	}
	if (out.empty()) {
		out = std::wstring(L"*.*") + L'\0' + L"*.*" + L'\0';
	}
	return out + L'\0';
}

} // namespace

PropertyPanel::~PropertyPanel()
{
	if (hwnd_) {
		detach();
		DestroyWindow(hwnd_);
	}
}

bool PropertyPanel::create(HWND parent, HFONT font, int dpi)
{
	font_ = font;
	dpi_ = dpi;

	HINSTANCE instance = GetModuleHandleW(nullptr);
	WNDCLASSW wc = {};
	wc.lpfnWndProc = window_proc;
	wc.hInstance = instance;
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.lpszClassName = kClassName;
	RegisterClassW(&wc); // fails harmlessly for the second panel

	hwnd_ = CreateWindowExW(WS_EX_CONTROLPARENT, kClassName, L"", WS_CHILD | WS_VSCROLL | WS_CLIPCHILDREN, 0, 0, 0,
				0, parent, nullptr, instance, nullptr);
	if (!hwnd_) {
		return false;
	}
	SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
	tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0,
				   0, 0, 0, hwnd_, nullptr, instance, nullptr);
	SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, px(360));
	SendMessageW(tooltip_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
	recolor();
	return true;
}

void PropertyPanel::attach(obs_source_t *source)
{
	PanelContent content;
	content.properties = [source] {
		return obs_source_properties(source);
	};
	content.settings = obs_source_get_settings(source);
	content.apply = [source] {
		obs_source_update(source, nullptr); // the panel changes the source's own settings object
	};
	content.source = source;
	obs_data_t *settings = content.settings;
	attach(std::move(content));
	obs_data_release(settings);
}

void PropertyPanel::attach(PanelContent content)
{
	detach();
	content_ = std::move(content);
	settings_ = content_.settings;
	obs_data_addref(settings_);
	if (content_.source) {
		// The plugin asks for this after a drag in the preview, as OBS's
		// properties window does it. Sent on any thread.
		signal_source_ = content_.source;
		signal_handler_connect(obs_source_get_signal_handler(signal_source_), "update_properties",
				       on_update_properties, this);
	}
	reload_properties();
	reload_soon();
}

void PropertyPanel::detach(const std::wstring &message)
{
	commit_edit();
	if (hwnd_ && KillTimer(hwnd_, kApplyTimer)) {
		apply(); // a change was still waiting
	}
	KillTimer(hwnd_, kRefreshTimer);
	KillTimer(hwnd_, kReloadTimer);
	if (signal_source_) {
		signal_handler_disconnect(obs_source_get_signal_handler(signal_source_), "update_properties",
					  on_update_properties, this);
		signal_source_ = nullptr;
	}

	syncing_ = true;
	clear_rows();
	syncing_ = false;
	obs_properties_destroy(props_);
	obs_data_release(settings_);
	props_ = nullptr;
	settings_ = nullptr;
	content_ = {};
	shown_signature_.clear();
	scroll_ = 0;
	message_ = message;
	if (hwnd_) {
		layout();
		InvalidateRect(hwnd_, nullptr, TRUE);
	}
}

void PropertyPanel::reload()
{
	if (settings_ && busy()) {
		SetTimer(hwnd_, kReloadTimer, kRefreshMs, nullptr);
	} else if (settings_) {
		reload_properties();
	}
}

void PropertyPanel::recolor()
{
	color_system_parts(hwnd_);
	color_system_parts(tooltip_);
	for (const Row &row : rows_) {
		if (row.control) {
			recolor_widget(row.control, row.widget);
		}
	}
	RedrawWindow(hwnd_, nullptr, nullptr, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void PropertyPanel::apply()
{
	content_.apply();
	if (on_changed) {
		on_changed();
	}
}

void PropertyPanel::reload_soon()
{
	if (settings_) {
		SetTimer(hwnd_, kReloadTimer, kReloadMs, nullptr);
	}
}

void PropertyPanel::commit_edit()
{
	if (Row *row = find_row(GetFocus()); row && row->edit == GetFocus()) {
		read_edit(*row);
		SendMessageW(row->edit, EM_SETSEL, 0, -1);
	}
}

// True while replacing controls would get in the user's way.
bool PropertyPanel::busy() const
{
	return dialog_open_ || std::any_of(rows_.begin(), rows_.end(), [](const Row &row) {
		       return row.type == OBS_PROPERTY_LIST && ComboBox_GetDroppedState(row.control);
	       });
}

void PropertyPanel::reload_properties()
{
	// The new list first: with none left in between, the plugin would take this
	// as a closed window and confirm the changes (and end its edit mode).
	obs_properties_t *old = props_;
	props_ = content_.properties();
	refresh();
	obs_properties_destroy(old);
}

// ---- rows -----------------------------------------------------------------

// Describes everything that decides which controls exist. Values are left out.
std::wstring PropertyPanel::signature() const
{
	std::string s;
	for (obs_property_t *p = obs_properties_first(props_); p; obs_property_next(&p)) {
		if (!obs_property_visible(p)) {
			continue;
		}
		const char *description = obs_property_description(p);
		s += std::string(obs_property_name(p)) + '\1' + (description ? description : "") + '\1' +
		     (obs_property_enabled(p) ? '1' : '0');
		if (obs_property_get_type(p) == OBS_PROPERTY_LIST) {
			for (size_t i = 0; i < obs_property_list_item_count(p); ++i) {
				s += std::string("\2") + obs_property_list_item_name(p, i) + '\1' +
				     obs_property_list_item_string(p, i) +
				     (obs_property_list_item_disabled(p, i) ? '0' : '1');
			}
		}
		s += '\3';
	}
	return widen(s);
}

void PropertyPanel::refresh()
{
	// Lets the plugin update dependent lists, visibility and the error text.
	obs_properties_apply_settings(props_, settings_);

	const std::wstring wanted = signature();
	if (wanted != shown_signature_) {
		shown_signature_ = wanted;
		rebuild();
	}
	sync_values();
}

void PropertyPanel::clear_rows()
{
	for (const Row &row : rows_) {
		for (HWND child : {row.label, row.control, row.edit}) {
			if (child) {
				DestroyWindow(child);
			}
		}
	}
	rows_.clear();
}

void PropertyPanel::rebuild()
{
	std::string focused;
	bool focused_edit = false;
	if (const Row *row = find_row(GetFocus())) {
		focused = row->name;
		focused_edit = row->edit == GetFocus();
	}

	syncing_ = true;
	SendMessageW(hwnd_, WM_SETREDRAW, FALSE, 0);
	clear_rows();
	for (obs_property_t *p = obs_properties_first(props_); p; obs_property_next(&p)) {
		if (obs_property_visible(p)) {
			add_row(p);
		}
	}
	measure_labels();
	layout();
	SendMessageW(hwnd_, WM_SETREDRAW, TRUE, 0);
	RedrawWindow(hwnd_, nullptr, nullptr, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);

	for (const Row &row : rows_) {
		if (!focused.empty() && row.name == focused) {
			SetFocus(focused_edit && row.edit ? row.edit : row.control);
		}
	}
	syncing_ = false;
}

HWND PropertyPanel::add_child(const wchar_t *cls, const wchar_t *text, DWORD style)
{
	HWND child = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd_, nullptr,
				     GetModuleHandleW(nullptr), nullptr);
	SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
	SetWindowSubclass(child, child_proc, 0, reinterpret_cast<DWORD_PTR>(this));
	return child;
}

void PropertyPanel::add_control(Row &row, Widget widget, const wchar_t *cls, const wchar_t *text, DWORD style)
{
	row.control = add_child(cls, text, WS_TABSTOP | style);
	row.widget = widget;
	set_widget(row.control, widget, dpi_);
}

void PropertyPanel::add_tooltip(HWND control, const std::wstring &text)
{
	TTTOOLINFOW tool = {};
	tool.cbSize = TTTOOLINFOW_V1_SIZE;
	tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
	tool.hwnd = hwnd_;
	tool.uId = reinterpret_cast<UINT_PTR>(control);
	tool.lpszText = const_cast<wchar_t *>(text.c_str());
	SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
}

void PropertyPanel::add_row(obs_property_t *p)
{
	Row row;
	row.name = obs_property_name(p);
	row.type = obs_property_get_type(p);
	row.height = px(kControlHeight);
	const std::wstring description = text_of(obs_property_description(p));

	switch (row.type) {
	case OBS_PROPERTY_TEXT:
		if (obs_property_text_type(p) != OBS_TEXT_INFO) {
			blog(LOG_WARNING, "[overlay-for-gamer] unsupported text property: %s", row.name.c_str());
			return;
		}
		row.label = add_child(L"STATIC", description.c_str(), SS_NOPREFIX);
		row.error = obs_property_text_info_type(p) == OBS_TEXT_INFO_ERROR;
		break;

	case OBS_PROPERTY_LIST:
		row.label = add_child(L"STATIC", description.c_str(), kLabelStyle);
		add_control(row, Widget::ComboBox, WC_COMBOBOXW, L"", WS_VSCROLL | kComboStyle);
		fill_combo(row.control, p);
		set_combo_height(row.control, row.height, dpi_);
		ComboBox_SetMinVisible(row.control, 16);
		break;

	case OBS_PROPERTY_INT:
	case OBS_PROPERTY_FLOAT: {
		const NumberRange range = range_of(p);
		row.label = add_child(L"STATIC", description.c_str(), kLabelStyle);
		add_control(row, Widget::Slider, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS);
		SendMessageW(row.control, TBM_SETRANGEMIN, FALSE, 0);
		SendMessageW(row.control, TBM_SETRANGEMAX, FALSE, range.steps());
		SendMessageW(row.control, TBM_SETPAGESIZE, 0, std::max(1, range.steps() / 15));
		row.edit = add_child(L"EDIT", L"", WS_TABSTOP | ES_RIGHT | ES_AUTOHSCROLL);
		break;
	}

	case OBS_PROPERTY_BOOL:
		add_control(row, Widget::CheckBox, L"BUTTON", description.c_str(), BS_AUTOCHECKBOX);
		break;

	case OBS_PROPERTY_BUTTON:
		add_control(row, Widget::Button, L"BUTTON", description.c_str(), BS_PUSHBUTTON);
		break;

	case OBS_PROPERTY_PATH:
		if (obs_property_path_type(p) == OBS_PATH_DIRECTORY) {
			blog(LOG_WARNING, "[overlay-for-gamer] unsupported path property: %s", row.name.c_str());
			return;
		}
		// The path is used once and not kept, so there is nothing to show but
		// the button that opens the file dialog.
		row.label = add_child(L"STATIC", description.c_str(), kLabelStyle);
		add_control(row, Widget::Button, L"BUTTON", text::kBrowse.get(), BS_PUSHBUTTON);
		break;

	default:
		blog(LOG_WARNING, "[overlay-for-gamer] unsupported property: %s", row.name.c_str());
		return;
	}

	const BOOL enabled = obs_property_enabled(p) ? TRUE : FALSE;
	for (HWND child : {row.control, row.edit}) {
		if (child) {
			EnableWindow(child, enabled);
		}
	}

	const std::wstring help = text_of(obs_property_long_description(p));
	if (!help.empty()) {
		for (HWND child : {row.label, row.control, row.edit}) {
			if (child) {
				add_tooltip(child, help);
			}
		}
	}
	rows_.push_back(std::move(row));
}

void PropertyPanel::sync_values()
{
	syncing_ = true;
	for (const Row &row : rows_) {
		if (obs_property_t *p = obs_properties_get(props_, row.name.c_str())) {
			sync_row(row, p);
		}
	}
	syncing_ = false;
}

void PropertyPanel::sync_row(const Row &row, obs_property_t *p)
{
	const char *name = row.name.c_str();
	switch (row.type) {
	case OBS_PROPERTY_LIST: {
		const std::string value = obs_data_get_string(settings_, name);
		int selected = -1;
		for (int i = 0; i < ComboBox_GetCount(row.control); ++i) {
			const auto index = static_cast<size_t>(ComboBox_GetItemData(row.control, i));
			if (value == obs_property_list_item_string(p, index)) {
				selected = i;
			}
		}
		if (ComboBox_GetCurSel(row.control) != selected) {
			ComboBox_SetCurSel(row.control, selected);
		}
		break;
	}
	case OBS_PROPERTY_INT:
	case OBS_PROPERTY_FLOAT: {
		const NumberRange range = range_of(p);
		const double value = range.is_float ? obs_data_get_double(settings_, name)
						    : static_cast<double>(obs_data_get_int(settings_, name));
		SendMessageW(row.control, TBM_SETPOS, TRUE, range.to_position(value));
		if (GetFocus() != row.edit) {
			set_text_if_changed(row.edit, format_number(range, value));
		}
		break;
	}
	case OBS_PROPERTY_BOOL:
		Button_SetCheck(row.control, obs_data_get_bool(settings_, name) ? BST_CHECKED : BST_UNCHECKED);
		break;
	default:
		break;
	}
}

// ---- layout ---------------------------------------------------------------

void PropertyPanel::measure_labels()
{
	widest_label_ = 0;
	HDC dc = GetDC(hwnd_);
	HGDIOBJ old = SelectObject(dc, font_);
	for (const Row &row : rows_) {
		if (row.label && row.control) {
			const std::wstring text = window_text(row.label);
			SIZE size = {};
			GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
			widest_label_ = std::max(widest_label_, static_cast<int>(size.cx) + px(2));
		}
	}
	SelectObject(dc, old);
	ReleaseDC(hwnd_, dc);
}

int PropertyPanel::text_height(const std::wstring &text, int width, UINT format) const
{
	RECT box = {0, 0, width, 0};
	HDC dc = GetDC(hwnd_);
	HGDIOBJ old = SelectObject(dc, font_);
	DrawTextW(dc, text.c_str(), -1, &box, format | DT_CALCRECT | DT_NOPREFIX);
	SelectObject(dc, old);
	ReleaseDC(hwnd_, dc);
	return box.bottom;
}

void PropertyPanel::layout()
{
	RECT client;
	GetClientRect(hwnd_, &client);
	const int width = client.right;
	const int left = px(kMargin);
	const int inner = std::max(width - 2 * left, px(120));
	const int label_w = std::min(std::max(widest_label_, px(kMinLabelWidth)), inner / 2);
	const int control_x = left + label_w + px(kLabelGap);
	const int control_w = std::max(inner - label_w - px(kLabelGap), px(80));
	const auto place = [](HWND child, int x, int y, int w, int h) {
		SetWindowPos(child, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
	};

	const int edit_height = text_height(L"0", inner, DT_SINGLELINE);
	int y = px(8) - scroll_;
	for (Row &row : rows_) {
		switch (row.type) {
		case OBS_PROPERTY_TEXT: {
			// Error messages can be long: measure the wrapped text.
			row.height = text_height(window_text(row.label), inner, DT_WORDBREAK | DT_EDITCONTROL);
			place(row.label, left, y, inner, row.height);
			break;
		}
		case OBS_PROPERTY_LIST:
			place(row.label, left, y, label_w, row.height);
			place(row.control, control_x, y, control_w, row.height);
			break;
		case OBS_PROPERTY_INT:
		case OBS_PROPERTY_FLOAT:
			place(row.label, left, y, label_w, row.height);
			place(row.control, control_x - px(6), y, control_w - px(kEditWidth + 2), row.height);
			row.edit_frame = {control_x + control_w - px(kEditWidth), y, control_x + control_w,
					  y + row.height};
			place(row.edit, row.edit_frame.left + px(8), y + (row.height - edit_height) / 2,
			      px(kEditWidth - 16), edit_height);
			break;
		case OBS_PROPERTY_BUTTON:
			place(row.control, control_x, y,
			      std::min(control_w, std::max(px(200), widget_width(row.control, row.widget, dpi_))),
			      row.height);
			break;
		case OBS_PROPERTY_PATH:
			place(row.label, left, y, label_w, row.height);
			place(row.control, control_x, y,
			      std::min(control_w, std::max(px(120), widget_width(row.control, row.widget, dpi_))),
			      row.height);
			break;
		default:
			place(row.control, left, y, std::min(inner, widget_width(row.control, row.widget, dpi_)),
			      row.height);
			break;
		}
		y += row.height + px(kRowGap);
	}
	content_height_ = y + scroll_;

	SCROLLINFO info = {sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
	info.nMax = std::max(content_height_ - 1, 0);
	info.nPage = static_cast<UINT>(client.bottom);
	info.nPos = scroll_;
	SetScrollInfo(hwnd_, SB_VERT, &info, TRUE);

	// The scroll bar appearing changes the width (WM_SIZE runs layout again);
	// a taller window can leave the old position past the end.
	const int max_scroll = std::max(content_height_ - static_cast<int>(client.bottom), 0);
	if (scroll_ > max_scroll) {
		scroll_to(max_scroll);
	}
}

void PropertyPanel::paint()
{
	PAINTSTRUCT info;
	HDC dc = BeginPaint(hwnd_, &info);
	const HWND focus = GetFocus();
	for (const Row &row : rows_) {
		if (row.edit) {
			draw_edit_frame(dc, row.edit_frame, row.edit == focus, dpi_);
		}
	}
	if (rows_.empty() && !message_.empty()) {
		RECT box;
		GetClientRect(hwnd_, &box);
		InflateRect(&box, -px(kMargin), 0);
		box.top += px(12);
		HGDIOBJ old = SelectObject(dc, font_);
		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, palette().quiet);
		DrawTextW(dc, message_.c_str(), -1, &box, DT_WORDBREAK | DT_NOPREFIX);
		SelectObject(dc, old);
	}
	EndPaint(hwnd_, &info);
}

void PropertyPanel::scroll_to(int position)
{
	RECT client;
	GetClientRect(hwnd_, &client);
	position = std::clamp(position, 0, std::max(content_height_ - static_cast<int>(client.bottom), 0));
	if (position != scroll_) {
		scroll_ = position;
		layout();
		RedrawWindow(hwnd_, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
	}
}

void PropertyPanel::ensure_visible(HWND child)
{
	RECT client, box;
	GetClientRect(hwnd_, &client);
	GetWindowRect(child, &box);
	MapWindowPoints(nullptr, hwnd_, reinterpret_cast<POINT *>(&box), 2);
	if (box.top < 0) {
		scroll_to(scroll_ + box.top - px(8));
	} else if (box.bottom > client.bottom) {
		scroll_to(scroll_ + box.bottom - client.bottom + px(8));
	}
}

// ---- user input -----------------------------------------------------------

PropertyPanel::Row *PropertyPanel::find_row(HWND control)
{
	for (Row &row : rows_) {
		if (control && (row.control == control || row.edit == control)) {
			return &row;
		}
	}
	return nullptr;
}

void PropertyPanel::changed(const Row &row)
{
	// May change lists or visibility; the result is shown after the source has
	// taken the settings, not here, because controls must not be destroyed
	// inside their own notification.
	obs_property_modified(obs_properties_get(props_, row.name.c_str()), settings_);
	SetTimer(hwnd_, kApplyTimer, kApplyMs, nullptr);
}

void PropertyPanel::read_combo(const Row &row)
{
	obs_property_t *p = obs_properties_get(props_, row.name.c_str());
	const int selected = ComboBox_GetCurSel(row.control);
	const auto index = static_cast<size_t>(ComboBox_GetItemData(row.control, std::max(selected, 0)));
	if (selected < 0 || index >= obs_property_list_item_count(p)) {
		return;
	}
	const std::string value = obs_property_list_item_string(p, index);
	if (value != obs_data_get_string(settings_, row.name.c_str())) {
		obs_data_set_string(settings_, row.name.c_str(), value.c_str());
		changed(row);
		if (row.name == "skin_id") {
			choose_available_color();
		}
	}
}

// Skins have different colours. Without this, the colour of the skin before
// stays selected as "not found".
void PropertyPanel::choose_available_color()
{
	obs_property_t *p = obs_properties_get(props_, "theme_id");
	const std::string current = p ? obs_data_get_string(settings_, "theme_id") : "";
	const std::string standard = p ? obs_data_get_default_string(settings_, "theme_id") : "";
	std::string choice;
	for (size_t i = 0; p && i < obs_property_list_item_count(p); ++i) {
		const std::string value = obs_property_list_item_string(p, i);
		if (obs_property_list_item_disabled(p, i)) {
			continue;
		}
		if (value == current) {
			return;
		}
		if (choice.empty() || value == standard) {
			choice = value;
		}
	}
	if (!choice.empty()) {
		obs_data_set_string(settings_, "theme_id", choice.c_str());
	}
}

void PropertyPanel::set_number(const Row &row, double value)
{
	const char *name = row.name.c_str();
	if (row.type == OBS_PROPERTY_FLOAT) {
		if (obs_data_get_double(settings_, name) == value) {
			return;
		}
		obs_data_set_double(settings_, name, value);
	} else {
		const long long number = std::llround(value);
		if (obs_data_get_int(settings_, name) == number) {
			return;
		}
		obs_data_set_int(settings_, name, number);
	}
	changed(row);
}

void PropertyPanel::read_slider(const Row &row)
{
	const NumberRange range = range_of(obs_properties_get(props_, row.name.c_str()));
	const double value = range.to_value(static_cast<int>(SendMessageW(row.control, TBM_GETPOS, 0, 0)));
	set_text_if_changed(row.edit, format_number(range, value));
	set_number(row, value);
}

void PropertyPanel::read_edit(const Row &row)
{
	obs_property_t *p = obs_properties_get(props_, row.name.c_str());
	const NumberRange range = range_of(p);
	const std::wstring text = window_text(row.edit);
	wchar_t *end = nullptr;
	const double typed = std::wcstod(text.c_str(), &end);
	double value = range.is_float ? obs_data_get_double(settings_, row.name.c_str())
				      : static_cast<double>(obs_data_get_int(settings_, row.name.c_str()));
	if (end != text.c_str() && std::isfinite(typed)) {
		value = range.to_value(range.to_position(std::clamp(typed, range.min, range.max)));
	}
	set_text_if_changed(row.edit, format_number(range, value));
	SendMessageW(row.control, TBM_SETPOS, TRUE, range.to_position(value));
	set_number(row, value);
}

// The file dialog of OBS's properties window, with the same filter and the
// same result: a path with forward slashes, handed to the plugin at once.
void PropertyPanel::choose_path(const Row &row)
{
	obs_property_t *p = obs_properties_get(props_, row.name.c_str());
	if (!p) {
		return;
	}
	const bool save = obs_property_path_type(p) == OBS_PATH_FILE_SAVE;
	const std::wstring filter = dialog_filter(obs_property_path_filter(p));
	std::wstring folder = text_of(obs_property_path_default_path(p));
	std::replace(folder.begin(), folder.end(), L'/', L'\\');
	const std::wstring title = text_of(obs_property_description(p));
	const std::string name = row.name;

	std::vector<wchar_t> file(32768, L'\0');
	OPENFILENAMEW dialog = {};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = GetAncestor(hwnd_, GA_ROOT);
	dialog.lpstrFilter = filter.c_str();
	dialog.lpstrFile = file.data();
	dialog.nMaxFile = static_cast<DWORD>(file.size());
	dialog.lpstrInitialDir = folder.empty() ? nullptr : folder.c_str();
	dialog.lpstrTitle = title.c_str();
	dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_HIDEREADONLY |
		       (save ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST);
	// While it is open, timers wait instead of replacing the rows.
	dialog_open_ = true;
	const BOOL chosen = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
	dialog_open_ = false;
	const Row *now = nullptr;
	for (const Row &r : rows_) {
		if (r.name == name) {
			now = &r;
		}
	}
	if (!chosen || !settings_ || !now) {
		return;
	}
	std::wstring path = file.data();
	std::replace(path.begin(), path.end(), L'\\', L'/');
	obs_data_set_string(settings_, name.c_str(), narrow(path).c_str());
	changed(*now);
}

void PropertyPanel::on_command(HWND control, int code)
{
	const Row *found = find_row(control);
	if (!found || syncing_) {
		return;
	}
	const Row row = *found;
	switch (row.type) {
	case OBS_PROPERTY_LIST:
		// Moving through an open list does not count until it closes.
		if (code == CBN_CLOSEUP || (code == CBN_SELCHANGE && !ComboBox_GetDroppedState(control))) {
			read_combo(row);
		}
		break;
	case OBS_PROPERTY_INT:
	case OBS_PROPERTY_FLOAT:
		if (control == row.edit && code == EN_KILLFOCUS) {
			read_edit(row);
		}
		break;
	case OBS_PROPERTY_BOOL:
		if (code == BN_CLICKED) {
			obs_data_set_bool(settings_, row.name.c_str(), Button_GetCheck(control) == BST_CHECKED);
			changed(row);
		}
		break;
	case OBS_PROPERTY_BUTTON:
		if (code == BN_CLICKED) {
			obs_property_t *p = obs_properties_get(props_, row.name.c_str());
			if (obs_property_button_type(p) == OBS_BUTTON_URL) {
				// A link button (the web editor): open it in the browser,
				// as OBS does. Only https pages; this app does not connect.
				const char *url = obs_property_button_url(p);
				if (url && std::strncmp(url, "https://", 8) == 0) {
					ShellExecuteW(hwnd_, L"open", widen(url).c_str(), nullptr, nullptr,
						      SW_SHOWNORMAL);
				}
				break;
			}
			obs_property_button_clicked(p, content_.source);
			SetTimer(hwnd_, kApplyTimer, kApplyMs, nullptr);
		}
		break;
	case OBS_PROPERTY_PATH:
		if (code == BN_CLICKED) {
			choose_path(row);
		}
		break;
	default:
		break;
	}
}

LRESULT PropertyPanel::handle(UINT message, WPARAM wparam, LPARAM lparam)
{
	switch (message) {
	case WM_SIZE:
		layout();
		return 0;
	case WM_ERASEBKGND: {
		RECT box;
		GetClientRect(hwnd_, &box);
		FillRect(reinterpret_cast<HDC>(wparam), &box, window_brush());
		return 1;
	}
	case WM_PAINT:
		paint();
		return 0;
	case WM_MEASUREITEM:
		// Asked while a list is being created; set_combo_height sets the real value.
		reinterpret_cast<MEASUREITEMSTRUCT *>(lparam)->itemHeight = static_cast<UINT>(px(kControlHeight));
		return TRUE;
	case WM_DRAWITEM:
		draw_combo_item(*reinterpret_cast<const DRAWITEMSTRUCT *>(lparam), dpi_);
		return TRUE;
	case WM_COMMAND:
		on_command(reinterpret_cast<HWND>(lparam), HIWORD(wparam));
		return 0;
	case WM_HSCROLL:
		if (const Row *row = find_row(reinterpret_cast<HWND>(lparam)); row && !syncing_) {
			read_slider(*row);
		}
		return 0;
	case WM_VSCROLL: {
		SCROLLINFO info = {sizeof(info), SIF_ALL};
		GetScrollInfo(hwnd_, SB_VERT, &info);
		const int line = px(kControlHeight + kRowGap);
		switch (LOWORD(wparam)) {
		case SB_LINEUP:
			scroll_to(scroll_ - line);
			break;
		case SB_LINEDOWN:
			scroll_to(scroll_ + line);
			break;
		case SB_PAGEUP:
			scroll_to(scroll_ - static_cast<int>(info.nPage));
			break;
		case SB_PAGEDOWN:
			scroll_to(scroll_ + static_cast<int>(info.nPage));
			break;
		case SB_THUMBTRACK:
		case SB_THUMBPOSITION:
			scroll_to(info.nTrackPos);
			break;
		}
		return 0;
	}
	case WM_MOUSEWHEEL:
		scroll_to(scroll_ -
			  MulDiv(GET_WHEEL_DELTA_WPARAM(wparam), 2 * px(kControlHeight + kRowGap), WHEEL_DELTA));
		return 0;
	case WM_TIMER:
		KillTimer(hwnd_, wparam);
		if (wparam == kApplyTimer) {
			apply();
			SetTimer(hwnd_, kRefreshTimer, kRefreshMs, nullptr);
			reload_soon();
		} else if (busy()) {
			SetTimer(hwnd_, wparam, kRefreshMs, nullptr); // try again later
		} else if (wparam == kRefreshTimer) {
			refresh();
		} else if (wparam == kReloadTimer) {
			reload_properties();
		}
		return 0;
	case kMsgReload:
		reload();
		return 0;
	case WM_CTLCOLORSTATIC: {
		HDC dc = reinterpret_cast<HDC>(wparam);
		SetTextColor(dc, palette().text);
		for (const Row &row : rows_) {
			if (row.type == OBS_PROPERTY_TEXT && row.label == reinterpret_cast<HWND>(lparam)) {
				SetTextColor(dc, row.error ? palette().bad : palette().quiet);
			}
		}
		SetBkColor(dc, palette().window);
		return reinterpret_cast<LRESULT>(window_brush());
	}
	case WM_CTLCOLOREDIT:
	case WM_CTLCOLORLISTBOX: {
		HDC dc = reinterpret_cast<HDC>(wparam);
		SetTextColor(dc, palette().text);
		SetBkColor(dc, palette().field);
		return reinterpret_cast<LRESULT>(field_brush());
	}
	}
	return DefWindowProcW(hwnd_, message, wparam, lparam);
}

LRESULT CALLBACK PropertyPanel::window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
	auto *self = reinterpret_cast<PropertyPanel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
	if (self && message == WM_NCDESTROY) {
		self->hwnd_ = nullptr;
		return DefWindowProcW(hwnd, message, wparam, lparam);
	}
	return self ? self->handle(message, wparam, lparam) : DefWindowProcW(hwnd, message, wparam, lparam);
}

void PropertyPanel::on_update_properties(void *param, calldata_t *)
{
	auto *self = static_cast<PropertyPanel *>(param);
	if (self->hwnd_) {
		PostMessageW(self->hwnd_, kMsgReload, 0, 0);
	}
}

LRESULT CALLBACK PropertyPanel::child_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id,
					   DWORD_PTR ref)
{
	auto *self = reinterpret_cast<PropertyPanel *>(ref);
	switch (message) {
	case WM_MOUSEWHEEL:
		// Scrolling the list must not change the setting under the pointer.
		if (!self->busy()) {
			return SendMessageW(self->hwnd_, message, wparam, lparam);
		}
		break;
	case WM_SETFOCUS:
		if (!self->syncing_) {
			self->ensure_visible(hwnd);
		}
		[[fallthrough]];
	case WM_KILLFOCUS:
		if (const Row *row = self->find_row(hwnd); row && row->edit == hwnd) {
			InvalidateRect(self->hwnd_, &row->edit_frame, TRUE);
		}
		break;
	case WM_NCDESTROY:
		RemoveWindowSubclass(hwnd, child_proc, id);
		break;
	}
	return DefSubclassProc(hwnd, message, wparam, lparam);
}

} // namespace ofgs
