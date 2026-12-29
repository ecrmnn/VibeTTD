/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file view_rotation.h Functions to show the map from another side.
 *
 * The rotation is a local display setting. It must never influence the game state, as every client in a network game can have another one.
 *
 * There are two coordinate systems:
 *  - World: the coordinates and directions of the map, as stored in the game state.
 *  - View: the map as it is shown, after turning it by #_view_rotation. All sprite tables are in this system, as
 *    their directions refer to the screen: Direction::N is up, X runs to the lower left and Y to the lower right.
 *
 * Code that draws the map converts everything it reads from the map to the view system, and draws as usual from there.
 */

#ifndef VIEW_ROTATION_H
#define VIEW_ROTATION_H

#include "bridge_type.h"
#include "direction_func.h"
#include "map_func.h"
#include "road_func.h"
#include "slope_func.h"
#include "tile_type.h"
#include "track_func.h"

/** How far the map is turned clockwise on the screen. */
enum class ViewRotation : uint8_t {
	None = 0, ///< North is up.
	Right90 = 1, ///< Turned by 90 degrees clockwise; north is right.
	Half = 2, ///< Turned by 180 degrees; north is down.
	Left90 = 3, ///< Turned by 90 degrees counter-clockwise; north is left.
	End, ///< End marker.
};

extern ViewRotation _view_rotation;

void SetViewRotation(ViewRotation rotation);
void ResetViewRotation();
bool RotateView(bool clockwise);

/**
 * Get the rotation that has the same effect as two rotations together.
 * @param a The first rotation.
 * @param b The second rotation.
 * @return The combined rotation.
 */
constexpr ViewRotation CombineViewRotations(ViewRotation a, ViewRotation b)
{
	return static_cast<ViewRotation>((to_underlying(a) + to_underlying(b)) % 4);
}

/**
 * Get the rotation that undoes another rotation.
 * @param r The rotation to undo.
 * @return The opposite rotation.
 */
constexpr ViewRotation InverseViewRotation(ViewRotation r)
{
	return static_cast<ViewRotation>((4 - to_underlying(r)) % 4);
}

/**
 * Are the X and Y axis swapped on the screen?
 * @param r The rotation to consider.
 * @return True iff a line along the X axis of the map is shown along the Y axis of the view.
 */
constexpr bool IsViewAxisSwapped(ViewRotation r = _view_rotation)
{
	return (to_underlying(r) & 1) != 0;
}

/**
 * Turn a position around the centre of an area.
 * @param x X coordinate of the position.
 * @param y Y coordinate of the position.
 * @param max_x The X coordinate that swaps places with 0.
 * @param max_y The Y coordinate that swaps places with 0.
 * @param r The rotation to apply.
 * @return The turned position.
 */
constexpr Point RotatePosition(int x, int y, int max_x, int max_y, ViewRotation r)
{
	switch (r) {
		default:
		case ViewRotation::None: return {x, y};
		case ViewRotation::Right90: return {y, max_x - x};
		case ViewRotation::Half: return {max_x - x, max_y - y};
		case ViewRotation::Left90: return {max_y - y, x};
	}
}

/**
 * Turn a position back that was turned with #RotatePosition.
 * @param x X coordinate of the turned position.
 * @param y Y coordinate of the turned position.
 * @param max_x The X coordinate that was passed to #RotatePosition.
 * @param max_y The Y coordinate that was passed to #RotatePosition.
 * @param r The rotation to undo.
 * @return The original position.
 */
constexpr Point UnrotatePosition(int x, int y, int max_x, int max_y, ViewRotation r)
{
	if (IsViewAxisSwapped(r)) std::swap(max_x, max_y);
	return RotatePosition(x, y, max_x, max_y, InverseViewRotation(r));
}

/**
 * Convert a distance on the map to the view.
 * @param x Distance in X direction.
 * @param y Distance in Y direction.
 * @param r The rotation to apply.
 * @return The distance in the view.
 */
constexpr Point OffsetToView(int x, int y, ViewRotation r = _view_rotation)
{
	return RotatePosition(x, y, 0, 0, r);
}

/**
 * Convert a distance in the view to the map.
 * @param x Distance in X direction.
 * @param y Distance in Y direction.
 * @param r The rotation to undo.
 * @return The distance on the map.
 */
constexpr Point OffsetToWorld(int x, int y, ViewRotation r = _view_rotation)
{
	return UnrotatePosition(x, y, 0, 0, r);
}

/**
 * Convert the coordinates of a tile to the view. The tile may be outside of the map.
 * @param x X coordinate of the tile.
 * @param y Y coordinate of the tile.
 * @return Tile coordinates in the view.
 */
inline Point TileCoordToView(int x, int y)
{
	return RotatePosition(x, y, Map::SizeX() - 1, Map::SizeY() - 1, _view_rotation);
}

/**
 * Convert the coordinates of a tile in the view to the map. The tile may be outside of the map.
 * @param x X coordinate of the tile in the view.
 * @param y Y coordinate of the tile in the view.
 * @return Tile coordinates on the map.
 */
inline Point TileCoordToWorld(int x, int y)
{
	return UnrotatePosition(x, y, Map::SizeX() - 1, Map::SizeY() - 1, _view_rotation);
}

/**
 * Convert world coordinates to the view, for looking up the part of a tile that is at these coordinates.
 * @param x X world coordinate.
 * @param y Y world coordinate.
 * @return Coordinates in the view. The coordinates within the tile are between 0 and #TILE_SIZE - 1, like those of the parameters.
 * @see PointToView
 */
inline Point SubTileToView(int x, int y)
{
	return RotatePosition(x, y, Map::SizeX() * TILE_SIZE - 1, Map::SizeY() * TILE_SIZE - 1, _view_rotation);
}

/**
 * Convert coordinates in the view to world coordinates, for looking up the part of a tile that is at these coordinates.
 * @param x X coordinate in the view.
 * @param y Y coordinate in the view.
 * @return World coordinates.
 * @see SubTileToView
 */
inline Point SubTileToWorld(int x, int y)
{
	return UnrotatePosition(x, y, Map::SizeX() * TILE_SIZE - 1, Map::SizeY() * TILE_SIZE - 1, _view_rotation);
}

/**
 * Convert the world coordinates of a point to the view, for showing something at that point.
 * In contrast to #SubTileToView the centre of a tile, at #TILE_SIZE / 2, stays at the centre.
 * @param x X world coordinate.
 * @param y Y world coordinate.
 * @return Coordinates in the view.
 */
inline Point PointToView(int x, int y)
{
	return RotatePosition(x, y, Map::SizeX() * TILE_SIZE, Map::SizeY() * TILE_SIZE, _view_rotation);
}

/**
 * Convert the coordinates of a point in the view to world coordinates.
 * @param x X coordinate in the view.
 * @param y Y coordinate in the view.
 * @return World coordinates. A point at the edge of a tile may belong to the next tile.
 * @see PointToView
 */
inline Point PointToWorld(int x, int y)
{
	return UnrotatePosition(x, y, Map::SizeX() * TILE_SIZE, Map::SizeY() * TILE_SIZE, _view_rotation);
}

/**
 * Convert a direction on the map to the view.
 * @param d The direction to convert.
 * @param r The rotation to apply.
 * @return The direction on the screen.
 */
inline Direction DirectionToView(Direction d, ViewRotation r = _view_rotation)
{
	return ChangeDir(d, static_cast<DirDiff>(to_underlying(r) * 2));
}

/**
 * Convert a direction on the screen to the map.
 * @param d The direction to convert.
 * @param r The rotation to undo.
 * @return The direction on the map.
 */
inline Direction DirectionToWorld(Direction d, ViewRotation r = _view_rotation)
{
	return DirectionToView(d, InverseViewRotation(r));
}

/**
 * Convert a diagonal direction on the map to the view.
 * @param d The direction to convert.
 * @param r The rotation to apply.
 * @return The direction on the screen.
 */
inline DiagDirection DiagDirToView(DiagDirection d, ViewRotation r = _view_rotation)
{
	return ChangeDiagDir(d, static_cast<DiagDirDiff>(to_underlying(r)));
}

/**
 * Convert a diagonal direction on the screen to the map.
 * @param d The direction to convert.
 * @param r The rotation to undo.
 * @return The direction on the map.
 */
inline DiagDirection DiagDirToWorld(DiagDirection d, ViewRotation r = _view_rotation)
{
	return DiagDirToView(d, InverseViewRotation(r));
}

/**
 * Convert an axis on the map to the view, or the other way around.
 * @param a The axis to convert.
 * @param r The rotation to apply or undo.
 * @return The converted axis.
 */
inline Axis RotateAxis(Axis a, ViewRotation r = _view_rotation)
{
	return IsViewAxisSwapped(r) ? OtherAxis(a) : a;
}

/**
 * Check whether the coordinates along an axis run the other way on the screen.
 * If so, the northern end of something along the axis is the southern end in the view, and the other way around.
 * @param a The axis on the map.
 * @param r The rotation to apply.
 * @return True iff higher coordinates on the map are lower ones in the view.
 */
inline bool IsAxisReversedInView(Axis a, ViewRotation r = _view_rotation)
{
	DiagDirection south = AxisToDiagDir(a);
	return r != ViewRotation::None && DiagDirToView(south, r) != AxisToDiagDir(RotateAxis(a, r));
}

/**
 * Convert a corner of a tile to the view.
 * @param c The corner to convert.
 * @param r The rotation to apply.
 * @return The corner on the screen.
 */
constexpr Corner CornerToView(Corner c, ViewRotation r = _view_rotation)
{
	/* The corners are enumerated counter-clockwise. */
	return static_cast<Corner>((to_underlying(c) + 4 - to_underlying(r)) % 4);
}

/**
 * Convert a corner of a tile on the screen to the map.
 * @param c The corner to convert.
 * @param r The rotation to undo.
 * @return The corner on the map.
 */
constexpr Corner CornerToWorld(Corner c, ViewRotation r = _view_rotation)
{
	return CornerToView(c, InverseViewRotation(r));
}

/**
 * Convert a slope to the view.
 * @param s The slope to convert. It may be steep and have a levelled halftile.
 * @param r The rotation to apply.
 * @return The slope as it is seen on the screen.
 */
constexpr Slope SlopeToView(Slope s, ViewRotation r = _view_rotation)
{
	uint8_t corners = s & SLOPE_ELEVATED;
	corners = (corners >> to_underlying(r) | corners << (4 - to_underlying(r))) & SLOPE_ELEVATED;
	Slope result = static_cast<Slope>(corners | (s & SLOPE_STEEP));
	return IsHalftileSlope(s) ? HalftileSlope(result, CornerToView(GetHalftileSlopeCorner(s), r)) : result;
}

/**
 * Convert a track to the view.
 * @param t The track to convert.
 * @param r The rotation to apply.
 * @return The track on the screen.
 */
constexpr Track TrackToView(Track t, ViewRotation r = _view_rotation)
{
	switch (t) {
		case Track::X: return IsViewAxisSwapped(r) ? Track::Y : Track::X;
		case Track::Y: return IsViewAxisSwapped(r) ? Track::X : Track::Y;
		case Track::Upper: case Track::Right: case Track::Lower: case Track::Left: {
			constexpr Track clockwise[] = {Track::Upper, Track::Right, Track::Lower, Track::Left};
			uint index = static_cast<uint>(std::ranges::find(clockwise, t) - std::begin(clockwise));
			return clockwise[(index + to_underlying(r)) % 4];
		}
		default: return t;
	}
}

/**
 * Convert a track on the screen to the map.
 * @param t The track to convert.
 * @param r The rotation to undo.
 * @return The track on the map.
 */
constexpr Track TrackToWorld(Track t, ViewRotation r = _view_rotation)
{
	return TrackToView(t, InverseViewRotation(r));
}

/**
 * Convert tracks to the view.
 * @param tracks The tracks to convert.
 * @param r The rotation to apply.
 * @return The tracks on the screen.
 */
inline TrackBits TrackBitsToView(TrackBits tracks, ViewRotation r = _view_rotation)
{
	if (r == ViewRotation::None) return tracks;
	TrackBits result{};
	for (Track t : tracks) result.Set(TrackToView(t, r));
	return result;
}

/**
 * Convert tracks on the screen to the map.
 * @param tracks The tracks to convert.
 * @param r The rotation to undo.
 * @return The tracks on the map.
 */
inline TrackBits TrackBitsToWorld(TrackBits tracks, ViewRotation r = _view_rotation)
{
	return TrackBitsToView(tracks, InverseViewRotation(r));
}

/**
 * Convert road pieces to the view.
 * @param bits The road pieces to convert.
 * @param r The rotation to apply.
 * @return The road pieces on the screen.
 */
inline RoadBits RoadBitsToView(RoadBits bits, ViewRotation r = _view_rotation)
{
	/* The road bits are enumerated counter-clockwise. */
	uint8_t b = bits.base();
	return static_cast<RoadBits>((b >> to_underlying(r) | b << (4 - to_underlying(r))) & ROAD_ALL.base());
}

/**
 * Convert the edges and corners where a bridge has pillars to the view.
 * @param flags The pillars to convert.
 * @param r The rotation to apply.
 * @return The pillars on the screen.
 */
inline BridgePillarFlags BridgePillarFlagsToView(BridgePillarFlags flags, ViewRotation r = _view_rotation)
{
	if (r == ViewRotation::None) return flags;

	static constexpr BridgePillarFlag clockwise_corners[] = {BridgePillarFlag::CornerN, BridgePillarFlag::CornerE, BridgePillarFlag::CornerS, BridgePillarFlag::CornerW};
	static constexpr BridgePillarFlag clockwise_edges[] = {BridgePillarFlag::EdgeNE, BridgePillarFlag::EdgeSE, BridgePillarFlag::EdgeSW, BridgePillarFlag::EdgeNW};

	BridgePillarFlags result{};
	for (uint i = 0; i < 4; i++) {
		uint turned = (i + to_underlying(r)) % 4;
		if (flags.Test(clockwise_corners[i])) result.Set(clockwise_corners[turned]);
		if (flags.Test(clockwise_edges[i])) result.Set(clockwise_edges[turned]);
	}
	return result;
}

/**
 * Get the tile next to a tile, in a direction on the screen.
 * @param tile The tile to start from.
 * @param x Number of tiles to go along the X axis of the view.
 * @param y Number of tiles to go along the Y axis of the view.
 * @return The other tile.
 */
inline TileIndex TileAddXYInView(TileIndex tile, int x, int y)
{
	Point offset = OffsetToWorld(x, y);
	return TileAddXY(tile, offset.x, offset.y);
}

/**
 * Get the offset to the tile that swaps places with a tile of a building, to show the building from its usual side.
 * Buildings only have graphics for one side. When the graphics of all tiles of a building are moved by this offset, and mirrored
 * if #IsViewAxisSwapped, then the building as a whole looks the same as without rotation, or like its mirror image.
 * @param x X coordinate of the tile within the building.
 * @param y Y coordinate of the tile within the building.
 * @param size_x Number of tiles of the building along the X axis.
 * @param size_y Number of tiles of the building along the Y axis.
 * @param r The rotation of the view.
 * @return The number of tiles to go along the axes of the map. Going there and applying this again leads back to the first tile.
 */
inline Point GetBuildingTileSwapOffset(int x, int y, int size_x, int size_y, ViewRotation r = _view_rotation)
{
	return {
		IsAxisReversedInView(Axis::X, r) ? size_x - 1 - 2 * x : 0,
		IsAxisReversedInView(Axis::Y, r) ? size_y - 1 - 2 * y : 0,
	};
}

/**
 * Get the northern tile of an area, from the tile of the area that is at the top of the screen.
 * The coordinates never get negative; an area that does not fit is moved to the edge of the map.
 * @param x X coordinate of the tile at the top.
 * @param y Y coordinate of the tile at the top.
 * @param w Width of the area, i.e. the size along the X axis of the map.
 * @param h Height of the area, i.e. the size along the Y axis of the map.
 * @param r The rotation of the view.
 * @return Coordinates of the northern tile.
 */
inline Point GetNorthernTileOfArea(int x, int y, int w, int h, ViewRotation r = _view_rotation)
{
	if (IsAxisReversedInView(Axis::X, r)) x = std::max(x - (w - 1), 0);
	if (IsAxisReversedInView(Axis::Y, r)) y = std::max(y - (h - 1), 0);
	return {x, y};
}

#endif /* VIEW_ROTATION_H */
