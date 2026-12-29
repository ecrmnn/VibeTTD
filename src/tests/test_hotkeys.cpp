/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file test_hotkeys.cpp Test functionality from hotkeys. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../gfx_func.h"
#include "../hotkeys.h"
#include "../ini_type.h"
#include "../tilehighlight_func.h"
#include "../video/null_v.h"
#include "../table/strings.h"

#include "../safeguards.h"

static std::set<uint8_t> _test_keys_down; ///< The keys that are held down according to #VideoDriver_TestKeys.

/** Video driver for which the tests decide what keys are held down. */
class VideoDriver_TestKeys : public VideoDriver_Null {
public:
	std::optional<std::string_view> Start(const StringList &) override { return std::nullopt; }
	std::string_view GetName() const override { return "test_keys"; }
	bool IsKeyDown(uint8_t keycode) const override { return _test_keys_down.contains(keycode); }
};

/** Factory for the video driver for testing keys. */
class FVideoDriver_TestKeys : public DriverFactoryBase {
public:
	FVideoDriver_TestKeys() : DriverFactoryBase(Driver::Type::Video, 0, "test_keys", "Test Keys Video Driver") {}
	std::unique_ptr<Driver> CreateInstance() const override { return std::make_unique<VideoDriver_TestKeys>(); }
};

static FVideoDriver_TestKeys _test_keys_video_driver;

/** All keys that video drivers can tell us about. */
static std::vector<uint16_t> GetAllKeys()
{
	std::vector<uint16_t> keys;
	auto add_range = [&keys](uint16_t first, uint16_t last) {
		for (uint16_t key = first; key <= last; key++) keys.push_back(key);
	};
	add_range(WKC_ESC, WKC_TAB);
	add_range(WKC_SPACE, WKC_PAUSE);
	add_range('0', '9');
	add_range('A', 'Z');
	add_range(WKC_NUM_DIV, WKC_MINUS);
	return keys;
}

/** Find a hotkey list by its title. */
static HotkeyList &GetList(StringID title)
{
	auto lists = GetHotkeyLists();
	auto it = std::ranges::find(lists, title, &HotkeyList::title);
	REQUIRE(it != std::end(lists));
	return **it;
}

/** Find a hotkey in a list by its name. */
static Hotkey &GetHotkey(HotkeyList &list, std::string_view name)
{
	auto hotkeys = list.GetHotkeys();
	auto it = std::ranges::find(hotkeys, name, &Hotkey::name);
	REQUIRE(it != std::end(hotkeys));
	return *it;
}

TEST_CASE("Hotkeys - every key survives saving and loading")
{
	for (uint16_t modifiers : {0, +WKC_SHIFT, WKC_CTRL | WKC_ALT, WKC_META | WKC_GLOBAL_HOTKEY}) {
		for (uint16_t key : GetAllKeys()) {
			uint16_t keycode = key | modifiers;
			CAPTURE(keycode);

			HotkeyList saved{"test", STR_NULL, {}, {Hotkey(keycode, "hotkey", STR_NULL, 0)}};
			HotkeyList loaded{"test", STR_NULL, {}, {Hotkey(0, "hotkey", STR_NULL, 0)}};

			IniFile ini{};
			saved.Save(ini);
			loaded.Load(ini);
			CHECK(loaded.GetHotkeys()[0].keycodes == std::set<uint16_t>{keycode});
		}
	}
}

TEST_CASE("Hotkeys - unbound hotkey stays unbound after loading")
{
	HotkeyList list{"test", STR_NULL, {}, {Hotkey('A', "hotkey", STR_NULL, 0)}};
	Hotkey &hotkey = list.GetHotkeys()[0];
	hotkey.RemoveKeycode('A');

	IniFile ini{};
	list.Save(ini);
	hotkey.ResetToDefault();
	list.Load(ini);
	CHECK(hotkey.keycodes.empty());
}

TEST_CASE("Hotkeys - changing keycodes")
{
	Hotkey hotkey({'A', 'B' | WKC_GLOBAL_HOTKEY}, "hotkey", STR_NULL, 0);
	CHECK(hotkey.IsDefault());

	hotkey.ReplaceKeycode('A', 'C');
	CHECK(hotkey.keycodes == std::set<uint16_t>{'C', 'B' | WKC_GLOBAL_HOTKEY});
	CHECK(!hotkey.IsDefault());

	/* A key is either global or not, so do not end up with both. */
	hotkey.ReplaceKeycode(0, 'B');
	CHECK(hotkey.keycodes == std::set<uint16_t>{'B', 'C'});

	hotkey.RemoveKeycode('B');
	hotkey.RemoveKeycode('C');
	CHECK(hotkey.keycodes.empty());

	hotkey.ResetToDefault();
	CHECK(hotkey.IsDefault());
}

TEST_CASE("Hotkeys - names and numbers are unique within a list")
{
	for (const HotkeyList *list : GetHotkeyLists()) {
		std::set<std::string> names;
		std::set<int> nums;
		for (const Hotkey &hotkey : list->GetHotkeys()) {
			CAPTURE(hotkey.name);
			CHECK(names.insert(hotkey.name).second);
			CHECK(nums.insert(hotkey.num).second);
			CHECK(hotkey.description != STR_NULL);
		}
	}
}

TEST_CASE("Hotkeys - conflicts")
{
	HotkeyList &global = GetList(STR_HOTKEYS_GLOBAL);
	HotkeyList &toolbar = GetList(STR_HOTKEYS_MAIN_TOOLBAR);
	HotkeyList &editor_toolbar = GetList(STR_HOTKEYS_EDITOR_TOOLBAR);
	HotkeyList &rail = GetList(STR_HOTKEYS_RAIL);
	HotkeyList &held = GetList(STR_HOTKEYS_HELD);

	auto conflicts_with = [](const HotkeyList &list, const Hotkey &hotkey, uint16_t keycode, const Hotkey &other) {
		return std::ranges::any_of(FindConflictingHotkeys(list, hotkey, keycode), [&other](const HotkeyReference &ref) { return ref.hotkey == &other; });
	};

	const Hotkey &quit = GetHotkey(global, "quit");
	const Hotkey &center = GetHotkey(global, "center");
	const Hotkey &pause = GetHotkey(toolbar, "pause");
	const Hotkey &editor_pause = GetHotkey(editor_toolbar, "pause");
	const Hotkey &convert = GetHotkey(rail, "convert");
	const Hotkey &autorail = GetHotkey(rail, "autorail");
	const Hotkey &scroll_left = GetHotkey(held, "scroll_left");

	/* Both always active. */
	CHECK(conflicts_with(global, quit, WKC_F1, pause));
	CHECK(!conflicts_with(global, quit, WKC_F1 | WKC_CTRL, pause));

	/* Never active at the same time. */
	CHECK(!conflicts_with(toolbar, pause, WKC_F1, editor_pause));

	/* An open window takes precedence, so its keys only conflict when they are global. */
	CHECK(!conflicts_with(rail, convert, 'C', center));
	CHECK(conflicts_with(rail, convert, 'C' | WKC_GLOBAL_HOTKEY, center));
	CHECK(conflicts_with(global, quit, 'A', autorail));
	CHECK(!conflicts_with(global, quit, '5', autorail));

	/* Scrolling does not stop the key from doing something else as well. */
	CHECK(conflicts_with(held, scroll_left, 'C', convert));
	CHECK(conflicts_with(held, scroll_left, 'C', center));

	/* Scrolling continues, but faster, while shift is held. */
	CHECK(conflicts_with(held, scroll_left, 'A', autorail));
	CHECK(FindConflictingHotkeys(held, scroll_left, 'Q').size() == FindConflictingHotkeys(held, scroll_left, 'Q' | WKC_SHIFT).size());
	CHECK(!conflicts_with(held, scroll_left, 'Q', quit));

	/* Fullscreen is handled before windows get to see the key, so there an open window does not take precedence. */
	Hotkey &fullscreen = GetHotkey(global, "fullscreen");
	fullscreen.keycodes = {'C'};
	CHECK(conflicts_with(rail, convert, 'C', fullscreen));
	CHECK(conflicts_with(global, fullscreen, 'C', convert));
	CHECK(!conflicts_with(rail, convert, 'C' | WKC_SHIFT, fullscreen));
	fullscreen.ResetToDefault();
}

TEST_CASE("Hotkeys - whether a key is bound")
{
	Hotkey &autorail = GetHotkey(GetList(STR_HOTKEYS_RAIL), "autorail");

	/* The modifiers have to match, but it does not matter whether the key is global. */
	CHECK(IsKeyBound(WKC_CTRL | WKC_RETURN));
	CHECK(IsKeyBound('A'));
	CHECK(!IsKeyBound(WKC_CTRL | 'F'));
	CHECK(!IsKeyBound(WKC_CTRL | WKC_META | 'F'));

	autorail.AddKeycode(WKC_CTRL | 'F');
	CHECK(IsKeyBound(WKC_CTRL | 'F'));
	autorail.ResetToDefault();
	CHECK(!IsKeyBound(WKC_CTRL | 'F'));
}

TEST_CASE("Hotkeys - unbinding conflicts")
{
	HotkeyList &rail = GetList(STR_HOTKEYS_RAIL);
	HotkeyList &held = GetList(STR_HOTKEYS_HELD);
	Hotkey &autorail = GetHotkey(rail, "autorail");
	Hotkey &scroll_left = GetHotkey(held, "scroll_left");
	autorail.keycodes = {'5', 'A' | WKC_GLOBAL_HOTKEY, 'A' | WKC_SHIFT | WKC_GLOBAL_HOTKEY};

	scroll_left.ReplaceKeycode(WKC_LEFT, 'A');
	auto unbound = UnbindConflictingHotkeys(held, scroll_left, 'A');
	CHECK(std::ranges::any_of(unbound, [&autorail](const HotkeyReference &ref) { return ref.hotkey == &autorail; }));

	/* Only the conflicting keys are gone, and the hotkey itself is left alone. */
	CHECK(autorail.keycodes == std::set<uint16_t>{'5'});
	CHECK(scroll_left.keycodes == std::set<uint16_t>{'A'});
	CHECK(FindConflictingHotkeys(held, scroll_left, 'A').empty());
	CHECK(UnbindConflictingHotkeys(held, scroll_left, 'A').empty());

	for (HotkeyList *list : GetHotkeyLists()) {
		for (Hotkey &hotkey : list->GetHotkeys()) hotkey.ResetToDefault();
	}
}

TEST_CASE("Hotkeys - capture")
{
	std::vector<std::optional<uint16_t>> captured;
	auto capture = [&captured](std::optional<uint16_t> keycode) { captured.push_back(keycode); };
	CHECK(!HandleHotkeyCapture('A'));

	StartHotkeyCapture(capture);
	CHECK(IsCapturingHotkey());

	/* Pressing only a modifier is the start of a key combination. */
	CHECK(HandleHotkeyCapture(WKC_CTRL));
	CHECK(captured.empty());

	CHECK(HandleHotkeyCapture(WKC_CTRL | 'A'));
	CHECK(captured == std::vector<std::optional<uint16_t>>{WKC_CTRL | 'A'});
	CHECK(!IsCapturingHotkey());

	/* Holding down the key does not trigger it, but other keys work as usual. */
	CHECK(HandleHotkeyCapture(WKC_CTRL | 'A'));
	CHECK(!HandleHotkeyCapture(WKC_CTRL | 'B'));
	CHECK(captured.size() == 1);

	StartHotkeyCapture(capture);
	StopHotkeyCapture();
	CHECK(!HandleHotkeyCapture('B'));
	CHECK(captured.size() == 1);
}

TEST_CASE("Hotkeys - holding the key just bound to fullscreen does not trigger it")
{
	Hotkey &fullscreen = GetHotkey(GetList(STR_HOTKEYS_GLOBAL), "fullscreen");
	fullscreen.keycodes = {WKC_F10, WKC_F11};
	CHECK(IsFullscreenKey(WKC_F11));

	StartHotkeyCapture([](std::optional<uint16_t>) {});
	CHECK(!IsFullscreenKey(WKC_F11));
	CHECK(HandleHotkeyCapture(WKC_F11));
	CHECK(!IsFullscreenKey(WKC_F11));
	CHECK(IsFullscreenKey(WKC_F10));

	fullscreen.ResetToDefault();
}

TEST_CASE("Hotkeys - cancelling capture")
{
	std::vector<std::optional<uint16_t>> captured;
	auto capture = [&captured](std::optional<uint16_t> keycode) { captured.push_back(keycode); };

	StartHotkeyCapture(capture);
	uint first = GetHotkeyCaptureNumber();
	CancelHotkeyCapture(first);
	CHECK(captured == std::vector<std::optional<uint16_t>>{std::nullopt});
	CHECK(!IsCapturingHotkey());
	CHECK(!HandleHotkeyCapture('B'));

	/* Nothing is left to cancel. */
	CancelHotkeyCapture(first);
	CHECK(captured.size() == 1);

	/* A click that ends one capture and starts the next must not cancel the latter. */
	StartHotkeyCapture(capture);
	CancelHotkeyCapture(first);
	CHECK(IsCapturingHotkey());
	CHECK(captured.size() == 1);

	StopHotkeyCapture();
}

TEST_CASE("Hotkeys - scrolling while holding Ctrl for a tool")
{
	DriverFactoryBase::SelectDriver("test_keys", Driver::Type::Video);
	Hotkey &scroll_up = GetHotkey(GetList(STR_HOTKEYS_HELD), "scroll_up");
	scroll_up.keycodes = {'W'};

	auto press = [](uint16_t keycode) {
		_test_keys_down.insert(GB(keycode, 0, 8));
		return HandleHeldHotkeyPress(keycode);
	};
	auto release_all = []() {
		_test_keys_down.clear();
		_input_pressed.Reset(ControlInput::Ctrl);
		UpdateReleasedKeys();
	};
	release_all();

	SECTION("Without a tool the key combination works as usual") {
		_input_pressed.Set(ControlInput::Ctrl);
		UpdateReleasedKeys();
		CHECK(!press(WKC_CTRL | 'W'));
	}

	SECTION("With a tool the key scrolls") {
		_thd.place_mode = HT_RECT;
		CHECK(press(WKC_CTRL | 'W'));
		CHECK(IsHotkeyHeld(HeldHotkey::ScrollUp));
		CHECK(press(WKC_CTRL | WKC_SHIFT | 'W'));

		/* Other keys, and other modifiers, are not for scrolling with a tool. */
		CHECK(!press(WKC_CTRL | 'S'));
		release_all();
		CHECK(!press(WKC_ALT | 'W'));
		CHECK(!press(WKC_META | 'W'));
		CHECK(!press(WKC_CTRL | WKC_ALT | 'W'));
	}

	SECTION("Building deactivates the tool while Ctrl is still held") {
		_thd.place_mode = HT_RECT;
		_input_pressed.Set(ControlInput::Ctrl);
		UpdateReleasedKeys();
		_thd.place_mode = HT_NONE;
		UpdateReleasedKeys();
		CHECK(press(WKC_CTRL | 'W'));

		/* The next time Ctrl is pressed it is not for the tool. */
		release_all();
		CHECK(!press(WKC_CTRL | 'W'));
	}

	SECTION("Pressing Ctrl while already scrolling") {
		CHECK(!press('W'));
		UpdateReleasedKeys();
		CHECK(press(WKC_CTRL | 'W'));
		CHECK(IsHotkeyHeld(HeldHotkey::ScrollUp));

		release_all();
		CHECK(!press(WKC_CTRL | 'W'));
	}

	_thd.place_mode = HT_NONE;
	release_all();
	scroll_up.ResetToDefault();
}
