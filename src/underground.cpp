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
 */
void DrawSolidRock(const TileInfo *ti)
{
	TileIndex surface_tile = SurfaceTile(ti->tile);
	SpriteID image = SPR_FLAT_ROCKY_LAND_1;
	int darkness = 4;

	switch (GetTileType(surface_tile)) {
		case TileType::Road: {
			RoadBits bits = RoadBitsToView(GetAnyRoadBits(surface_tile, RoadTramType::Road) | GetAnyRoadBits(surface_tile, RoadTramType::Tram));
			if (bits.None()) break;
			image = SPR_ROAD_PAVED_STRAIGHT_Y + GetRoadSpriteOffset(SLOPE_FLAT, bits);
			darkness = 2;
			break;
		}

		case TileType::House:
		case TileType::Industry:
		case TileType::Station:
			image = SPR_CONCRETE_GROUND;
			darkness = 3;
			break;

		case TileType::Water:
			image = SPR_FLAT_WATER_TILE;
			break;

		default: break;
	}

	DrawGroundSprite(image, PALETTE_NEWSPAPER);
	/* Drawing any transparent sprite makes everything below it a bit darker. */
	for (int i = 0; i < darkness; i++) DrawGroundSprite(SetBit(image, PALETTE_MODIFIER_TRANSPARENT), PALETTE_TO_TRANSPARENT);
}
