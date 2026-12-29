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
 * Draw a tile without anything underground.
 * To help the player to find the way, streets, plots with buildings and water on the surface remain faintly visible.
 * @param ti The underground tile to draw.
 * @param brightness How many steps to draw it brighter than normal, for when all will be made darker later.
 */
void DrawSolidRock(const TileInfo *ti, int brightness)
{
	TileIndex surface_tile = SurfaceTile(ti->tile);
	SpriteID image = SPR_FLAT_BARE_LAND;
	PaletteID pal = PAL_NONE;
	int darkness = 3;

	switch (GetTileType(surface_tile)) {
		case TileType::Road: {
			RoadBits bits = RoadBitsToView(GetAnyRoadBits(surface_tile, RoadTramType::Road) | GetAnyRoadBits(surface_tile, RoadTramType::Tram));
			if (bits.None()) break;
			image = SPR_ROAD_Y + GetRoadSpriteOffset(SLOPE_FLAT, bits);
			pal = PALETTE_TO_BARE_LAND;
			break;
		}

		case TileType::House:
		case TileType::Industry:
		case TileType::Station:
			image = SPR_CONCRETE_GROUND;
			break;

		case TileType::Water:
			image = SPR_FLAT_WATER_TILE;
			break;

		default:
			darkness = 4;
			break;
	}

	DrawGroundSprite(image, pal);
	/* Drawing any transparent sprite makes everything below it a bit darker. */
	for (int i = brightness; i < darkness; i++) DrawGroundSprite(SetBit(image, PALETTE_MODIFIER_TRANSPARENT), PALETTE_TO_TRANSPARENT);
}
