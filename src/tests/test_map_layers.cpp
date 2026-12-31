/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file test_map_layers.cpp Tests for the surface and the underground layer of the map. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../map_func.h"
#include "../tile_map.h"
#include "../tilearea_type.h"

#include "../safeguards.h"

TEST_CASE("MapLayers - converting between layers")
{
	Map::Allocate(64, 128);
	CHECK(Map::Size() == 64 * 128);
	CHECK(Map::TotalSize() == 2 * 64 * 128);

	TileIndex surface = TileXY(10, 20);
	TileIndex underground = UndergroundTile(surface);
	CHECK_FALSE(IsUndergroundTile(surface));
	CHECK(IsUndergroundTile(underground));
	CHECK_FALSE(IsUndergroundTile(INVALID_TILE));

	CHECK(TileX(underground) == 10);
	CHECK(TileY(underground) == 20 + 128);
	CHECK(TileSurfaceY(underground) == 20);
	CHECK(TileSurfaceY(surface) == 20);

	/* Converting to the layer a tile is already on does nothing. */
	CHECK(SurfaceTile(underground) == surface);
	CHECK(SurfaceTile(surface) == surface);
	CHECK(UndergroundTile(underground) == underground);

	CHECK(AreOnSameLayer(surface, TileXY(1, 1)));
	CHECK(AreOnSameLayer(underground, UndergroundTile(TileXY(1, 1))));
	CHECK_FALSE(AreOnSameLayer(surface, underground));
	CHECK_FALSE(AreOnSameLayer(surface, INVALID_TILE));
}

TEST_CASE("MapLayers - iterating")
{
	Map::Allocate(64, 64);

	uint surface = 0;
	for (TileIndex tile : Map::Iterate()) surface += IsUndergroundTile(tile) ? 0 : 1;
	CHECK(surface == Map::Size());

	uint underground = 0;
	for (TileIndex tile : Map::IterateUnderground()) underground += IsUndergroundTile(tile) ? 1 : 0;
	CHECK(underground == Map::Size());

	uint total = 0;
	for ([[maybe_unused]] TileIndex tile : Map::IterateAll()) total++;
	CHECK(total == Map::TotalSize());
}

TEST_CASE("MapLayers - underground is flat rock within a border")
{
	Map::Allocate(64, 64);

	for (Tile tile : Map::IterateUnderground()) {
		uint x = TileX(tile);
		uint y = TileSurfaceY(tile);
		bool border = x == 0 || y == 0 || x == 63 || y == 63;
		REQUIRE(IsTileType(tile, border ? TileType::Void : TileType::Clear));
		REQUIRE(IsValidTile(tile) == !border);
		REQUIRE(IsTileFlat(tile));
		REQUIRE(GetTileZ(tile) == 0);
	}
}

TEST_CASE("MapLayers - surface edge does not touch the underground")
{
	Map::Allocate(64, 64);

	/* The slope of the last row depends on the row itself, not on the first row of the underground. */
	SetTileHeight(TileXY(5, 63), 1);
	SetTileHeight(TileXY(6, 63), 1);
	CHECK(IsTileFlat(TileXY(5, 63)));
	CHECK(GetTileZ(TileXY(5, 63)) == 1);
}

TEST_CASE("MapLayers - offsets stay within the layer")
{
	Map::Allocate(64, 64);

	/* All four edges of the underground. */
	CHECK(TileAddWrap(UndergroundTile(TileXY(1, 10)), -1, 0) == INVALID_TILE);
	CHECK(TileAddWrap(UndergroundTile(TileXY(10, 1)), 0, -1) == INVALID_TILE);
	CHECK(TileAddWrap(UndergroundTile(TileXY(62, 10)), 1, 0) == INVALID_TILE);
	CHECK(TileAddWrap(UndergroundTile(TileXY(10, 62)), 0, 1) == INVALID_TILE);
	CHECK(TileAddWrap(UndergroundTile(TileXY(10, 10)), 2, -3) == UndergroundTile(TileXY(12, 7)));

	/* The south-eastern edge of the surface borders on the underground in the map array. */
	CHECK(TileAddWrap(TileXY(10, 62), 0, 1) == INVALID_TILE);
	CHECK(TileAddWrap(TileXY(10, 62), 0, 3) == INVALID_TILE);

	CHECK(AddTileIndexDiffCWrap(TileXY(10, 63), {0, 1}) == INVALID_TILE);
	CHECK(AddTileIndexDiffCWrap(UndergroundTile(TileXY(10, 0)), {0, -1}) == INVALID_TILE);
	CHECK(AddTileIndexDiffCWrap(UndergroundTile(TileXY(10, 63)), {0, 1}) == INVALID_TILE);
	CHECK(AddTileIndexDiffCWrap(UndergroundTile(TileXY(10, 10)), {0, 1}) == UndergroundTile(TileXY(10, 11)));

	CHECK(Map::WrapToLayer(TileXY(10, 63), TileDiffXY(0, 1)) == TileXY(10, 0));
	CHECK(Map::WrapToLayer(UndergroundTile(TileXY(10, 63)), TileDiffXY(0, 1)) == UndergroundTile(TileXY(10, 0)));
	CHECK(Map::WrapToLayer(UndergroundTile(TileXY(10, 0)), TileDiffXY(0, -1)) == UndergroundTile(TileXY(10, 63)));
}

TEST_CASE("MapLayers - distances ignore the layer")
{
	Map::Allocate(64, 64);

	TileIndex a = TileXY(10, 50);
	TileIndex b = TileXY(13, 10);
	for (TileIndex t0 : {a, UndergroundTile(a)}) {
		for (TileIndex t1 : {b, UndergroundTile(b)}) {
			CHECK(DistanceManhattan(t0, t1) == 43);
			CHECK(DistanceSquare(t0, t1) == 1609);
			CHECK(DistanceMax(t0, t1) == 40);
			CHECK(DistanceMaxPlusManhattan(t0, t1) == 83);
		}
	}
	CHECK(DistanceManhattan(a, UndergroundTile(a)) == 0);
	CHECK(DistanceFromEdge(UndergroundTile(TileXY(10, 60))) == 3);
}

TEST_CASE("MapLayers - tile areas stay within the layer")
{
	Map::Allocate(64, 64);

	TileArea surface = TileArea(TileXY(10, 62), 1, 1).Expand(3);
	CHECK(surface.tile == TileXY(7, 59));
	CHECK(surface.w == 7);
	CHECK(surface.h == 5);

	TileArea top = TileArea(UndergroundTile(TileXY(10, 1)), 1, 1).Expand(3);
	CHECK(top.tile == UndergroundTile(TileXY(7, 0)));
	CHECK(top.w == 7);
	CHECK(top.h == 5);

	TileArea bottom = TileArea(UndergroundTile(TileXY(10, 62)), 1, 1).Expand(3);
	CHECK(bottom.tile == UndergroundTile(TileXY(7, 59)));
	CHECK(bottom.h == 5);

	uint count = 0;
	for (TileIndex tile : DiagonalTileArea(UndergroundTile(TileXY(2, 2)), UndergroundTile(TileXY(2, 12)))) {
		REQUIRE(IsUndergroundTile(tile));
		count++;
	}
	CHECK(count > 0);
}
