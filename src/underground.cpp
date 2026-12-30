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
 * Draw a sprite on the ground of the current tile, and make it darker.
 * @param image The sprite to draw.
 * @param pal The palette to use.
 * @param darkness How many steps to make it darker.
 */
static void DrawDarkGroundSprite(SpriteID image, PaletteID pal, int darkness)
{
	DrawGroundSprite(image, pal);
	/* Drawing any transparent sprite makes everything below it a bit darker. */
	for (int i = 0; i < darkness; i++) DrawGroundSprite(image | (1U << PALETTE_MODIFIER_TRANSPARENT), PALETTE_TO_TRANSPARENT);
}

/**
 * Draw the top of solid earth.
 * To help the player to find the way, streets, plots with buildings and water on the surface are faintly visible.
 * @param surface_tile The tile on the surface.
 */
static void DrawTopOfEarth(TileIndex surface_tile)
{
	switch (GetTileType(surface_tile)) {
		case TileType::Road: {
			RoadBits bits = RoadBitsToView(GetAnyRoadBits(surface_tile, RoadTramType::Road) | GetAnyRoadBits(surface_tile, RoadTramType::Tram));
			if (bits.None()) break;
			DrawDarkGroundSprite(SPR_ROAD_Y + GetRoadSpriteOffset(SLOPE_FLAT, bits), PALETTE_TO_BARE_LAND, 1);
			return;
		}

		case TileType::House:
		case TileType::Industry:
		case TileType::Station:
			DrawDarkGroundSprite(SPR_CONCRETE_GROUND, PAL_NONE, 1);
			return;

		case TileType::Water:
			DrawDarkGroundSprite(SPR_FLAT_WATER_TILE, PAL_NONE, 1);
			return;

		default: break;
	}

	DrawDarkGroundSprite(SPR_FLAT_BARE_LAND, PAL_NONE, 2);
}

/**
 * Draw the earth of an underground tile, which is the background of everything that is built there.
 * Solid earth is higher than everything that is built, so that lies in a trench with walls.
 * @note The viewport makes all of this a bit darker afterwards.
 * @param ti The underground tile to draw.
 */
void DrawUndergroundEarth(const TileInfo *ti)
{
	/* All directions are the ones on the screen. */
	bool solid_ne = IsSolidEarth(TileAddXYInView(ti->tile, -1, 0));
	bool solid_nw = IsSolidEarth(TileAddXYInView(ti->tile, 0, -1));

	/* The foundation of a tile with only the northern corner raised has a wall on both sides that face the player. */
	static constexpr SpriteID wall = SPR_SLOPES_VIRTUAL_BASE + SLOPE_N;

	if (IsSolidEarth(ti->tile)) {
		if (!solid_ne || !solid_nw || !IsSolidEarth(TileAddXYInView(ti->tile, 1, 0)) || !IsSolidEarth(TileAddXYInView(ti->tile, 0, 1))) {
			/* Like for normal foundations, there are variants with an edge at the back when it is lower there. Walls that
			 * should not be visible will be hidden by the solid earth in front of them. */
			uint block = (solid_nw ? 1 : 0) + (solid_ne ? 2 : 0);
			DrawGroundSpriteAt(block == 0 ? SPR_FOUNDATION_BASE + SLOPE_N : wall + block * TRKFOUND_BLOCK_SIZE, PAL_NONE, 0, 0, -SOLID_EARTH_HEIGHT);
		}
		DrawTopOfEarth(SurfaceTile(ti->tile));
		return;
	}

	/* The bottom of a trench is lighter than the solid earth, to make it stand out. */
	DrawGroundSprite(SPR_FLAT_BARE_LAND, PAL_NONE);

	/* The shadow at the bottom of the walls behind this tile. */
	static constexpr SpriteID shadow = (wall + 3 * TRKFOUND_BLOCK_SIZE) | (1U << PALETTE_MODIFIER_TRANSPARENT);
	static constexpr SubSprite left_half = {-INT_MAX, -INT_MAX, -1, INT_MAX};
	static constexpr SubSprite right_half = {0, -INT_MAX, INT_MAX, INT_MAX};
	if (solid_ne) DrawGroundSpriteAt(shadow, PALETTE_TO_TRANSPARENT, -(int)TILE_SIZE, 0, -SOLID_EARTH_HEIGHT, &left_half);
	if (solid_nw) DrawGroundSpriteAt(shadow, PALETTE_TO_TRANSPARENT, 0, -(int)TILE_SIZE, -SOLID_EARTH_HEIGHT, &right_half);
}
