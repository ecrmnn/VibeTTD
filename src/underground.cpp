/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground.cpp Implementation of showing what is below the surface. */

#include "stdafx.h"
#include "underground.h"
#include "road_func.h"
#include "road_map.h"
#include "view_rotation.h"
#include "viewport_func.h"

#include "table/sprites.h"

#include "safeguards.h"

/**
 * Draw the earth of an underground tile, which is the background of everything that is built there.
 * To help the player to find the way, streets, plots with buildings and water on the surface remain faintly visible where nothing is built.
 * @note The viewport makes this darker afterwards, as that is much faster for all tiles together.
 * @param ti The underground tile to draw.
 */
void DrawUndergroundEarth(const TileInfo *ti)
{
	if (IsTileType(ti->tile, TileType::Clear)) {
		TileIndex surface_tile = SurfaceTile(ti->tile);

		switch (GetTileType(surface_tile)) {
			case TileType::Road: {
				RoadBits bits = RoadBitsToView(GetAnyRoadBits(surface_tile, RoadTramType::Road) | GetAnyRoadBits(surface_tile, RoadTramType::Tram));
				if (bits.None()) break;
				DrawGroundSprite(SPR_ROAD_Y + GetRoadSpriteOffset(SLOPE_FLAT, bits), PALETTE_TO_BARE_LAND);
				return;
			}

			case TileType::House:
			case TileType::Industry:
			case TileType::Station:
				DrawGroundSprite(SPR_CONCRETE_GROUND, PAL_NONE);
				return;

			case TileType::Water:
				DrawGroundSprite(SPR_FLAT_WATER_TILE, PAL_NONE);
				return;

			default: break;
		}
	}

	DrawGroundSprite(SPR_FLAT_BARE_LAND, PAL_NONE);
	/* Earth is a bit darker than the rest. */
	DrawGroundSprite(SPR_FLAT_BARE_LAND | (1U << PALETTE_MODIFIER_TRANSPARENT), PALETTE_TO_TRANSPARENT);
}
