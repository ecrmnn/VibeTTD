/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file view_rotation.cpp Changing the side from which the map is shown. */

#include "stdafx.h"
#include "landscape.h"
#include "tilehighlight_func.h"
#include "vehicle_func.h"
#include "view_rotation.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"

#include "safeguards.h"

ViewRotation _view_rotation = ViewRotation::None; ///< How far the map is turned in all viewports and in the smallmap.

/**
 * Turn the map in all viewports. The centre of each viewport stays at the same position.
 * @param rotation The new rotation.
 */
void SetViewRotation(ViewRotation rotation)
{
	if (_view_rotation == rotation) return;

	/** The part of the map to which a viewport is looking. */
	struct ViewportCentre {
		Window *window; ///< The window with the viewport.
		Point current; ///< World coordinates of the current centre.
		Point destination; ///< World coordinates of the centre after scrolling is done.
	};
	std::vector<ViewportCentre> centres;

	for (Window *w : Window::Iterate()) {
		if (w->viewport == nullptr) continue;

		const ViewportData &vp = *w->viewport;
		centres.emplace_back(w,
				InverseRemapCoords2(vp.scrollpos_x + vp.virtual_width / 2, vp.scrollpos_y + vp.virtual_height / 2, true, nullptr, vp.underground),
				InverseRemapCoords2(vp.dest_scrollpos_x + vp.virtual_width / 2, vp.dest_scrollpos_y + vp.virtual_height / 2, true, nullptr, vp.underground));
	}

	/* A tool for building rails in one direction keeps its direction on the screen. */
	if ((_thd.place_mode & HT_DRAG_MASK) == HT_LINE) {
		Track track = TrackToView(static_cast<Track>(_thd.place_mode & HT_DIR_MASK));
		_thd.place_mode = (_thd.place_mode & ~HT_DIR_MASK) | static_cast<HighLightStyle>(TrackToWorld(track, rotation));
	}

	_view_rotation = rotation;

	UpdateAllVehiclesInView();
	UpdateAllVirtCoords();

	for (const ViewportCentre &centre : centres) {
		ViewportData &vp = *centre.window->viewport;

		Point pt = RemapCoords2(centre.current.x, centre.current.y);
		vp.scrollpos_x = pt.x - vp.virtual_width / 2;
		vp.scrollpos_y = pt.y - vp.virtual_height / 2;
		vp.virtual_left = vp.scrollpos_x;
		vp.virtual_top = vp.scrollpos_y;

		pt = RemapCoords2(centre.destination.x, centre.destination.y);
		vp.dest_scrollpos_x = pt.x - vp.virtual_width / 2;
		vp.dest_scrollpos_y = pt.y - vp.virtual_height / 2;

		RebuildViewportOverlay(centre.window);
	}

	InvalidateWindowClassesData(WindowClass::SmallMap, 3);
	MarkWholeScreenDirty();
}

/**
 * Show the map with north up again, without updating anything that depends on it.
 * This is for when all of that gets initialised as well, for a new or loaded game.
 */
void ResetViewRotation()
{
	_view_rotation = ViewRotation::None;
}

/**
 * Turn the map by 90 degrees, on request of the player.
 * @param clockwise Whether to turn clockwise or counter-clockwise.
 * @return True iff the map was turned. That is not possible while dragging something over the map.
 */
bool RotateView(bool clockwise)
{
	/* The tools for tunnels, docks and the like are in presize mode while nothing is being dragged yet. */
	if (_special_mouse_mode != SpecialMouseMode::None && _special_mouse_mode != SpecialMouseMode::Presize) return false;

	uint rotation = to_underlying(_view_rotation) + (clockwise ? 1 : 3);
	SetViewRotation(static_cast<ViewRotation>(rotation % to_underlying(ViewRotation::End)));
	return true;
}
