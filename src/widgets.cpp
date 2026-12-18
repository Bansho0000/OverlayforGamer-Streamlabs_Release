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

#include "widgets.hpp"

#include "theme.hpp"

#include <commctrl.h>
#include <objidl.h>
#include <windowsx.h>

#include <algorithm>
#include <string>

namespace Gdiplus {
using std::max;
using std::min;
} // namespace Gdiplus
#include <gdiplus.h>

namespace ofgs {

namespace {

constexpr int kBoxSize = 18;
constexpr int kSwitchWidth = 40;
constexpr int kSwitchHeight = 20;
constexpr int kTextGap = 10;
constexpr int kFieldPadding = 10;
constexpr float kRadius = 5.0f;

ULONG_PTR g_gdiplus = 0;

struct State {
	Widget kind;
	int dpi;
	bool on_field;
	bool hot = false;
	int hot_tab = -1;

	int px(int value) const { return MulDiv(value, dpi, 96); }
};

Gdiplus::Color solid(COLORREF color)
{
	Gdiplus::Color out;
	out.SetFromCOLORREF(color);
	return out;
}

// Shapes with smooth edges.
class Shapes {
public:
	Shapes(HDC dc, int dpi) : graphics_(dc), scale_(static_cast<float>(dpi) / 96.0f)
	{
		graphics_.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		graphics_.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
	}

	void fill(const RECT &box, float radius, COLORREF color)
	{
		Gdiplus::GraphicsPath path;
		add_round(path, to_float(box, 0.0f), radius);
		Gdiplus::SolidBrush brush(solid(color));
		graphics_.FillPath(&brush, &path);
	}

	// The line stays inside box.
	void outline(const RECT &box, float radius, COLORREF color, float width = 1.0f)
	{
		const float pen_width = std::max(1.0f, width * scale_);
		Gdiplus::GraphicsPath path;
		add_round(path, to_float(box, pen_width / 2), radius);
		Gdiplus::Pen pen(solid(color), pen_width);
		graphics_.DrawPath(&pen, &path);
	}

	void circle(float x, float y, float radius, COLORREF color)
	{
		Gdiplus::SolidBrush brush(solid(color));
		graphics_.FillEllipse(&brush, x - radius, y - radius, 2 * radius, 2 * radius);
	}

	void polyline(const Gdiplus::PointF *points, int count, COLORREF color, float width)
	{
		Gdiplus::Pen pen(solid(color), width * scale_);
		pen.SetStartCap(Gdiplus::LineCapRound);
		pen.SetEndCap(Gdiplus::LineCapRound);
		pen.SetLineJoin(Gdiplus::LineJoinRound);
		graphics_.DrawLines(&pen, points, count);
	}

	float scaled(float value) const { return value * scale_; }

private:
	static Gdiplus::RectF to_float(const RECT &box, float inset)
	{
		return {static_cast<float>(box.left) + inset, static_cast<float>(box.top) + inset,
			static_cast<float>(box.right - box.left) - 2 * inset,
			static_cast<float>(box.bottom - box.top) - 2 * inset};
	}

	void add_round(Gdiplus::GraphicsPath &path, const Gdiplus::RectF &box, float radius) const
	{
		const float d = std::min({2 * radius * scale_, box.Width, box.Height});
		path.AddArc(box.X, box.Y, d, d, 180, 90);
		path.AddArc(box.GetRight() - d, box.Y, d, d, 270, 90);
		path.AddArc(box.GetRight() - d, box.GetBottom() - d, d, d, 0, 90);
		path.AddArc(box.X, box.GetBottom() - d, d, d, 90, 90);
		path.CloseFigure();
	}

	Gdiplus::Graphics graphics_;
	float scale_;
};

std::wstring window_text(HWND hwnd)
{
	std::wstring text(static_cast<size_t>(GetWindowTextLengthW(hwnd)) + 1, L'\0');
	text.resize(static_cast<size_t>(GetWindowTextW(hwnd, text.data(), static_cast<int>(text.size()))));
	return text;
}

std::wstring combo_text(HWND combo, int index)
{
	const int length = index < 0 ? CB_ERR : ComboBox_GetLBTextLen(combo, index);
	if (length == CB_ERR) {
		return {};
	}
	std::wstring text(static_cast<size_t>(length) + 1, L'\0');
	ComboBox_GetLBText(combo, index, text.data());
	text.resize(static_cast<size_t>(length));
	return text;
}

void draw_text(HDC dc, const std::wstring &text, RECT box, COLORREF color, UINT align)
{
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, color);
	DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &box,
		  align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void fill_rect(HDC dc, const RECT &box, COLORREF color)
{
	SetDCBrushColor(dc, color);
	FillRect(dc, &box, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

// Windows hides the focus mark until the keyboard is used.
bool shows_focus(HWND hwnd)
{
	return GetFocus() == hwnd && !(SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
}

// ---- one function per kind ------------------------------------------------

void paint_button(HWND hwnd, HDC dc, const RECT &box, const State &state)
{
	const Palette &c = palette();
	const bool pressed = (Button_GetState(hwnd) & BST_PUSHED) != 0;
	const bool focus = shows_focus(hwnd);
	{
		Shapes shapes(dc, state.dpi);
		shapes.fill(box, kRadius, pressed ? c.pressed : state.hot ? c.hot : c.field);
		shapes.outline(box, kRadius, focus ? c.accent : c.border, focus ? 2.0f : 1.0f);
	}
	draw_text(dc, window_text(hwnd), box, IsWindowEnabled(hwnd) ? c.text : c.disabled, DT_CENTER);
}

void paint_checkbox(HWND hwnd, HDC dc, const RECT &box, const State &state)
{
	const Palette &c = palette();
	const bool checked = Button_GetCheck(hwnd) == BST_CHECKED;
	const bool enabled = IsWindowEnabled(hwnd) != FALSE;
	const bool is_switch = state.kind == Widget::Switch;
	const int w = state.px(is_switch ? kSwitchWidth : kBoxSize);
	const int h = state.px(is_switch ? kSwitchHeight : kBoxSize);
	const int top = (box.bottom - h) / 2;
	const RECT mark = {state.px(2), top, state.px(2) + w, top + h};

	{
		Shapes shapes(dc, state.dpi);
		const float radius = is_switch ? kSwitchHeight / 2.0f : 4.0f;
		if (checked) {
			shapes.fill(mark, radius, enabled ? c.accent : c.disabled);
		} else {
			shapes.fill(mark, radius, state.hot ? c.hot : c.field);
			shapes.outline(mark, radius, state.hot ? c.text : c.border);
		}
		const float x = static_cast<float>(mark.left);
		const float y = static_cast<float>(mark.top);
		if (is_switch) {
			const float middle = static_cast<float>(h) / 2;
			shapes.circle(x + (checked ? static_cast<float>(w) - middle : middle), y + middle,
				      shapes.scaled(checked ? 7.0f : 6.0f), checked ? c.on_accent : c.quiet);
		} else if (checked) {
			const float s = static_cast<float>(w);
			const Gdiplus::PointF tick[] = {{x + s * 0.26f, y + s * 0.52f},
							{x + s * 0.43f, y + s * 0.69f},
							{x + s * 0.75f, y + s * 0.34f}};
			shapes.polyline(tick, 3, c.on_accent, 2.0f);
		}
		if (shows_focus(hwnd)) {
			const RECT ring = {mark.left - state.px(2), mark.top - state.px(2), box.right,
					   mark.bottom + state.px(2)};
			shapes.outline(ring, kRadius, c.accent, 1.5f);
		}
	}
	const RECT text = {mark.right + state.px(kTextGap), 0, box.right, box.bottom};
	draw_text(dc, window_text(hwnd), text, enabled ? c.text : c.disabled, DT_LEFT);
}

void paint_combo(HWND hwnd, HDC dc, const RECT &box, const State &state)
{
	const Palette &c = palette();
	const bool open = ComboBox_GetDroppedState(hwnd) != FALSE;
	const bool focus = open || shows_focus(hwnd);
	const bool enabled = IsWindowEnabled(hwnd) != FALSE;
	{
		Shapes shapes(dc, state.dpi);
		shapes.fill(box, kRadius, state.hot ? c.hot : c.field);
		shapes.outline(box, kRadius, focus ? c.accent : c.border, focus ? 2.0f : 1.0f);
		const float x = static_cast<float>(box.right) - shapes.scaled(16.0f);
		const float y = static_cast<float>(box.bottom) / 2;
		const float s = shapes.scaled(4.0f);
		const Gdiplus::PointF arrow[] = {{x - s, y - s / 2}, {x, y + s / 2}, {x + s, y - s / 2}};
		shapes.polyline(arrow, 3, enabled ? c.quiet : c.disabled, 1.5f);
	}
	const RECT text = {state.px(kFieldPadding), 0, box.right - state.px(28), box.bottom};
	draw_text(dc, combo_text(hwnd, ComboBox_GetCurSel(hwnd)), text, enabled ? c.text : c.disabled, DT_LEFT);
}

void paint_slider(HWND hwnd, HDC dc, const RECT &box, const State &state)
{
	const Palette &c = palette();
	RECT channel = {}, thumb = {};
	SendMessageW(hwnd, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&channel));
	SendMessageW(hwnd, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
	const bool enabled = IsWindowEnabled(hwnd) != FALSE;
	const int middle = box.bottom / 2;
	const int half = std::max(state.px(2), 1);
	const int x = (thumb.left + thumb.right) / 2;
	const RECT all = {channel.left, middle - half, channel.right, middle + half};
	RECT filled = all;
	filled.right = std::max(x, static_cast<int>(filled.left));

	Shapes shapes(dc, state.dpi);
	shapes.fill(all, 2.0f, c.border);
	shapes.fill(filled, 2.0f, enabled ? c.accent : c.disabled);
	const float cx = static_cast<float>(x);
	const float cy = static_cast<float>(middle);
	const bool dragging = GetCapture() == hwnd;
	if (shows_focus(hwnd)) {
		shapes.circle(cx, cy, shapes.scaled(11.0f), c.accent);
		shapes.circle(cx, cy, shapes.scaled(9.5f), c.window);
	}
	shapes.circle(cx, cy, shapes.scaled(8.0f), enabled ? c.accent : c.disabled);
	if (!dragging) {
		shapes.circle(cx, cy, shapes.scaled(state.hot ? 3.5f : 5.0f), c.window);
	}
}

void paint_tabs(HWND hwnd, HDC dc, const RECT &box, const State &state)
{
	const Palette &c = palette();
	fill_rect(dc, {box.left, box.bottom - 1, box.right, box.bottom}, c.line);
	const int selected = TabCtrl_GetCurSel(hwnd);
	const int count = TabCtrl_GetItemCount(hwnd);
	for (int i = 0; i < count; ++i) {
		RECT tab;
		TabCtrl_GetItemRect(hwnd, i, &tab);
		tab.top = box.top;
		tab.bottom = box.bottom;
		wchar_t label[128] = L"";
		TCITEMW item = {};
		item.mask = TCIF_TEXT;
		item.pszText = label;
		item.cchTextMax = 128;
		TabCtrl_GetItem(hwnd, i, &item);
		const bool current = i == selected;
		draw_text(dc, label, tab, current || i == state.hot_tab ? c.text : c.quiet, DT_CENTER);

		Shapes shapes(dc, state.dpi);
		if (current) {
			const RECT bar = {tab.left + state.px(10), tab.bottom - state.px(3), tab.right - state.px(10),
					  tab.bottom};
			shapes.fill(bar, 1.5f, c.accent);
			if (shows_focus(hwnd)) {
				const RECT ring = {tab.left + state.px(3), tab.top + state.px(2),
						   tab.right - state.px(3), tab.bottom - state.px(5)};
				shapes.outline(ring, kRadius, c.accent, 1.5f);
			}
		}
	}
}

void paint(HWND hwnd, HDC target, const State &state)
{
	RECT box;
	GetClientRect(hwnd, &box);
	if (box.right <= 0 || box.bottom <= 0) {
		return;
	}
	HDC dc = CreateCompatibleDC(target);
	HBITMAP bitmap = CreateCompatibleBitmap(target, box.right, box.bottom);
	HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
	HGDIOBJ old_font = SelectObject(dc, GetWindowFont(hwnd));
	fill_rect(dc, box, state.on_field ? palette().field : palette().window);
	switch (state.kind) {
	case Widget::Button:
		paint_button(hwnd, dc, box, state);
		break;
	case Widget::CheckBox:
	case Widget::Switch:
		paint_checkbox(hwnd, dc, box, state);
		break;
	case Widget::ComboBox:
		paint_combo(hwnd, dc, box, state);
		break;
	case Widget::Slider:
		paint_slider(hwnd, dc, box, state);
		break;
	case Widget::Tabs:
		paint_tabs(hwnd, dc, box, state);
		break;
	}
	BitBlt(target, 0, 0, box.right, box.bottom, dc, 0, 0, SRCCOPY);
	SelectObject(dc, old_font);
	SelectObject(dc, old_bitmap);
	DeleteObject(bitmap);
	DeleteDC(dc);
}

// ---- messages -------------------------------------------------------------

void track_pointer(HWND hwnd, State &state, LPARAM lparam)
{
	int tab = -1;
	if (state.kind == Widget::Tabs) {
		TCHITTESTINFO hit = {{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)}, 0};
		tab = TabCtrl_HitTest(hwnd, &hit);
	}
	if (!state.hot || tab != state.hot_tab) {
		state.hot = true;
		state.hot_tab = tab;
		InvalidateRect(hwnd, nullptr, FALSE);
		TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, hwnd, 0};
		TrackMouseEvent(&track);
	}
}

LRESULT CALLBACK widget_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id, DWORD_PTR ref)
{
	auto *state = reinterpret_cast<State *>(ref);
	switch (message) {
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT: {
		PAINTSTRUCT info;
		HDC dc = BeginPaint(hwnd, &info);
		paint(hwnd, dc, *state);
		EndPaint(hwnd, &info);
		return 0;
	}
	case WM_PRINTCLIENT:
		paint(hwnd, reinterpret_cast<HDC>(wparam), *state);
		return 0;
	case WM_MOUSEMOVE:
		track_pointer(hwnd, *state, lparam);
		break;
	case WM_MOUSELEAVE:
		state->hot = false;
		state->hot_tab = -1;
		InvalidateRect(hwnd, nullptr, FALSE);
		break;
	// Everything that changes the look. Some controls draw themselves right
	// away here, so draw again afterwards.
	case WM_SETFOCUS:
	case WM_KILLFOCUS:
	case WM_ENABLE:
	case WM_SETTEXT:
	case WM_LBUTTONDOWN:
	case WM_LBUTTONUP:
	case WM_CAPTURECHANGED:
	case WM_KEYDOWN:
	case WM_KEYUP:
	case WM_UPDATEUISTATE:
	case BM_SETCHECK:
	case BM_SETSTATE:
	case CB_SETCURSEL:
	case CB_SHOWDROPDOWN:
	case TBM_SETPOS:
	case TCM_SETCURSEL: {
		const LRESULT result = DefSubclassProc(hwnd, message, wparam, lparam);
		InvalidateRect(hwnd, nullptr, FALSE);
		return result;
	}
	case WM_NCDESTROY:
		RemoveWindowSubclass(hwnd, widget_proc, id);
		delete state;
		break;
	}
	return DefSubclassProc(hwnd, message, wparam, lparam);
}

} // namespace

void start_drawing()
{
	Gdiplus::GdiplusStartupInput input;
	Gdiplus::GdiplusStartup(&g_gdiplus, &input, nullptr);
}

void stop_drawing()
{
	Gdiplus::GdiplusShutdown(g_gdiplus);
}

void set_widget(HWND control, Widget kind, int dpi, bool on_field)
{
	SetWindowSubclass(control, widget_proc, 1, reinterpret_cast<DWORD_PTR>(new State{kind, dpi, on_field}));
	recolor_widget(control, kind);
}

void recolor_widget(HWND control, Widget kind)
{
	if (kind == Widget::ComboBox) {
		COMBOBOXINFO info = {sizeof(info)};
		if (GetComboBoxInfo(control, &info)) {
			color_system_parts(info.hwndList);
		}
	}
	InvalidateRect(control, nullptr, FALSE);
}

int widget_width(HWND control, Widget kind, int dpi)
{
	const auto px = [dpi](int value) {
		return MulDiv(value, dpi, 96);
	};
	const std::wstring text = window_text(control);
	SIZE size = {};
	HDC dc = GetDC(control);
	HGDIOBJ old = SelectObject(dc, GetWindowFont(control));
	GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
	SelectObject(dc, old);
	ReleaseDC(control, dc);
	switch (kind) {
	case Widget::CheckBox:
		return size.cx + px(2 + kBoxSize + kTextGap + 6);
	case Widget::Switch:
		return size.cx + px(2 + kSwitchWidth + kTextGap + 6);
	default:
		return size.cx + px(32);
	}
}

void set_combo_height(HWND combo, int height, int dpi)
{
	// Windows adds the same border around the text in every case.
	ComboBox_SetItemHeight(combo, -1, height);
	RECT box;
	GetWindowRect(combo, &box);
	ComboBox_SetItemHeight(combo, -1, height - ((box.bottom - box.top) - height));
	ComboBox_SetItemHeight(combo, 0, MulDiv(28, dpi, 96));
}

void draw_combo_item(const DRAWITEMSTRUCT &item, int dpi)
{
	if (item.itemState & ODS_COMBOBOXEDIT) {
		InvalidateRect(item.hwndItem, nullptr, FALSE); // paint_combo draws this part
		return;
	}
	const Palette &c = palette();
	const bool selected = (item.itemState & ODS_SELECTED) != 0;
	fill_rect(item.hDC, item.rcItem, selected ? c.pressed : c.field);
	if (selected) {
		RECT bar = item.rcItem;
		bar.right = bar.left + MulDiv(3, dpi, 96);
		fill_rect(item.hDC, bar, c.accent);
	}
	RECT text = item.rcItem;
	text.left += MulDiv(kFieldPadding, dpi, 96);
	draw_text(item.hDC, combo_text(item.hwndItem, static_cast<int>(item.itemID)), text, c.text, DT_LEFT);
}

void draw_edit_frame(HDC dc, const RECT &box, bool focused, int dpi)
{
	const Palette &c = palette();
	Shapes shapes(dc, dpi);
	shapes.fill(box, kRadius, c.field);
	shapes.outline(box, kRadius, focused ? c.accent : c.border, focused ? 2.0f : 1.0f);
}

} // namespace ofgs
