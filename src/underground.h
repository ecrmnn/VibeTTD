/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground.h Functions to show what is below the surface. */

#ifndef UNDERGROUND_H
#define UNDERGROUND_H

#include "tile_cmd.h"
#include "tile_map.h"

static constexpr int SOLID_EARTH_HEIGHT = TILE_HEIGHT; ///< How much higher solid earth is drawn than everything that is built underground.

/**
 * Is an underground tile solid earth, i.e. is nothing built there?
 * @param tile The underground tile.
 * @return True iff the tile is solid earth.
 */
inline bool IsSolidEarth(TileIndex tile)
{
	assert(IsUndergroundTile(tile));
	return IsTileType(tile, TileType::Clear);
}

void DrawUndergroundEarth(const TileInfo *ti);

#endif /* UNDERGROUND_H */
