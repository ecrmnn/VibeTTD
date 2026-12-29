/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file hotkeys_gui.h Editor for hotkeys, as shown in the game options window. */

#ifndef HOTKEYS_GUI_H
#define HOTKEYS_GUI_H

#include "hotkeys.h"
#include "querystring_gui.h"
#include "stringfilter_type.h"
#include "textbuf_gui.h"
#include "window_gui.h"

/** Contents of the hotkeys tab of the game options window. */
class HotkeyEditor {
public:
	/**
	 * Create the editor.
	 * @param window The window with the WID_GO_HOTKEY widgets.
	 * @param reassign_callback Callback for the query whether to take a key from other hotkeys. It must call #OnReassignConfirmed.
	 */
	HotkeyEditor(Window &window, QueryCallbackProc *reassign_callback) : window(window), reassign_callback(reassign_callback) {}

	/** Ensure nobody calls us back once we are gone. */
	~HotkeyEditor() { this->StopCapture(); }

	void Init();
	void OnResize();
	void OnInvalidateData();
	void OnFilterChanged();
	void OnClick(Point pt, WidgetID widget, int click_count);

	void UpdateWidgetSize(WidgetID widget, Dimension &size, Dimension &fill, Dimension &resize) const;
	void DrawWidget(const Rect &r, WidgetID widget) const;

	bool StopCapture();
	void ResetAll();
	void OnReassignConfirmed(bool confirmed);

private:
	/** A single row in the list of hotkeys. */
	struct Row {
		HotkeyList *list = nullptr; ///< The list the row is about.
		Hotkey *hotkey = nullptr; ///< The hotkey the row is about, or \c nullptr for the title of a list.
		uint16_t keycode = 0; ///< The keycode the row is about, or 0 when the hotkey is not bound to any key. Hotkeys have a row for each keycode.

		/**
		 * Compare with another row.
		 * @return \c true iff both rows are about the same keycode of the same hotkey.
		 */
		bool operator==(const Row &) const = default;
	};

	/** A key binding that waits for the user to confirm taking the key from other hotkeys. */
	struct PendingBinding {
		Row row{}; ///< The row that was selected when the key was chosen.
		uint16_t old_keycode = 0; ///< The keycode to replace, or 0 to only add a keycode.
		uint16_t keycode = 0; ///< The new keycode.
	};

	Window &window; ///< The window we are in.
	QueryCallbackProc *const reassign_callback; ///< Callback for the query whether to take a key from other hotkeys.
	Scrollbar *vscroll = nullptr; ///< Scrollbar of the list.
	QueryString filter_editbox{50}; ///< Edit box of the filter.
	StringFilter filter{}; ///< Which hotkeys to show.
	std::vector<Row> rows{}; ///< The visible rows.
	std::set<const HotkeyList *> unfolded{}; ///< The lists of which the hotkeys are shown.
	Row selected{}; ///< The selected hotkey, if any.
	std::vector<HotkeyReference> unbound{}; ///< The hotkeys that just lost a key to the selected hotkey.
	bool capturing = false; ///< Whether we are waiting for the user to press a key.
	PendingBinding pending{}; ///< The binding waiting for confirmation, if any.

	bool IsFiltered(const HotkeyList &list, const Hotkey &hotkey);
	void BuildRows();
	void UpdateButtons();

	void ClickRow(const Row &row, int click_count);
	void StartCapture(WidgetID button, uint16_t old_keycode);
	void RequestBindSelected(uint16_t old_keycode, uint16_t keycode);
	void BindSelected(uint16_t old_keycode, uint16_t keycode);
	void OnHotkeysChanged();

	void DrawRow(const Rect &r, const Row &row, bool draw_name) const;
	std::string GetInfoText() const;
};

#endif /* HOTKEYS_GUI_H */
