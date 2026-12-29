/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file hotkeys.cpp Implementation of hotkey related functions. */

#include "stdafx.h"
#include "core/backup_type.hpp"
#include "gfx_func.h"
#include "hotkeys.h"
#include "ini_type.h"
#include "string_func.h"
#include "strings_func.h"
#include "tilehighlight_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "core/string_consumer.hpp"
#include "video/video_driver.hpp"
#include <utility>

#include "table/strings.h"

#include "safeguards.h"

std::string _hotkeys_file;

/**
 * List of all HotkeyLists.
 * This is a pointer to ensure initialisation order with the various static HotkeyList instances.
 */
static std::vector<HotkeyList*> *_hotkey_lists = nullptr;

/** Hotkeys that do something for as long as their key is held down. @see IsHotkeyHeld */
static HotkeyList _held_hotkeys{"held", STR_HOTKEYS_HELD, {HotkeyListFlag::AlwaysActive, HotkeyListFlag::HeldDown}, {
	Hotkey(WKC_LEFT, "scroll_left", STR_HOTKEY_SCROLL_LEFT, HeldHotkey::ScrollLeft),
	Hotkey(WKC_UP, "scroll_up", STR_HOTKEY_SCROLL_UP, HeldHotkey::ScrollUp),
	Hotkey(WKC_RIGHT, "scroll_right", STR_HOTKEY_SCROLL_RIGHT, HeldHotkey::ScrollRight),
	Hotkey(WKC_DOWN, "scroll_down", STR_HOTKEY_SCROLL_DOWN, HeldHotkey::ScrollDown),
	Hotkey(WKC_TAB, "fast_forward", STR_HOTKEY_HOLD_FAST_FORWARD, HeldHotkey::FastForward),
}};

static HotkeyCaptureCallback _hotkey_capture; ///< Who to tell about the next key press, if anyone.
static uint _hotkey_capture_number = 0; ///< Number of the last started capture, to tell captures apart.
static uint8_t _captured_key = WKC_NONE; ///< The key that was last captured, until it is released.
static std::set<uint8_t> _used_keys; ///< Keys that triggered a hotkey with modifiers, until they are released.
static std::set<uint8_t> _held_down_keys; ///< Keys that are in use for the hotkeys that are held down, until they are released.
static bool _ctrl_used_for_tool = false; ///< Whether a tool was active since Ctrl got pressed, until it is released.

/** String representation of a keycode */
struct KeycodeNames {
	const std::string_view name; ///< Name of the keycode
	WindowKeyCodes keycode; ///< The keycode
};

/** Array of non-standard keycodes that can be used in the hotkeys config file. */
static const std::initializer_list<KeycodeNames> _keycode_to_name = {
	{"SHIFT", WKC_SHIFT},
	{"CTRL", WKC_CTRL},
	{"ALT", WKC_ALT},
	{"META", WKC_META},
	{"GLOBAL", WKC_GLOBAL_HOTKEY},
	{"ESC", WKC_ESC},
	{"BACKSPACE", WKC_BACKSPACE},
	{"INS", WKC_INSERT},
	{"DEL", WKC_DELETE},
	{"PAGEUP", WKC_PAGEUP},
	{"PAGEDOWN", WKC_PAGEDOWN},
	{"END", WKC_END},
	{"HOME", WKC_HOME},
	{"LEFT", WKC_LEFT},
	{"UP", WKC_UP},
	{"RIGHT", WKC_RIGHT},
	{"DOWN", WKC_DOWN},
	{"RETURN", WKC_RETURN},
	{"TAB", WKC_TAB},
	{"SPACE", WKC_SPACE},
	{"F1", WKC_F1},
	{"F2", WKC_F2},
	{"F3", WKC_F3},
	{"F4", WKC_F4},
	{"F5", WKC_F5},
	{"F6", WKC_F6},
	{"F7", WKC_F7},
	{"F8", WKC_F8},
	{"F9", WKC_F9},
	{"F10", WKC_F10},
	{"F11", WKC_F11},
	{"F12", WKC_F12},
	{"BACKQUOTE", WKC_BACKQUOTE},
	{"PAUSE", WKC_PAUSE},
	{"NUM_DIV", WKC_NUM_DIV},
	{"NUM_MUL", WKC_NUM_MUL},
	{"NUM_MINUS", WKC_NUM_MINUS},
	{"NUM_PLUS", WKC_NUM_PLUS},
	{"NUM_ENTER", WKC_NUM_ENTER},
	{"NUM_DOT", WKC_NUM_DECIMAL},
	{"SLASH", WKC_SLASH},
	{"/", WKC_SLASH}, /* deprecated, use SLASH */
	{"SEMICOLON", WKC_SEMICOLON},
	{";", WKC_SEMICOLON}, /* deprecated, use SEMICOLON */
	{"EQUALS", WKC_EQUALS},
	{"=", WKC_EQUALS}, /* deprecated, use EQUALS */
	{"L_BRACKET", WKC_L_BRACKET},
	{"[", WKC_L_BRACKET}, /* deprecated, use L_BRACKET */
	{"BACKSLASH", WKC_BACKSLASH},
	{"\\", WKC_BACKSLASH}, /* deprecated, use BACKSLASH */
	{"R_BRACKET", WKC_R_BRACKET},
	{"]", WKC_R_BRACKET}, /* deprecated, use R_BRACKET */
	{"SINGLEQUOTE", WKC_SINGLEQUOTE},
	{"'", WKC_SINGLEQUOTE}, /* deprecated, use SINGLEQUOTE */
	{"COMMA", WKC_COMMA},
	{"PERIOD", WKC_PERIOD},
	{".", WKC_PERIOD}, /* deprecated, use PERIOD */
	{"MINUS", WKC_MINUS},
	{"-", WKC_MINUS}, /* deprecated, use MINUS */
};

/**
 * Try to parse a single part of a keycode.
 * @param keystr Input.
 * @return A keycode if a match is found.
 */
static std::optional<uint16_t> ParseCode(std::string_view keystr)
{
	keystr = StrTrimView(keystr, StringConsumer::WHITESPACE_NO_NEWLINE);
	for (const auto &kn : _keycode_to_name) {
		if (StrEqualsIgnoreCase(keystr, kn.name)) {
			return kn.keycode;
		}
	}
	if (keystr.size() == 1) {
		auto c = keystr[0];
		if (c >= 'a' && c <= 'z') return c - ('a'-'A');
		/* Ignore invalid keycodes */
		if (static_cast<uint8_t>(c) < 128) return c;
	}
	return std::nullopt;
}

/**
 * Parse a string representation of a keycode.
 * @param keystr Input.
 * @return A valid keycode or std::nullopt.
 */
static std::optional<uint16_t> ParseKeycode(std::string_view keystr)
{
	if (keystr.empty()) return std::nullopt;
	StringConsumer consumer{keystr};
	uint16_t keycode = 0;
	while (consumer.AnyBytesLeft()) {
		auto cur = consumer.ReadUntilChar('+', StringConsumer::SKIP_ONE_SEPARATOR);
		auto code = ParseCode(cur);
		if (!code.has_value()) return std::nullopt;
		if (*code & WKC_SPECIAL_KEYS) {
			/* Some completely wrong keycode we don't support. */
			if (*code & ~WKC_SPECIAL_KEYS) return std::nullopt;
			keycode |= *code;
		} else {
			/* Ignore the code if it has more then 1 letter. */
			if (keycode & ~WKC_SPECIAL_KEYS) return std::nullopt;
			keycode |= *code;
		}
	}
	return keycode;
}

/**
 * Parse a string to the keycodes it represents
 * @param hotkey The hotkey object to add the keycodes to
 * @param value The string to parse
 */
static void ParseHotkeys(Hotkey &hotkey, std::string_view value)
{
	StringConsumer consumer{value};
	while (consumer.AnyBytesLeft()) {
		auto keystr = consumer.ReadUntilChar(',', StringConsumer::SKIP_ONE_SEPARATOR);
		auto keycode = ParseKeycode(keystr);
		if (keycode.has_value()) hotkey.AddKeycode(*keycode);
	}
}

/**
 * Convert a hotkey to it's string representation so it can be written to the
 * config file. Separate parts of the keycode (like "CTRL" and "F1" are split
 * by a '+'.
 * @param keycode The keycode to convert to a string.
 * @return A string representation of this keycode.
 */
static std::string KeycodeToString(uint16_t keycode)
{
	std::string str;
	if (keycode & WKC_GLOBAL_HOTKEY) {
		str += "GLOBAL";
	}
	if (keycode & WKC_SHIFT) {
		if (!str.empty()) str += "+";
		str += "SHIFT";
	}
	if (keycode & WKC_CTRL) {
		if (!str.empty()) str += "+";
		str += "CTRL";
	}
	if (keycode & WKC_ALT) {
		if (!str.empty()) str += "+";
		str += "ALT";
	}
	if (keycode & WKC_META) {
		if (!str.empty()) str += "+";
		str += "META";
	}
	if (!str.empty()) str += "+";
	keycode = keycode & ~WKC_SPECIAL_KEYS;

	for (const auto &kn : _keycode_to_name) {
		if (kn.keycode == keycode) {
			str += kn.name;
			return str;
		}
	}
	assert(keycode < 128);
	str.push_back(keycode);
	return str;
}

/**
 * Convert all keycodes attached to a hotkey to a single string. If multiple
 * keycodes are attached to the hotkey they are split by a comma.
 * @param hotkey The keycodes of this hotkey need to be converted to a string.
 * @return A string representation of all keycodes.
 */
std::string SaveKeycodes(const Hotkey &hotkey)
{
	std::string str;
	for (auto keycode : hotkey.keycodes) {
		if (!str.empty()) str += ",";
		str += KeycodeToString(keycode);
	}
	return str;
}

/**
 * Create a new Hotkey object with a single default keycode.
 * @param default_keycode The default keycode for this hotkey, or 0 when it is not bound by default.
 * @param name The name of this hotkey.
 * @param description What this hotkey does.
 * @param num Number of this hotkey, should be unique within the hotkey list.
 * @param description_param Parameter for the description.
 */
Hotkey::Hotkey(uint16_t default_keycode, const std::string &name, StringID description, int num, int description_param) :
	name(name),
	description(description),
	description_param(description_param),
	num(num)
{
	if (default_keycode != 0) this->AddKeycode(default_keycode);
	this->default_keycodes = this->keycodes;
}

/**
 * Create a new Hotkey object with multiple default keycodes.
 * @param default_keycodes An array of default keycodes terminated with 0.
 * @param name The name of this hotkey.
 * @param description What this hotkey does.
 * @param num Number of this hotkey, should be unique within the hotkey list.
 * @param description_param Parameter for the description.
 */
Hotkey::Hotkey(const std::vector<uint16_t> &default_keycodes, const std::string &name, StringID description, int num, int description_param) :
	name(name),
	description(description),
	description_param(description_param),
	num(num)
{
	for (uint16_t keycode : default_keycodes) {
		this->AddKeycode(keycode);
	}
	this->default_keycodes = this->keycodes;
}

/**
 * Get what this hotkey does, for showing to the user.
 * @return The description in the current language.
 */
std::string Hotkey::GetDescription() const
{
	return GetString(this->description, this->description_param);
}

/**
 * Add a keycode to this hotkey, from now that keycode will be matched
 * in addition to any previously added keycodes.
 * @param keycode The keycode to add.
 */
void Hotkey::AddKeycode(uint16_t keycode)
{
	this->keycodes.insert(keycode);
}

/**
 * Remove a keycode from this hotkey, both as normal and as global keycode.
 * @param keycode The keycode to remove.
 */
void Hotkey::RemoveKeycode(uint16_t keycode)
{
	this->keycodes.erase(keycode & ~WKC_GLOBAL_HOTKEY);
	this->keycodes.erase(keycode | WKC_GLOBAL_HOTKEY);
}

/**
 * Replace a keycode of this hotkey.
 * @param old_keycode The keycode to remove. Nothing gets removed when the hotkey is not bound to this keycode.
 * @param new_keycode The keycode to add.
 */
void Hotkey::ReplaceKeycode(uint16_t old_keycode, uint16_t new_keycode)
{
	this->RemoveKeycode(old_keycode);
	this->RemoveKeycode(new_keycode); // It might already be bound, with the other global state.
	this->AddKeycode(new_keycode);
}

/** Bind this hotkey to its default keycodes, and only those. */
void Hotkey::ResetToDefault()
{
	this->keycodes = this->default_keycodes;
}

/**
 * Create and register a list of hotkeys.
 * @param ini_group The group in the config file to store the hotkeys in.
 * @param title Where the hotkeys can be used, for showing to the user.
 * @param flags When the hotkeys are active.
 * @param items The hotkeys.
 * @param global_hotkey_handler Function to handle hotkeys with #WKC_GLOBAL_HOTKEY when their window is not open.
 */
HotkeyList::HotkeyList(const std::string &ini_group, StringID title, HotkeyListFlags flags, const std::vector<Hotkey> &items, GlobalHotkeyHandlerFunc global_hotkey_handler) :
	title(title), flags(flags), global_hotkey_handler(global_hotkey_handler), ini_group(ini_group), items(items)
{
	if (_hotkey_lists == nullptr) _hotkey_lists = new std::vector<HotkeyList*>();
	_hotkey_lists->push_back(this);
}

/** Remove ourselves from the global hotkey list. */
HotkeyList::~HotkeyList()
{
	_hotkey_lists->erase(std::ranges::find(*_hotkey_lists, this));
}

/**
 * Load HotkeyList from IniFile.
 * @param ini IniFile to load from.
 */
void HotkeyList::Load(const IniFile &ini)
{
	const IniGroup *group = ini.GetGroup(this->ini_group);
	if (group == nullptr) return;
	for (Hotkey &hotkey : this->items) {
		const IniItem *item = group->GetItem(hotkey.name);
		if (item != nullptr) {
			hotkey.keycodes.clear();
			if (item->value.has_value()) ParseHotkeys(hotkey, *item->value);
		}
	}
}

/**
 * Save HotkeyList to IniFile.
 * @param ini IniFile to save to.
 */
void HotkeyList::Save(IniFile &ini) const
{
	IniGroup &group = ini.GetOrCreateGroup(this->ini_group);
	for (const Hotkey &hotkey : this->items) {
		IniItem &item = group.GetOrCreateItem(hotkey.name);
		item.SetValue(SaveKeycodes(hotkey));
	}
}

/**
 * Check if a keycode is bound to something.
 * @param keycode The keycode that was pressed
 * @param global_only Limit the search to hotkeys defined as 'global'.
 * @return The number of the matching hotkey or -1.
 */
int HotkeyList::CheckMatch(uint16_t keycode, bool global_only) const
{
	for (const Hotkey &hotkey : this->items) {
		auto begin = hotkey.keycodes.begin();
		auto end = hotkey.keycodes.end();
		if (std::find(begin, end, keycode | WKC_GLOBAL_HOTKEY) != end || (!global_only && std::find(begin, end, keycode) != end)) {
			return hotkey.num;
		}
	}
	return -1;
}


static void SaveLoadHotkeys(bool save)
{
	IniFile ini{};
	ini.LoadFromDisk(_hotkeys_file, Subdirectory::None);

	for (HotkeyList *list : *_hotkey_lists) {
		if (save) {
			list->Save(ini);
		} else {
			list->Load(ini);
		}
	}

	if (save) ini.SaveToDisk(_hotkeys_file);
}


/** Load the hotkeys from the config file */
void LoadHotkeysFromConfig()
{
	SaveLoadHotkeys(false);
}

/** Save the hotkeys to the config file */
void SaveHotkeysToConfig()
{
	SaveLoadHotkeys(true);
}

/**
 * Call the global handler for a hotkey.
 * @note Clears shift and ctrl keystate to allow hotkeys to use modifiers.
 * @param func The global hotkey handler.
 * @param hotkey The hotkey.
 * @return EventState of the hotkey handler.
 */
static EventState HandleGlobalHotkey(HotkeyList::GlobalHotkeyHandlerFunc func, int hotkey)
{
	/* Clear global modifier keys so they do not interfere with modifiers assigned to hotkeys. */
	AutoRestoreBackup pressed_backup{_input_pressed, {}};

	return func(hotkey);
}

void HandleGlobalHotkeys([[maybe_unused]] char32_t key, uint16_t keycode)
{
	for (HotkeyList *list : *_hotkey_lists) {
		if (list->global_hotkey_handler == nullptr) continue;

		int hotkey = list->CheckMatch(keycode, true);
		if (hotkey >= 0 && HandleGlobalHotkey(list->global_hotkey_handler, hotkey) == EventState::Handled) {
			MarkKeyUsed(keycode);
			return;
		}
	}
}

/**
 * Get all lists of hotkeys in the game.
 * @return The lists, in no particular order.
 */
std::span<HotkeyList * const> GetHotkeyLists()
{
	return *_hotkey_lists;
}

/**
 * Check whether any hotkey is bound to a key.
 * @param keycode The key, including modifiers.
 * @return True iff there is a hotkey for exactly this key, regardless of whether that hotkey is currently active.
 */
bool IsKeyBound(uint16_t keycode)
{
	return std::ranges::any_of(*_hotkey_lists, [keycode](const HotkeyList *list) { return list->CheckMatch(keycode) >= 0; });
}

/**
 * Can one key press be meant for both hotkeys?
 * Hotkeys of windows intentionally take precedence over other hotkeys while their window is open, so that does not count.
 * @param a The first hotkey.
 * @param keycode_a The keycode as bound to the first hotkey.
 * @param b The second hotkey.
 * @param keycode_b The keycode as bound to the second hotkey.
 * @return True iff the keycodes would get in each other's way.
 */
static bool CanHotkeysConflict(const HotkeyReference &a, uint16_t keycode_a, const HotkeyReference &b, uint16_t keycode_b)
{
	const HotkeyList &list_a = *a.list;
	const HotkeyList &list_b = *b.list;
	bool is_held_down = list_a.flags.Test(HotkeyListFlag::HeldDown) || list_b.flags.Test(HotkeyListFlag::HeldDown);

	uint16_t ignored = WKC_GLOBAL_HOTKEY;
	if (is_held_down) ignored |= WKC_SHIFT; // Shift only changes the speed of scrolling.
	if (((keycode_a ^ keycode_b) & ~ignored) != 0) return false;
	if (&list_a == &list_b) return true;

	if (list_a.flags.Test(HotkeyListFlag::GameOnly) && list_b.flags.Test(HotkeyListFlag::EditorOnly)) return false;
	if (list_a.flags.Test(HotkeyListFlag::EditorOnly) && list_b.flags.Test(HotkeyListFlag::GameOnly)) return false;

	/* Windows do not take precedence over held down keys; both happen. */
	if (is_held_down) return true;

	/* Video drivers handle the keys for fullscreen before any window gets to see them. */
	if (IsFullscreenHotkey(*a.hotkey) || IsFullscreenHotkey(*b.hotkey)) return true;

	auto is_always_active = [](const HotkeyList &list, uint16_t keycode) {
		return list.flags.Test(HotkeyListFlag::AlwaysActive) || (list.global_hotkey_handler != nullptr && (keycode & WKC_GLOBAL_HOTKEY) != 0);
	};
	return is_always_active(list_a, keycode_a) && is_always_active(list_b, keycode_b);
}

/**
 * Find the other hotkeys that get in the way of a hotkey when they are bound to the same key.
 * @param list The list with the hotkey.
 * @param hotkey The hotkey.
 * @param keycode The keycode the hotkey is, or is going to be, bound to.
 * @return All conflicting hotkeys.
 */
std::vector<HotkeyReference> FindConflictingHotkeys(const HotkeyList &list, const Hotkey &hotkey, uint16_t keycode)
{
	std::vector<HotkeyReference> conflicts;
	for (const HotkeyList *other_list : *_hotkey_lists) {
		for (const Hotkey &other : other_list->GetHotkeys()) {
			if (&other == &hotkey) continue;
			if (std::ranges::any_of(other.keycodes, [&](uint16_t other_keycode) { return CanHotkeysConflict({&list, &hotkey}, keycode, {other_list, &other}, other_keycode); })) {
				conflicts.emplace_back(other_list, &other);
			}
		}
	}
	return conflicts;
}

/**
 * Unbind a key from all other hotkeys that get in the way of a hotkey. Their other keys remain bound.
 * @param list The list with the hotkey.
 * @param hotkey The hotkey.
 * @param keycode The keycode the hotkey is bound to.
 * @return All hotkeys that lost a key.
 */
std::vector<HotkeyReference> UnbindConflictingHotkeys(const HotkeyList &list, const Hotkey &hotkey, uint16_t keycode)
{
	std::vector<HotkeyReference> unbound;
	for (HotkeyList *other_list : *_hotkey_lists) {
		for (Hotkey &other : other_list->GetHotkeys()) {
			if (&other == &hotkey) continue;
			if (std::erase_if(other.keycodes, [&](uint16_t other_keycode) { return CanHotkeysConflict({&list, &hotkey}, keycode, {other_list, &other}, other_keycode); }) > 0) {
				unbound.emplace_back(other_list, &other);
			}
		}
	}
	return unbound;
}

/**
 * Check whether the user is holding down the key for a hotkey.
 * @param hotkey The hotkey to check.
 * @return True iff (one of) the keys is held down.
 */
bool IsHotkeyHeld(HeldHotkey hotkey)
{
	if (IsCapturingHotkey()) return false;

	auto hotkeys = _held_hotkeys.GetHotkeys();
	auto it = std::ranges::find(hotkeys, to_underlying(hotkey), &Hotkey::num);
	assert(it != std::end(hotkeys));

	return std::ranges::any_of(it->keycodes, [](uint16_t keycode) {
		uint8_t key = GB(keycode, 0, 8);
		if (IsCapturedKey(key) || _used_keys.contains(key)) return false;
		/* When typing in an edit box the keys are text, except for tab. */
		if (key != WKC_TAB && EditBoxInGlobalFocus()) return false;
		return VideoDriver::GetInstance()->IsKeyDown(key);
	});
}

/**
 * Handle a key press having triggered a hotkey.
 * A key combination is not meant for the hotkeys that are held down, so ignore its key for those until it is released.
 * It is not enough to look at the modifiers that are held down: they might get released before the key is, and without
 * such a hotkey it is fine to, for example, scroll while holding Ctrl to build something.
 * @param keycode The pressed key, including modifiers.
 */
void MarkKeyUsed(uint16_t keycode)
{
	/* Shift changes the speed of scrolling, so that is not a different key combination. */
	if ((keycode & (WKC_CTRL | WKC_ALT | WKC_META)) != 0) _used_keys.insert(GB(keycode, 0, 8));
}

/**
 * Handle a key press that might only be meant for the hotkeys that are held down, even though there are modifiers.
 * Ctrl also changes what tools do. While using it for that, scrolling should not trigger the hotkeys with Ctrl and the same key.
 * For example, with 'W' for scrolling that would abandon the game.
 * @param keycode The pressed key, including modifiers.
 * @return True iff the key press should not trigger any other hotkeys.
 */
bool HandleHeldHotkeyPress(uint16_t keycode)
{
	uint8_t key = GB(keycode, 0, 8);
	if (key == WKC_NONE) return false;

	bool is_held_hotkey = std::ranges::any_of(_held_hotkeys.GetHotkeys(), [key](const Hotkey &hotkey) {
		return std::ranges::any_of(hotkey.keycodes, [key](uint16_t other) { return GB(other, 0, 8) == key; });
	});
	if (!is_held_hotkey) return false;

	uint16_t modifiers = keycode & (WKC_CTRL | WKC_ALT | WKC_META); // Shift changes the speed of scrolling.
	if (modifiers == 0) {
		_held_down_keys.insert(key);
		return false;
	}

	/* The operating system repeats keys that are held down, with the modifiers that got pressed since. */
	if (_held_down_keys.contains(key)) return true;

	if (modifiers == WKC_CTRL && (_ctrl_used_for_tool || _thd.place_mode != HT_NONE)) {
		_held_down_keys.insert(key);
		return true;
	}
	return false;
}

/** Regularly check whether the keys that are to be ignored, or treated differently, got released. */
void UpdateReleasedKeys()
{
	auto is_released = [](uint8_t key) { return !VideoDriver::GetInstance()->IsKeyDown(key); };

	if (_captured_key != WKC_NONE && is_released(_captured_key)) _captured_key = WKC_NONE;
	std::erase_if(_used_keys, is_released);
	std::erase_if(_held_down_keys, is_released);

	/* Building something might deactivate the tool while Ctrl is still held down. */
	_ctrl_used_for_tool = IsCtrlPressed() && (_ctrl_used_for_tool || _thd.place_mode != HT_NONE);
}

/**
 * Pass the next key press to a callback, instead of handling it as usual.
 * @param callback The function to call once, with the pressed key or when the user cancels.
 */
void StartHotkeyCapture(HotkeyCaptureCallback &&callback)
{
	_hotkey_capture = std::move(callback);
	_hotkey_capture_number++;
}

/** Go back to handling key presses as usual, without telling whoever is waiting for the key press. */
void StopHotkeyCapture()
{
	_hotkey_capture = nullptr;
}

/**
 * Go back to handling key presses as usual, and tell whoever is waiting for the key press.
 * @param number The capture to cancel, see #GetHotkeyCaptureNumber. Nothing happens when it already ended.
 */
void CancelHotkeyCapture(uint number)
{
	if (IsCapturingHotkey() && number == _hotkey_capture_number) std::exchange(_hotkey_capture, nullptr)(std::nullopt);
}

/**
 * Get the number of the last started capture, which might have ended already.
 * @return The number, which is different for each capture.
 */
uint GetHotkeyCaptureNumber()
{
	return _hotkey_capture_number;
}

/**
 * Is the next key press going to be captured?
 * @return True iff there is someone waiting for the next key press.
 */
bool IsCapturingHotkey()
{
	return _hotkey_capture != nullptr;
}

/**
 * Check whether a key is the last one that was captured, and is still held down since.
 * The operating system repeats keys that are held down. Those should not immediately trigger what the key just got bound to.
 * @param keycode The pressed key, including modifiers.
 * @return True iff the key press should be ignored.
 */
bool IsCapturedKey(uint16_t keycode)
{
	uint8_t key = GB(keycode, 0, 8);
	return key != WKC_NONE && key == _captured_key;
}

/**
 * Give a key press to whoever is waiting for it.
 * @param keycode The pressed key, including modifiers.
 * @return True iff the key press should not be handled any further.
 */
bool HandleHotkeyCapture(uint16_t keycode)
{
	if (!IsCapturingHotkey()) return IsCapturedKey(keycode);

	/* Just a modifier, or a key we do not know. Wait for a key that can be bound. */
	uint8_t key = GB(keycode, 0, 8);
	if (key == WKC_NONE) return true;

	_captured_key = key;
	std::exchange(_hotkey_capture, nullptr)(keycode);
	return true;
}
