/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file landscape.h Functions related to OTTD's landscape. */

#ifndef LANDSCAPE_H
#define LANDSCAPE_H

#include "core/geometry_type.hpp"
#include "tile_cmd.h"
#include "view_rotation.h"

static const uint SNOW_LINE_MONTHS = 12; ///< Number of months in the snow line table.
static const uint SNOW_LINE_DAYS   = 32; ///< Number of days in each month in the snow line table.

/**
 * Structure describing the height of the snow line each day of the year
 * @ingroup SnowLineGroup
 */
struct SnowLine {
	uint8_t table[SNOW_LINE_MONTHS][SNOW_LINE_DAYS]; ///< Height of the snow line each day of the year
	uint8_t highest_value = 0; ///< Highest snow line of the year
	uint8_t lowest_value = UINT8_MAX; ///< Lowest snow line of the year
};

bool IsSnowLineSet();
void SetSnowLine(std::unique_ptr<SnowLine> &&snow_line);
uint8_t GetSnowLine();
uint8_t HighestSnowLine();
uint8_t LowestSnowLine();
void ClearSnowLine();

bool IsMapSurroundedByWater();

int GetSlopeZInCorner(Slope tileh, Corner corner);
std::tuple<Slope, int> GetFoundationSlope(TileIndex tile);

uint GetPartialPixelZ(int x, int y, Slope corners);
int GetSlopePixelZ(int x, int y, bool ground_vehicle = false);
int GetSlopePixelZOutsideMap(int x, int y);
std::tuple<int, int> GetSlopePixelZOnEdge(Slope tileh, DiagDirection edge, int z);

/**
 * Determine the Z height of a corner relative to TileZ.
 *
 * @pre The slope must not be a halftile slope.
 *
 * @param tileh The slope.
 * @param corner The corner.
 * @return Z position of corner relative to TileZ.
 */
inline int GetSlopePixelZInCorner(Slope tileh, Corner corner)
{
	return GetSlopeZInCorner(tileh, corner) * TILE_HEIGHT;
}

/**
 * Get slope of a tile on top of a (possible) foundation
 * If a tile does not have a foundation, the function returns the same as GetTilePixelSlope.
 *
 * @param tile The tile of interest.
 * @return The slope on top of the foundation and the z of the foundation.
 */
inline std::tuple<Slope, int> GetFoundationPixelSlope(TileIndex tile)
{
	auto [s, z] = GetFoundationSlope(tile);
	return {s, z * TILE_HEIGHT};
}

/**
 * Map 3D view coordinate to equivalent 2D coordinate as used in the viewports and smallmap.
 * In contrast to #RemapCoords this does not turn the coordinates to the direction from which the map is shown.
 * @param x X view coordinate (runs in SW direction in the 2D view).
 * @param y Y view coordinate (runs in SE direction in the 2D view).
 * @param z Z world coordinate (runs in N direction in the 2D view).
 * @return Equivalent coordinate in the 2D view.
 * @see RemapCoords
 */
inline Point RemapViewCoords(int x, int y, int z)
{
	Point pt;
	pt.x = (y - x) * 2 * ZOOM_BASE;
	pt.y = (y + x - z) * ZOOM_BASE;
	return pt;
}

/**
 * Map 3D world coordinate to equivalent 2D coordinate as used in the viewports and smallmap.
 * @param x X world coordinate (runs in SW direction in the 2D view, when north is up).
 * @param y Y world coordinate (runs in SE direction in the 2D view, when north is up).
 * @param z Z world coordinate (runs in N direction in the 2D view).
 * @return Equivalent coordinate in the 2D view.
 * @see RemapCoords2
 */
inline Point RemapCoords(int x, int y, int z)
{
	Point view = PointToView(x, y);
	return RemapViewCoords(view.x, view.y, z);
}

/**
 * Map 3D world coordinate to equivalent 2D coordinate as used in the viewports and smallmap.
 * Same as #RemapCoords, except the Z coordinate is read from the map, and the result is the inverse of #InverseRemapCoords2.
 * @param x X world coordinate (runs in SW direction in the 2D view, when north is up).
 * @param y Y world coordinate (runs in SE direction in the 2D view, when north is up).
 * @return Equivalent coordinate in the 2D view.
 * @see RemapCoords
 */
inline Point RemapCoords2(int x, int y)
{
	Point view = SubTileToView(x, y);
	return RemapViewCoords(view.x, view.y, GetSlopePixelZ(x, y, false));
}

Coord3D<int> GetUpperCornerInView(TileIndex tile);
Point RemapTileCoords(TileIndex tile);

/**
 * Map 2D viewport or smallmap coordinate to 3D view coordinate.
 * Function assumes <tt>z == 0</tt>. For other values of \p z, add \p z to \a y before the call.
 * @param x X coordinate of the 2D coordinate.
 * @param y Y coordinate of the 2D coordinate.
 * @return X and Y components of equivalent view coordinate.
 * @note Inverse of #RemapViewCoords function. Smaller values may get rounded.
 * @see InverseRemapCoords2
 */
inline Point InverseRemapViewCoords(int x, int y)
{
	Point pt = {(y * 2 - x) >> (2 + ZOOM_BASE_SHIFT), (y * 2 + x) >> (2 + ZOOM_BASE_SHIFT)};
	return pt;
}

Point InverseRemapCoords2(int x, int y, bool clamp_to_map = false, bool *clamped = nullptr, bool underground = false);

uint ApplyFoundationToSlope(Foundation f, Slope &s);
/**
 * Applies a foundation to a slope.
 *
 * @pre      Foundation and slope must be valid combined.
 * @param f  The #Foundation.
 * @param s  The #Slope to modify.
 * @return   Increment to the tile Z coordinate.
 */
inline uint ApplyPixelFoundationToSlope(Foundation f, Slope &s)
{
	return ApplyFoundationToSlope(f, s) * TILE_HEIGHT;
}

uint GetFoundationSpriteBlock (TileIndex tile);
void DrawFoundation(TileInfo *ti, Foundation f);

void DoClearSquare(TileIndex tile);
void RunTileLoop();

void InitializeLandscape();
bool GenerateLandscape(uint8_t mode);

#endif /* LANDSCAPE_H */
