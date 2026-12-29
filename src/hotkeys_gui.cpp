/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file hotkeys_gui.cpp Editor for hotkeys, as shown in the game options window. */

#include "stdafx.h"
#include "hotkeys_gui.h"
#include "fontcache.h"
#include "openttd.h"
#include "settingentry_gui.h"
#include "settings_type.h"
#include "sound_func.h"
#include "string_func.h"
#include "strings_func.h"
#include "textbuf_gui.h"
#include "textfile_type.h"
#include "core/utf8.hpp"
#include "video/video_driver.hpp"
#include <utility>

#include "widgets/settings_widget.h"

#include "table/sprites.h"
#include "table/strings.h"

#include "safeguards.h"

static constexpr uint HOTKEY_INFO_LINES = 3; ///< Number of lines for information about the selected hotkey.

/** Names of the keys that are not named after the character they type. */
static constexpr std::pair<WindowKeyCodes, StringID> _key_names[] = {
	{WKC_ESC, STR_HOTKEY_KEY_ESC},
	{WKC_BACKSPACE, STR_HOTKEY_KEY_BACKSPACE},
	{WKC_INSERT, STR_HOTKEY_KEY_INSERT},
	{WKC_DELETE, STR_HOTKEY_KEY_DELETE},
	{WKC_PAGEUP, STR_HOTKEY_KEY_PAGE_UP},
	{WKC_PAGEDOWN, STR_HOTKEY_KEY_PAGE_DOWN},
	{WKC_END, STR_HOTKEY_KEY_END},
	{WKC_HOME, STR_HOTKEY_KEY_HOME},
	{WKC_LEFT, STR_HOTKEY_KEY_LEFT},
	{WKC_UP, STR_HOTKEY_KEY_UP},
	{WKC_RIGHT, STR_HOTKEY_KEY_RIGHT},
	{WKC_DOWN, STR_HOTKEY_KEY_DOWN},
	{WKC_RETURN, STR_HOTKEY_KEY_RETURN},
	{WKC_TAB, STR_HOTKEY_KEY_TAB},
	{WKC_SPACE, STR_HOTKEY_KEY_SPACE},
	{WKC_PAUSE, STR_HOTKEY_KEY_PAUSE},
	{WKC_NUM_ENTER, STR_HOTKEY_KEY_NUMPAD_ENTER},
};

/** Characters of the keys that are named after the character they type with a US keyboard layout, except for letters and digits. */
static constexpr std::pair<WindowKeyCodes, std::string_view> _key_characters[] = {
	{WKC_BACKQUOTE, "`"},
	{WKC_SLASH, "/"},
	{WKC_SEMICOLON, ";"},
	{WKC_EQUALS, "="},
	{WKC_L_BRACKET, "["},
	{WKC_BACKSLASH, "\\"},
	{WKC_R_BRACKET, "]"},
	{WKC_SINGLEQUOTE, "'"},
	{WKC_COMMA, ","},
	{WKC_PERIOD, "."},
	{WKC_MINUS, "-"},
};

/** Characters of the keys on the numerical keyboard, except for digits. */
static constexpr std::pair<WindowKeyCodes, std::string_view> _numpad_characters[] = {
	{WKC_NUM_DIV, "/"},
	{WKC_NUM_MUL, "*"},
	{WKC_NUM_MINUS, "-"},
	{WKC_NUM_PLUS, "+"},
	{WKC_NUM_DECIMAL, "."},
};

/**
 * Check whether we can show the label of a key to the user.
 * @param label The label, as given by the video driver.
 * @return True iff there is a label, and the font has all of its characters.
 */
static bool CanShowKeyLabel(std::string_view label)
{
	FontCache *font = FontCache::Get(FontSize::Normal);
	return !label.empty() && std::ranges::all_of(Utf8View(label), [font](char32_t c) {
		return IsValidChar(c, CS_ALPHANUMERAL) && !IsWhitespace(c) && font->MapCharToGlyph(c) != 0;
	});
}

/**
 * Get the name of a key.
 * @param key The key, without any modifiers.
 * @return The name to show to the user.
 */
static std::string GetKeyName(uint8_t key)
{
	/* The config file can bind hotkeys to only a modifier. */
	if (key == WKC_NONE) return {};

	if (IsInsideMM(key, WKC_F1, WKC_F12 + 1)) return GetString(STR_HOTKEY_KEY_FUNCTION, key - WKC_F1 + 1);

	auto name = std::ranges::find(_key_names, key, &std::pair<WindowKeyCodes, StringID>::first);
	if (name != std::end(_key_names)) return GetString(name->second);

	auto numpad = std::ranges::find(_numpad_characters, key, &std::pair<WindowKeyCodes, std::string_view>::first);
	if (numpad != std::end(_numpad_characters)) return GetString(STR_HOTKEY_KEY_NUMPAD, std::string{numpad->second});

	/* Digits are also on the numerical keyboard, and with some layouts those above the letters need Shift. So always name those as digit. */
	if (!IsInsideMM(key, '0', '9' + 1)) {
		std::string label = VideoDriver::GetInstance()->GetKeyLabel(key);
		if (CanShowKeyLabel(label)) return label;
	}

	auto character = std::ranges::find(_key_characters, key, &std::pair<WindowKeyCodes, std::string_view>::first);
	if (character != std::end(_key_characters)) return std::string{character->second};

	/* What is left are the letters and digits. */
	return std::string(1, static_cast<char>(key));
}

/**
 * Get the name of a keycode.
 * @param keycode The keycode, including modifiers.
 * @return The name to show to the user.
 */
static std::string GetKeycodeName(uint16_t keycode)
{
	std::string name = GetKeyName(GB(keycode, 0, 8));
	bool ctrl = (keycode & WKC_CTRL) != 0;
	bool meta = (keycode & WKC_META) != 0;
#if defined(__APPLE__)
	/* Name the keys the user has to press, see OTTD_CocoaView::internalHandleKeycode. */
	if (_settings_client.gui.right_mouse_btn_emulation == RMBE_CONTROL) std::swap(ctrl, meta);
	if (meta) name = GetString(STR_HOTKEY_KEY_COMMAND, std::move(name));
#else
	if (meta) name = GetString(STR_HOTKEY_KEY_META, std::move(name));
#endif
	if (keycode & WKC_SHIFT) name = GetString(STR_HOTKEY_KEY_SHIFT, std::move(name));
	if (keycode & WKC_ALT) name = GetString(STR_HOTKEY_KEY_ALT, std::move(name));
	if (ctrl) name = GetString(STR_HOTKEY_KEY_CTRL, std::move(name));
	if (keycode & WKC_GLOBAL_HOTKEY) name = GetString(STR_HOTKEYS_GLOBAL_KEY, std::move(name));
	return name;
}

/**
 * Get the names of several keycodes.
 * @param keycodes The keycodes, including modifiers.
 * @return The names to show to the user.
 */
static std::string GetKeycodeNames(const std::set<uint16_t> &keycodes)
{
	if (keycodes.empty()) return GetString(STR_HOTKEYS_NOT_BOUND);

	std::string names;
	for (uint16_t keycode : keycodes) {
		if (!names.empty()) names += GetListSeparator();
		names += GetKeycodeName(keycode);
	}
	return names;
}

/**
 * Get the names of several hotkeys, together with where they can be used.
 * @param hotkeys The hotkeys.
 * @return The names to show to the user.
 */
static std::string GetHotkeyNames(const std::vector<HotkeyReference> &hotkeys)
{
	std::string names;
	for (const HotkeyReference &ref : hotkeys) {
		if (!names.empty()) names += GetListSeparator();
		names += GetString(STR_HOTKEYS_INFO_CONFLICT_ITEM, ref.hotkey->GetDescription(), ref.list->title);
	}
	return names;
}

/** Initialise the editor. To be called once the widgets of the window exist. */
void HotkeyEditor::Init()
{
	this->vscroll = this->window.GetScrollbar(WID_GO_HOTKEY_SCROLLBAR);
	this->window.querystrings[WID_GO_HOTKEY_FILTER] = &this->filter_editbox;
	this->filter_editbox.cancel_button = QueryString::ACTION_CLEAR;
}

/** Handle the window being resized. */
void HotkeyEditor::OnResize()
{
	this->vscroll->SetCapacityFromWidget(&this->window, WID_GO_HOTKEY_LIST, WidgetDimensions::scaled.framerect.Vertical());
}

/** Handle the hotkeys, or how to show them, being changed. */
void HotkeyEditor::OnInvalidateData()
{
	this->BuildRows();
	this->UpdateButtons();
}

/** Handle the user changing the text in the filter. */
void HotkeyEditor::OnFilterChanged()
{
	bool was_empty = this->filter.IsEmpty();
	this->filter.SetFilterTerm(this->filter_editbox.text.GetText());
	if (was_empty && !this->filter.IsEmpty()) {
		/* Show what was found. */
		for (const HotkeyList *list : GetHotkeyLists()) this->unfolded.insert(list);
	}
	this->window.InvalidateData();
}

/**
 * Check whether a hotkey is hidden by the filter.
 * @param list The list with the hotkey.
 * @param hotkey The hotkey to check.
 * @return True iff the hotkey should not be shown.
 */
bool HotkeyEditor::IsFiltered(const HotkeyList &list, const Hotkey &hotkey)
{
	if (this->filter.IsEmpty()) return false;

	this->filter.ResetState();
	this->filter.AddLine(GetString(list.title));
	this->filter.AddLine(hotkey.GetDescription());
	for (uint16_t keycode : hotkey.keycodes) this->filter.AddLine(GetKeycodeName(keycode));
	return !this->filter.GetState();
}

/** Determine which rows to show in the list. */
void HotkeyEditor::BuildRows()
{
	/* Start with the hotkeys that always work. */
	std::vector<std::tuple<bool, std::string, HotkeyList *>> lists;
	for (HotkeyList *list : GetHotkeyLists()) {
		lists.emplace_back(!list->flags.Test(HotkeyListFlag::AlwaysActive), GetString(list->title), list);
	}
	std::ranges::sort(lists, [](const auto &a, const auto &b) {
		if (std::get<bool>(a) != std::get<bool>(b)) return std::get<bool>(a) < std::get<bool>(b);
		return StrNaturalCompare(std::get<std::string>(a), std::get<std::string>(b)) < 0;
	});

	this->rows.clear();
	for (const auto &[_, title, list] : lists) {
		bool has_title = false;
		for (Hotkey &hotkey : list->GetHotkeys()) {
			if (this->IsFiltered(*list, hotkey)) continue;

			if (!has_title) this->rows.emplace_back(list);
			has_title = true;
			if (!this->unfolded.contains(list)) break;

			if (hotkey.keycodes.empty()) this->rows.emplace_back(list, &hotkey);
			for (uint16_t keycode : hotkey.keycodes) this->rows.emplace_back(list, &hotkey, keycode);
		}
	}
	this->vscroll->SetCount(this->rows.size());

	if (std::ranges::find(this->rows, this->selected) == std::end(this->rows)) this->selected = {};
}

/** Update the state of all buttons. */
void HotkeyEditor::UpdateButtons()
{
	const auto &[list, hotkey, keycode] = this->selected;

	this->window.SetWidgetDisabledState(WID_GO_HOTKEY_CHANGE, hotkey == nullptr);
	this->window.SetWidgetDisabledState(WID_GO_HOTKEY_ADD, hotkey == nullptr);
	this->window.SetWidgetDisabledState(WID_GO_HOTKEY_REMOVE, keycode == 0);
	this->window.SetWidgetDisabledState(WID_GO_HOTKEY_RESET, hotkey == nullptr || hotkey->IsDefault());

	this->window.SetWidgetDisabledState(WID_GO_HOTKEY_GLOBAL_BUTTON, keycode == 0 || list->global_hotkey_handler == nullptr);
	this->window.SetWidgetLoweredState(WID_GO_HOTKEY_GLOBAL_BUTTON, keycode != 0 && (list->flags.Test(HotkeyListFlag::AlwaysActive) || (keycode & WKC_GLOBAL_HOTKEY) != 0));

	this->window.SetWidgetDisabledState(WID_GO_HOTKEY_EXPAND_ALL, this->unfolded.size() == GetHotkeyLists().size());
	this->window.SetWidgetDisabledState(WID_GO_HOTKEY_COLLAPSE_ALL, this->unfolded.empty());
}

/**
 * Handle a click in the window.
 * @param pt Position of the click.
 * @param widget The clicked widget. This might be a widget that is not ours.
 * @param click_count Number of fast consecutive clicks at the same position.
 */
void HotkeyEditor::OnClick(Point pt, WidgetID widget, int click_count)
{
	/* While waiting for a key, the only thing the buttons for that do is to stop waiting. */
	if (this->StopCapture() && (widget == WID_GO_HOTKEY_CHANGE || widget == WID_GO_HOTKEY_ADD)) return;

	if (!this->unbound.empty()) {
		this->unbound.clear();
		this->window.SetWidgetDirty(WID_GO_HOTKEY_INFO);
	}

	switch (widget) {
		case WID_GO_HOTKEY_LIST: {
			auto it = this->vscroll->GetScrolledItemFromWidget(this->rows, pt.y, &this->window, WID_GO_HOTKEY_LIST, WidgetDimensions::scaled.framerect.top);
			if (it != std::end(this->rows)) this->ClickRow(Row{*it}, click_count);
			break;
		}

		case WID_GO_HOTKEY_EXPAND_ALL:
			for (const HotkeyList *list : GetHotkeyLists()) this->unfolded.insert(list);
			this->window.InvalidateData();
			break;

		case WID_GO_HOTKEY_COLLAPSE_ALL:
			this->unfolded.clear();
			this->window.InvalidateData();
			break;

		case WID_GO_HOTKEY_CHANGE:
			this->StartCapture(WID_GO_HOTKEY_CHANGE, this->selected.keycode);
			break;

		case WID_GO_HOTKEY_ADD:
			this->StartCapture(WID_GO_HOTKEY_ADD, 0);
			break;

		case WID_GO_HOTKEY_REMOVE:
			this->selected.hotkey->RemoveKeycode(this->selected.keycode);
			this->selected.keycode = this->selected.hotkey->keycodes.empty() ? 0 : *this->selected.hotkey->keycodes.begin();
			this->OnHotkeysChanged();
			break;

		case WID_GO_HOTKEY_RESET:
			this->selected.hotkey->ResetToDefault();
			this->selected.keycode = this->selected.hotkey->keycodes.empty() ? 0 : *this->selected.hotkey->keycodes.begin();
			this->OnHotkeysChanged();
			break;

		case WID_GO_HOTKEY_GLOBAL_BUTTON:
			this->RequestBindSelected(this->selected.keycode, this->selected.keycode ^ WKC_GLOBAL_HOTKEY);
			break;
	}
}

/**
 * Handle a click on a row in the list.
 * @param row The clicked row.
 * @param click_count Number of fast consecutive clicks at the same position.
 */
void HotkeyEditor::ClickRow(const Row &row, int click_count)
{
	if (row.hotkey == nullptr) {
		if (this->unfolded.erase(row.list) == 0) this->unfolded.insert(row.list);
		this->window.InvalidateData();
		return;
	}

	bool is_double_click = click_count > 1 && this->selected == row;
	this->selected = row;
	this->window.InvalidateData();
	if (is_double_click) this->StartCapture(WID_GO_HOTKEY_CHANGE, row.keycode);
}

/**
 * Bind the selected hotkey to the next key the user presses.
 * @param button The button to show as active while waiting for the key.
 * @param old_keycode The keycode to replace, or 0 to only add a keycode.
 */
void HotkeyEditor::StartCapture(WidgetID button, uint16_t old_keycode)
{
	/* Video drivers do not pass on all keys when an edit box has the focus. */
	this->window.UnfocusFocusedWidget();

	StartHotkeyCapture([this, old_keycode](std::optional<uint16_t> pressed) {
		this->StopCapture();
		if (!pressed.has_value()) return;

		uint16_t keycode = *pressed;
		if (this->selected.list->flags.Test(HotkeyListFlag::HeldDown)) keycode = GB(keycode, 0, 8);
		keycode |= old_keycode & WKC_GLOBAL_HOTKEY;
		/* Choosing a key that the hotkey already has as global key should not silently make it a normal key. */
		if (this->selected.hotkey->keycodes.contains(keycode | WKC_GLOBAL_HOTKEY)) keycode |= WKC_GLOBAL_HOTKEY;

		SndClickBeep();
		this->RequestBindSelected(old_keycode, keycode);
	});
	this->capturing = true;

	this->window.LowerWidget(button);
	this->window.SetDirty();
}

/**
 * Bind the selected hotkey to a key. When other hotkeys use that key, first ask the user whether to take it from them.
 * @param old_keycode The keycode to replace, or 0 to only add a keycode.
 * @param keycode The new keycode.
 */
void HotkeyEditor::RequestBindSelected(uint16_t old_keycode, uint16_t keycode)
{
	std::vector<HotkeyReference> conflicts = FindConflictingHotkeys(*this->selected.list, *this->selected.hotkey, keycode);
	if (conflicts.empty()) {
		this->BindSelected(old_keycode, keycode);
		return;
	}

	this->pending = {this->selected, old_keycode, keycode};
	ShowQuery(
		GetEncodedString(STR_HOTKEYS_REASSIGN_CONFIRMATION_DIALOG_CAPTION),
		GetEncodedString(STR_HOTKEYS_REASSIGN_CONFIRMATION_DIALOG_TEXT, GetKeycodeName(keycode), GetHotkeyNames(conflicts), this->selected.hotkey->GetDescription()),
		&this->window,
		this->reassign_callback
	);
}

/**
 * Handle the answer to whether to take a key from other hotkeys.
 * @param confirmed Whether the user wants the key to be taken.
 */
void HotkeyEditor::OnReassignConfirmed(bool confirmed)
{
	PendingBinding pending = std::exchange(this->pending, {});
	if (!confirmed || pending.row.hotkey == nullptr) return;

	/* The user might have selected another row in the meantime. */
	this->selected = pending.row;
	this->BindSelected(pending.old_keycode, pending.keycode);
}

/**
 * Bind the selected hotkey to a key, at the expense of any conflicting hotkeys.
 * @param old_keycode The keycode to replace, or 0 to only add a keycode.
 * @param keycode The new keycode.
 */
void HotkeyEditor::BindSelected(uint16_t old_keycode, uint16_t keycode)
{
	this->selected.hotkey->ReplaceKeycode(old_keycode, keycode);
	this->selected.keycode = keycode;
	this->unbound = UnbindConflictingHotkeys(*this->selected.list, *this->selected.hotkey, keycode);
	this->OnHotkeysChanged();
}

/**
 * Stop waiting for the user to press a key.
 * @return True iff we were waiting for a key.
 */
bool HotkeyEditor::StopCapture()
{
	if (!this->capturing) return false;

	StopHotkeyCapture();
	this->capturing = false;

	this->window.RaiseWidget(WID_GO_HOTKEY_CHANGE);
	this->window.RaiseWidget(WID_GO_HOTKEY_ADD);
	this->window.SetDirty();
	return true;
}

/** Reset all hotkeys in the game to their default. */
void HotkeyEditor::ResetAll()
{
	for (HotkeyList *list : GetHotkeyLists()) {
		for (Hotkey &hotkey : list->GetHotkeys()) hotkey.ResetToDefault();
	}
	this->OnHotkeysChanged();
}

/** Store the changed hotkeys, and show the changes. */
void HotkeyEditor::OnHotkeysChanged()
{
	if (_save_config) SaveHotkeysToConfig();

	this->window.InvalidateData();

	/* The rows of a hotkey are sorted by keycode, so the selected one might have moved. */
	auto it = std::ranges::find(this->rows, this->selected);
	if (it != std::end(this->rows)) this->vscroll->ScrollTowards(static_cast<Scrollbar::size_type>(std::distance(std::begin(this->rows), it)));
}

/**
 * Update the size of a widget.
 * @param widget The widget. This might be a widget that is not ours.
 * @param[in,out] size Size of the widget.
 * @param[in,out] fill Fill step of the widget.
 * @param[in,out] resize Resize step of the widget.
 */
void HotkeyEditor::UpdateWidgetSize(WidgetID widget, Dimension &size, Dimension &fill, Dimension &resize) const
{
	switch (widget) {
		case WID_GO_HOTKEY_LIST:
			/* All tabs need to have the same resize step, so follow the list of advanced settings. */
			fill.height = resize.height = BaseSettingEntry::line_height;
			resize.width = 1;
			size.height = 8 * resize.height + WidgetDimensions::scaled.framerect.Vertical();
			break;

		case WID_GO_HOTKEY_INFO:
			size.height = HOTKEY_INFO_LINES * GetCharacterHeight(FontSize::Normal);
			break;
	}
}

/**
 * Draw the contents of a widget.
 * @param r The area to draw in.
 * @param widget The widget. This might be a widget that is not ours.
 */
void HotkeyEditor::DrawWidget(const Rect &r, WidgetID widget) const
{
	switch (widget) {
		case WID_GO_HOTKEY_LIST: {
			Rect tr = r.Shrink(WidgetDimensions::scaled.frametext, WidgetDimensions::scaled.framerect).WithHeight(BaseSettingEntry::line_height);
			if (this->rows.empty()) {
				DrawString(tr, STR_HOTKEYS_NONE);
				break;
			}

			auto [first, last] = this->vscroll->GetVisibleRangeIterators(this->rows);
			for (auto it = first; it != last; ++it) {
				/* Only name the hotkey for its first keycode, unless that is scrolled out of view. */
				this->DrawRow(tr, *it, it == first || std::prev(it)->hotkey != it->hotkey);
				tr = tr.Translate(0, BaseSettingEntry::line_height);
			}
			break;
		}

		case WID_GO_HOTKEY_INFO:
			DrawStringMultiLine(r, this->GetInfoText(), TextColour::White);
			break;
	}
}

/**
 * Draw a row in the list.
 * @param r The area of the row.
 * @param row The row to draw.
 * @param draw_name Whether to draw what the hotkey does.
 */
void HotkeyEditor::DrawRow(const Rect &r, const Row &row, bool draw_name) const
{
	bool rtl = _current_text_dir == TD_RTL;
	Rect tr = r.CentreToHeight(GetCharacterHeight(FontSize::Normal));

	if (row.hotkey == nullptr) {
		SpriteID circle = this->unfolded.contains(row.list) ? SPR_CIRCLE_UNFOLDED : SPR_CIRCLE_FOLDED;
		DrawSpriteIgnorePadding(circle, PAL_NONE, r.WithWidth(BaseSettingEntry::circle_size.width, rtl), {AlignmentH::Centre, AlignmentV::Middle});
		DrawString(tr.Indent(BaseSettingEntry::circle_size.width + WidgetDimensions::scaled.hsep_normal, rtl), row.list->title, TextColour::Orange);
		return;
	}

	bool is_selected = row == this->selected;
	if (is_selected) GfxFillRect(r, GetColourGradient(Colours::Mauve, Shade::Dark));

	int keys_width = tr.Width() * 2 / 5;
	if (draw_name) {
		Rect name_rect = tr.Indent(BaseSettingEntry::circle_size.width + WidgetDimensions::scaled.hsep_normal, rtl).Indent(keys_width + WidgetDimensions::scaled.hsep_wide, !rtl);
		DrawString(name_rect, row.hotkey->GetDescription(), is_selected ? TextColour::White : TextColour::LightBlue);
	}

	Rect key_rect = tr.WithWidth(keys_width, !rtl);
	if (row.keycode == 0) {
		DrawString(key_rect, STR_HOTKEYS_NOT_BOUND, TextColour::Silver);
	} else {
		TextColour colour = is_selected ? TextColour::White : TextColour::Gold;
		if (!FindConflictingHotkeys(*row.list, *row.hotkey, row.keycode).empty()) colour = TextColour::Red;
		DrawString(key_rect, GetKeycodeName(row.keycode), colour);
	}
}

/**
 * Get the information to show about the selected hotkey.
 * @return Text with multiple lines.
 */
std::string HotkeyEditor::GetInfoText() const
{
	const auto &[list, hotkey, keycode] = this->selected;
	if (hotkey == nullptr) return GetString(STR_HOTKEYS_INFO_SELECT);
	if (this->capturing) return GetString(STR_HOTKEYS_INFO_PRESS_KEY, hotkey->GetDescription());

	std::string text = GetString(STR_HOTKEYS_INFO_DEFAULT, hotkey->GetDescription(), GetKeycodeNames(hotkey->default_keycodes));
	if (keycode == 0) return text;

	auto add_hotkeys = [&text](StringID str, const std::vector<HotkeyReference> &hotkeys) {
		if (hotkeys.empty()) return;

		text += '\n';
		text += GetString(str, GetHotkeyNames(hotkeys));
	};
	add_hotkeys(STR_HOTKEYS_INFO_UNBOUND, this->unbound);
	add_hotkeys(STR_HOTKEYS_INFO_CONFLICT, FindConflictingHotkeys(*list, *hotkey, keycode));
	return text;
}
