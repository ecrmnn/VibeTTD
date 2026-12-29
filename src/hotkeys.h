/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file hotkeys.h %Hotkey related functions. */

#ifndef HOTKEYS_H
#define HOTKEYS_H

#include "core/enum_type.hpp"
#include "strings_type.h"
#include "window_type.h"

/**
 * All data for a single hotkey. The name (for saving/loading a configfile), the
 * description (for showing it to the user), a list of keycodes and a number to
 * help identifying this hotkey.
 */
struct Hotkey {
	Hotkey(uint16_t default_keycode, const std::string &name, StringID description, int num, int description_param = 0);
	Hotkey(const std::vector<uint16_t> &default_keycodes, const std::string &name, StringID description, int num, int description_param = 0);

	/**
	 * Create a new Hotkey object with a single default keycode.
	 * @param default_keycode The default keycode for this hotkey, or 0 when it is not bound by default.
	 * @param name The name of this hotkey.
	 * @param description What this hotkey does.
	 * @param num Number of this hotkey, should be unique within the hotkey list.
	 */
	template <typename EnumType> requires is_scoped_enum_v<EnumType>
	Hotkey(uint16_t default_keycode, const std::string &name, StringID description, EnumType num) : Hotkey(default_keycode, name, description, to_underlying(num)) {}

	/**
	 * Create a new Hotkey object with multiple default keycodes.
	 * @param default_keycodes The default keycodes for this hotkey.
	 * @param name The name of this hotkey.
	 * @param description What this hotkey does.
	 * @param num Number of this hotkey, should be unique within the hotkey list.
	 */
	template <typename EnumType> requires is_scoped_enum_v<EnumType>
	Hotkey(const std::vector<uint16_t> &default_keycodes, const std::string &name, StringID description, EnumType num) : Hotkey(default_keycodes, name, description, to_underlying(num)) {}

	std::string GetDescription() const;

	void AddKeycode(uint16_t keycode);
	void RemoveKeycode(uint16_t keycode);
	void ReplaceKeycode(uint16_t old_keycode, uint16_t new_keycode);
	void ResetToDefault();

	/**
	 * Is this hotkey bound to exactly the keycodes it is bound to by default?
	 * @return True iff the user did not change this hotkey.
	 */
	bool IsDefault() const { return this->keycodes == this->default_keycodes; }

	const std::string name; ///< Name in the config file.
	const StringID description; ///< What the hotkey does, for showing to the user.
	const int description_param; ///< Parameter for #description, for those descriptions that need one.
	int num; ///< Number of this hotkey, unique within the hotkey list.
	std::set<uint16_t> keycodes; ///< Keycodes the hotkey is currently bound to.
	std::set<uint16_t> default_keycodes; ///< Keycodes the hotkey is bound to by default.
};

/** Properties of a #HotkeyList that determine when its hotkeys are active. */
enum class HotkeyListFlag : uint8_t {
	AlwaysActive, ///< Active regardless of which windows are open. Hotkeys in other lists need their window to be open, unless bound with #WKC_GLOBAL_HOTKEY.
	HeldDown, ///< Active for as long as the key is held down, unless the key is used for a hotkey with modifiers. See #IsHotkeyHeld.
	GameOnly, ///< Never active in the scenario editor.
	EditorOnly, ///< Only active in the scenario editor.
};
using HotkeyListFlags = EnumBitSet<HotkeyListFlag, uint8_t>; ///< Bitset of the #HotkeyListFlag elements.

struct IniFile;

/**
 * List of hotkeys for a window.
 */
struct HotkeyList {
	typedef EventState (*GlobalHotkeyHandlerFunc)(int hotkey);

	HotkeyList(const std::string &ini_group, StringID title, HotkeyListFlags flags, const std::vector<Hotkey> &items, GlobalHotkeyHandlerFunc global_hotkey_handler = nullptr);
	~HotkeyList();

	void Load(const IniFile &ini);
	void Save(IniFile &ini) const;

	int CheckMatch(uint16_t keycode, bool global_only = false) const;

	/**
	 * Get all hotkeys in this list.
	 * @return The hotkeys.
	 */
	std::span<Hotkey> GetHotkeys() { return this->items; }

	/** @copydoc GetHotkeys() */
	std::span<const Hotkey> GetHotkeys() const { return this->items; }

	const StringID title; ///< Where the hotkeys can be used, for showing to the user.
	const HotkeyListFlags flags; ///< When the hotkeys are active.
	GlobalHotkeyHandlerFunc global_hotkey_handler;
private:
	const std::string ini_group;
	std::vector<Hotkey> items;

	/**
	 * Dummy private copy constructor to prevent compilers from
	 * copying the structure, which fails due to _hotkey_lists.
	 * @param other The list not to copy from.
	 */
	HotkeyList(const HotkeyList &other);
};

/** Hotkeys that do something for as long as their key is held down. */
enum class HeldHotkey : uint8_t {
	ScrollLeft, ///< Scroll the main viewport to the left.
	ScrollUp, ///< Scroll the main viewport up.
	ScrollRight, ///< Scroll the main viewport to the right.
	ScrollDown, ///< Scroll the main viewport down.
	FastForward, ///< Fast forward the game.
};

/** A hotkey together with the list it is in. */
struct HotkeyReference {
	const HotkeyList *list; ///< The list with the hotkey.
	const Hotkey *hotkey; ///< The hotkey itself.
};

bool IsQuitKey(uint16_t keycode);
bool IsFullscreenKey(uint16_t keycode);
bool IsFullscreenHotkey(const Hotkey &hotkey);

void LoadHotkeysFromConfig();
void SaveHotkeysToConfig();

std::span<HotkeyList * const> GetHotkeyLists();
bool IsKeyBound(uint16_t keycode);
std::vector<HotkeyReference> FindConflictingHotkeys(const HotkeyList &list, const Hotkey &hotkey, uint16_t keycode);
std::vector<HotkeyReference> UnbindConflictingHotkeys(const HotkeyList &list, const Hotkey &hotkey, uint16_t keycode);

void HandleGlobalHotkeys(char32_t key, uint16_t keycode);
bool IsHotkeyHeld(HeldHotkey hotkey);
void MarkKeyUsed(uint16_t keycode);
bool HandleHeldHotkeyPress(uint16_t keycode);
void UpdateReleasedKeys();

/**
 * Callback for when the user pressed the key to bind a hotkey to.
 * @param keycode The pressed key, including modifiers, or \c std::nullopt when the user cancelled by clicking.
 */
using HotkeyCaptureCallback = std::function<void(std::optional<uint16_t> keycode)>;

void StartHotkeyCapture(HotkeyCaptureCallback &&callback);
void StopHotkeyCapture();
void CancelHotkeyCapture(uint number);
uint GetHotkeyCaptureNumber();
bool IsCapturingHotkey();
bool HandleHotkeyCapture(uint16_t keycode);
bool IsCapturedKey(uint16_t keycode);

static constexpr int SPECIAL_HOTKEY_BIT = 30; ///< Bit which denotes that hotkey isn't bound to UI button.

/**
 * Checks if hotkey index is special or not.
 * @param hotkey Hotkey index to check.
 * @return True iff the index is for special hotkey.
 */
inline bool IsSpecialHotkey(const int &hotkey)
{
	return HasBit(hotkey, SPECIAL_HOTKEY_BIT);
}

/**
 * Indexes for special hotkeys to navigate in lists.
 * Values have to have SPECIAL_HOTKEY_BIT set.
 */
enum class SpecialListHotkeys : int {
	PreviousItem = 1 << SPECIAL_HOTKEY_BIT, ///< Hotkey to select previous item in the list.
	NextItem, ///< Hotkey to select next item in the list.
	FirstItem, ///< Hotkey to select first item in the list.
	LastItem, ///< Hotkey to select last item in the list.
};

/**
 * Gets the first index in the list for given hotkey and the step to look for another if first is invalid.
 * @tparam ItemType The type of items stored in the list.
 * @tparam ListType The type of the list. For example: std::vector<ItemType>, std::list<ItemType>.
 * @param hotkey The special hotkey to get the index and step for.
 * @param list The list containing items.
 * @param current_item The item that is currently chosen, used for next and previous hotkeys.
 * @return Tuple containing index as first element and step as second. The step for backward direction has positive value, use `% list.size()` to remain in bounds.
 */
template<class ItemType, class ListType>
std::tuple<size_t, size_t> GetListIndexStep(SpecialListHotkeys hotkey, const ListType &list, const ItemType &current_item)
{
	/* Don't use -1, because how % is implemented for negative numbers. */
	size_t step_back = list.size() - 1;
	auto get_relative_index_step = [list, current_item](size_t step) -> std::tuple<size_t, size_t> {
		size_t index = std::distance(list.begin(), std::ranges::find(list, current_item));
		return {(index + step) % list.size(), step};
	};

	switch (hotkey) {
		default: NOT_REACHED();
		case SpecialListHotkeys::FirstItem:
			return {0, 1};

		case SpecialListHotkeys::LastItem:
			return {list.size() - 1, step_back};

		case SpecialListHotkeys::PreviousItem:
			return get_relative_index_step(step_back);

		case SpecialListHotkeys::NextItem:
			return get_relative_index_step(1);
	}
}

#endif /* HOTKEYS_H */
