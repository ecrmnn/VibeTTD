/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file test_view_rotation.cpp Tests for showing the map from another side. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../effectvehicle_base.h"
#include "../effectvehicle_func.h"
#include "../industry.h"
#include "../industry_map.h"
#include "../landscape.h"
#include "../newgrf_airport.h"
#include "../newgrf_station.h"
#include "../station_base.h"
#include "../station_layout_type.h"
#include "../tilehighlight_func.h"
#include "../view_rotation.h"
#include "../window_gui.h"

#include "../safeguards.h"

/** All rotations. */
static constexpr ViewRotation ROTATIONS[] = {ViewRotation::None, ViewRotation::Right90, ViewRotation::Half, ViewRotation::Left90};

/**
 * Get the offset of the neighbouring tile in a direction.
 * @param dir The direction to go.
 * @return The tile offset.
 */
static Point GetOffset(Direction dir)
{
	TileIndexDiffC diff = TileIndexDiffCByDir(dir);
	return {diff.x, diff.y};
}

/**
 * Get the position of a corner of a tile with size 1.
 * @param corner The corner to get.
 * @return The position of the corner.
 */
static Point GetCornerPosition(Corner corner)
{
	switch (corner) {
		case Corner::W: return {1, 0};
		case Corner::S: return {1, 1};
		case Corner::E: return {0, 1};
		case Corner::N: return {0, 0};
		default: NOT_REACHED();
	}
}

TEST_CASE("ViewRotation - Positions can be converted to the view and back")
{
	Map::Allocate(64, 128);

	for (ViewRotation r : ROTATIONS) {
		AutoRestoreBackup backup(_view_rotation, r);
		const int view_size_x = IsViewAxisSwapped() ? 128 : 64;
		const int view_size_y = IsViewAxisSwapped() ? 64 : 128;

		/* Include positions outside of the map. */
		for (int x = -3; x < 67; x++) {
			for (int y = -3; y < 131; y++) {
				Point view = TileCoordToView(x, y);
				CHECK(TileCoordToWorld(view.x, view.y) == Point{x, y});

				bool in_map = IsInsideMM(x, 0, 64) && IsInsideMM(y, 0, 128);
				CHECK((IsInsideMM(view.x, 0, view_size_x) && IsInsideMM(view.y, 0, view_size_y)) == in_map);

				/* Any position within the tile ends up in the same tile. */
				Point sub = SubTileToView(x * TILE_SIZE + 3, y * TILE_SIZE + 14);
				CHECK(Point{sub.x >> 4, sub.y >> 4} == view);
				CHECK(SubTileToWorld(sub.x, sub.y) == Point{static_cast<int>(x * TILE_SIZE) + 3, static_cast<int>(y * TILE_SIZE) + 14});

				/* The centre stays at the centre. */
				Point centre = PointToView(x * TILE_SIZE + TILE_SIZE / 2, y * TILE_SIZE + TILE_SIZE / 2);
				CHECK(centre == Point{static_cast<int>(view.x * TILE_SIZE + TILE_SIZE / 2), static_cast<int>(view.y * TILE_SIZE + TILE_SIZE / 2)});
			}
		}
	}
}

TEST_CASE("ViewRotation - Directions match the positions")
{
	for (ViewRotation r : ROTATIONS) {
		for (Direction dir : EnumRange(Direction::End)) {
			Point world = GetOffset(dir);
			CHECK(OffsetToView(world.x, world.y, r) == GetOffset(DirectionToView(dir, r)));

			Point view = OffsetToView(world.x, world.y, r);
			CHECK(OffsetToWorld(view.x, view.y, r) == world);
		}

		for (DiagDirection dir : EnumRange(DiagDirection::End)) {
			CHECK(DiagDirToDir(DiagDirToView(dir, r)) == DirectionToView(DiagDirToDir(dir), r));
			CHECK(DiagDirToWorld(DiagDirToView(dir, r), r) == dir);
			CHECK(DiagDirToAxis(DiagDirToView(dir, r)) == RotateAxis(DiagDirToAxis(dir), r));
			CHECK(RoadBitsToView(DiagDirToRoadBits(dir), r) == DiagDirToRoadBits(DiagDirToView(dir, r)));
			CHECK(TrackBitsToView(DiagdirReachesTracks(dir), r) == DiagdirReachesTracks(DiagDirToView(dir, r)));
			CHECK(SlopeToView(InclinedSlope(dir), r) == InclinedSlope(DiagDirToView(dir, r)));
			CHECK(BridgePillarFlagsToView(BridgePillarFlag::EdgeNE + dir, r) == BridgePillarFlags{BridgePillarFlag::EdgeNE + DiagDirToView(dir, r)});
		}
	}

	/* The map turns clockwise. */
	CHECK(DirectionToView(Direction::N, ViewRotation::Right90) == Direction::E);
	CHECK(DirectionToView(Direction::N, ViewRotation::Half) == Direction::S);
	CHECK(DirectionToView(Direction::N, ViewRotation::Left90) == Direction::W);
}

TEST_CASE("ViewRotation - Corners, tracks and slopes match the positions")
{
	for (ViewRotation r : ROTATIONS) {
		for (Corner corner : EnumRange(Corner::End)) {
			Point pos = GetCornerPosition(corner);
			CHECK(RotatePosition(pos.x, pos.y, 1, 1, r) == GetCornerPosition(CornerToView(corner, r)));
			CHECK(CornerToWorld(CornerToView(corner, r), r) == corner);

			CHECK(SlopeToView(SlopeWithOneCornerRaised(corner), r) == SlopeWithOneCornerRaised(CornerToView(corner, r)));
			CHECK(SlopeToView(SlopeWithThreeCornersRaised(corner), r) == SlopeWithThreeCornersRaised(CornerToView(corner, r)));
			CHECK(SlopeToView(SteepSlope(corner), r) == SteepSlope(CornerToView(corner, r)));
			CHECK(SlopeToView(HalftileSlope(SteepSlope(corner), corner), r) == HalftileSlope(SteepSlope(CornerToView(corner, r)), CornerToView(corner, r)));
			CHECK(TrackBitsToView(CornerToTrackBits(corner), r) == CornerToTrackBits(CornerToView(corner, r)));
		}

		CHECK(SlopeToView(SLOPE_FLAT, r) == SLOPE_FLAT);
		CHECK(TrackBitsToView(TRACK_BIT_ALL, r) == TRACK_BIT_ALL);
		CHECK(TrackBitsToView(TRACK_BIT_CROSS, r) == TRACK_BIT_CROSS);
		CHECK(RoadBitsToView(ROAD_ALL, r) == ROAD_ALL);
		for (Track track : TRACK_BIT_ALL) {
			CHECK(TrackToWorld(TrackToView(track, r), r) == track);
		}
	}
}

TEST_CASE("ViewRotation - The height within a tile stays the same")
{
	static constexpr Slope slopes[] = {
		SLOPE_FLAT, SLOPE_W, SLOPE_S, SLOPE_E, SLOPE_N, SLOPE_NW, SLOPE_SW, SLOPE_SE, SLOPE_NE, SLOPE_EW, SLOPE_NS,
		SLOPE_NWS, SLOPE_WSE, SLOPE_SEN, SLOPE_ENW, SLOPE_STEEP_W, SLOPE_STEEP_S, SLOPE_STEEP_E, SLOPE_STEEP_N,
	};

	for (ViewRotation r : ROTATIONS) {
		for (Slope slope : slopes) {
			for (int x = 0; x < static_cast<int>(TILE_SIZE); x++) {
				for (int y = 0; y < static_cast<int>(TILE_SIZE); y++) {
					Point view = RotatePosition(x, y, TILE_SIZE - 1, TILE_SIZE - 1, r);
					int difference = static_cast<int>(GetPartialPixelZ(x, y, slope)) - static_cast<int>(GetPartialPixelZ(view.x, view.y, SlopeToView(slope, r)));
					/* The heights are rounded, which depends on the direction. */
					CHECK(abs(difference) <= 1);
				}
			}
		}
	}
}

TEST_CASE("ViewRotation - Parts of large buildings")
{
	static constexpr Point sizes[] = {{1, 1}, {2, 1}, {1, 2}, {2, 2}, {2, 3}, {4, 2}, {4, 4}};

	for (ViewRotation r : ROTATIONS) {
		for (Point size : sizes) {
			for (int x = 0; x < size.x; x++) {
				for (int y = 0; y < size.y; y++) {
					Point offset = GetBuildingTileSwapOffset(x, y, size.x, size.y, r);
					Point other = {x + offset.x, y + offset.y};

					/* The other part is in the same building, and it is swapped with this one. */
					CHECK(IsInsideMM(other.x, 0, size.x));
					CHECK(IsInsideMM(other.y, 0, size.y));
					Point back = GetBuildingTileSwapOffset(other.x, other.y, size.x, size.y, r);
					CHECK(back.x == -offset.x);
					CHECK(back.y == -offset.y);

					/* On the screen the parts are where they are without rotation, or mirrored when the axes are swapped. */
					Point view = RotatePosition(x, y, size.x - 1, size.y - 1, r);
					if (IsViewAxisSwapped(r)) std::swap(view.x, view.y);
					CHECK(view.x == other.x);
					CHECK(view.y == other.y);
				}
			}
		}
	}
}

TEST_CASE("ViewRotation - An area extends downwards from the tile at the top of the screen")
{
	Map::Allocate(64, 128);

	for (ViewRotation r : ROTATIONS) {
		AutoRestoreBackup backup(_view_rotation, r);

		for (const Point &size : {Point{1, 1}, Point{4, 1}, Point{1, 4}, Point{3, 5}}) {
			const Point north = GetNorthernTileOfArea(30, 40, size.x, size.y);
			const Point top = TileCoordToView(30, 40);
			const Point view_size = IsViewAxisSwapped() ? Point{size.y, size.x} : size;

			for (int x = north.x; x < north.x + size.x; x++) {
				for (int y = north.y; y < north.y + size.y; y++) {
					const Point view = TileCoordToView(x, y);
					CHECK(IsInsideBS(view.x, top.x, view_size.x));
					CHECK(IsInsideBS(view.y, top.y, view_size.y));
				}
			}
		}
	}

	/* An area that does not fit is moved to the edge of the map, and still has the tile at the top. */
	CHECK(GetNorthernTileOfArea(1, 1, 3, 4, ViewRotation::None) == Point{1, 1});
	CHECK(GetNorthernTileOfArea(1, 1, 3, 4, ViewRotation::Right90) == Point{0, 1});
	CHECK(GetNorthernTileOfArea(1, 1, 3, 4, ViewRotation::Half) == Point{0, 0});
	CHECK(GetNorthernTileOfArea(1, 1, 3, 4, ViewRotation::Left90) == Point{1, 0});
}

TEST_CASE("ViewRotation - Turning the view keeps the direction of the selected tool on the screen")
{
	Map::Allocate(64, 64);
	AutoRestoreBackup rotation_backup(_view_rotation, ViewRotation::None);
	AutoRestoreBackup mode_backup(_thd.place_mode);

	for (Track track : {Track::X, Track::Y, Track::Upper, Track::Lower, Track::Left, Track::Right}) {
		_thd.place_mode = HT_LINE | static_cast<HighLightStyle>(track);
		for (ViewRotation r : {ViewRotation::Right90, ViewRotation::Half, ViewRotation::Left90, ViewRotation::Right90, ViewRotation::None}) {
			SetViewRotation(r);
			CHECK((_thd.place_mode & HT_DRAG_MASK) == HT_LINE);
			CHECK(TrackToView(static_cast<Track>(_thd.place_mode & HT_DIR_MASK)) == track);
		}
	}

	/* Other tools have no direction. */
	_thd.place_mode = HT_RECT | HT_DIAGONAL;
	SetViewRotation(ViewRotation::Right90);
	CHECK(_thd.place_mode == (HT_RECT | HT_DIAGONAL));
}

TEST_CASE("ViewRotation - The view cannot be turned while dragging")
{
	Map::Allocate(64, 64);
	AutoRestoreBackup rotation_backup(_view_rotation, ViewRotation::None);
	AutoRestoreBackup mode_backup(_special_mouse_mode);

	for (SpecialMouseMode mode : {SpecialMouseMode::DragDrop, SpecialMouseMode::Sizing, SpecialMouseMode::Dragging}) {
		_special_mouse_mode = mode;
		CHECK_FALSE(RotateView(true));
		CHECK_FALSE(RotateView(false));
		CHECK(_view_rotation == ViewRotation::None);
	}

	/* In presize mode a tool like the one for tunnels is selected, but nothing is being dragged. */
	for (SpecialMouseMode mode : {SpecialMouseMode::None, SpecialMouseMode::Presize}) {
		_special_mouse_mode = mode;
		CHECK(RotateView(true));
		CHECK(_view_rotation == ViewRotation::Right90);
		CHECK(RotateView(false));
		CHECK(RotateView(false));
		CHECK(_view_rotation == ViewRotation::Left90);
		CHECK(RotateView(true));
		CHECK(_view_rotation == ViewRotation::None);
	}
}

TEST_CASE("ViewRotation - Standard airports have a layout for each direction")
{
	Map::Allocate(64, 64);
	AirportSpec::ResetAirports();

	for (uint8_t type = 0; type < NEW_AIRPORT_OFFSET; type++) {
		AirportSpec *as = AirportSpec::GetWithoutOverride(type);
		if (!as->enabled) continue; // The oil rig has no layout.

		REQUIRE(as->layouts.size() == 1);
		as->AddRotatedLayouts();
		as->AddRotatedLayouts(); // There is nothing left to add the second time.
		REQUIRE(as->layouts.size() == 4);

		Airport airport;
		airport.type = type;
		airport.tile = TileXY(20, 20);

		for (uint8_t layout = 0; layout < 4; layout++) {
			airport.rotation = as->layouts[layout].rotation;
			CHECK(airport.rotation == static_cast<Direction>(layout * 2));

			/* The game looks for hangars at the rotated offset, so all tiles must be there. */
			for (size_t i = 0; i < as->layouts[0].tiles.size(); i++) {
				const AirportTileTable &original = as->layouts[0].tiles[i];
				const AirportTileTable &rotated = as->layouts[layout].tiles[i];
				CHECK(rotated.gfx == original.gfx);
				CHECK(airport.tile + ToTileIndexDiff(rotated.ti) == airport.GetRotatedTileFromOffset(original.ti));
			}
		}
	}

	AirportSpec::ResetAirports();
}

TEST_CASE("ViewRotation - Rotations can be combined")
{
	for (ViewRotation a : ROTATIONS) {
		CHECK(CombineViewRotations(a, InverseViewRotation(a)) == ViewRotation::None);
		for (ViewRotation b : ROTATIONS) {
			for (DiagDirection d : {DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW}) {
				CHECK(DiagDirToView(d, CombineViewRotations(a, b)) == DiagDirToView(DiagDirToView(d, a), b));
			}
		}
	}
}

TEST_CASE("ViewRotation - Stations can be laid out from any corner")
{
	using Layout = RailStationTileLayout<StationType::Rail>;

	for (uint8_t platforms = 1; platforms <= 7; platforms++) {
		for (uint8_t length = 1; length <= 7; length++) {
			const Layout normal{nullptr, platforms, length};
			std::vector<StationGfx> expected;
			for (auto it = normal.begin(); it != normal.end(); ++it) expected.push_back(*it);

			for (bool reverse_tracks : {false, true}) {
				for (bool reverse_platforms : {false, true}) {
					const Layout layout{nullptr, platforms, length, reverse_tracks, reverse_platforms};
					uint position = 0;
					for (auto it = layout.begin(); it != layout.end(); ++it, ++position) {
						const uint platform = reverse_tracks ? platforms - 1 - position / length : position / length;
						const uint tile = reverse_platforms ? length - 1 - position % length : position % length;
						StationGfx gfx = expected[platform * length + tile];
						/* The two halves of the large roof still have to face each other. */
						if (reverse_tracks && gfx == 4) gfx = 6; else if (reverse_tracks && gfx == 6) gfx = 4;
						CHECK(*it == gfx);
						CHECK(layout.GetBuiltGfx(layout.GetBuiltGfx(*it)) == *it);
					}
					CHECK(position == static_cast<uint>(platforms * length));
				}
			}
		}
	}
}

TEST_CASE("ViewRotation - Tiles in layouts of NewGRF stations are not replaced")
{
	using Layout = RailStationTileLayout<StationType::Rail>;

	/* The numbers of the roof tiles may be anything in a NewGRF, for example one of them may be blocked. */
	const std::vector<StationGfx> tiles = {4, 6, 0, 2, 8, 4};
	StationSpec spec;
	spec.layouts[GetStationLayoutKey(2, 3)] = tiles;

	for (bool reverse_tracks : {false, true}) {
		for (bool reverse_platforms : {false, true}) {
			const Layout layout{&spec, 2, 3, reverse_tracks, reverse_platforms};
			uint position = 0;
			for (auto it = layout.begin(); it != layout.end(); ++it, ++position) {
				const uint platform = reverse_tracks ? 1 - position / 3 : position / 3;
				const uint tile = reverse_platforms ? 2 - position % 3 : position % 3;
				CHECK(*it == tiles[platform * 3 + tile]);
				CHECK(layout.GetBuiltGfx(*it) == *it);
			}
			CHECK(position == tiles.size());

			/* For other sizes the game chooses the tiles, so these are the same as for the default station. */
			const Layout other{&spec, 4, 4, reverse_tracks, reverse_platforms};
			const Layout standard{nullptr, 4, 4, reverse_tracks, reverse_platforms};
			for (auto a = other.begin(), b = standard.begin(); a != other.end(); ++a, ++b) CHECK(*a == *b);
		}
	}
}

TEST_CASE("ViewRotation - Bubbles end up in the bubble catcher")
{
	Map::Allocate(64, 128);

	const TileIndex generator = TileXY(21, 40);
	const TileIndex catcher = TileXY(22, 40);
	REQUIRE(Industry::CanAllocateItem());
	Industry *ind = Industry::Create(TileXY(20, 40));
	for (int i = 0; i < 3; i++) MakeIndustry(TileXY(20 + i, 40), ind->index, GFX_BUBBLE_GENERATOR - 1 + i, 0, WaterClass::Invalid);

	REQUIRE(Vehicle::CanAllocateItem());
	EffectVehicle *bubble = EffectVehicle::Create();
	bubble->subtype = EV_BUBBLE;
	bubble->source_tile = generator;

	/* Positions of the bubble relative to the generator: where it starts, above the catcher, and far away from the building. */
	for (const Point &offset : {Point{11, -4}, Point{26, 3}, Point{-50, 70}}) {
		bubble->x_pos = TileX(generator) * TILE_SIZE + offset.x;
		bubble->y_pos = TileY(generator) * TILE_SIZE + offset.y;

		for (ViewRotation r : ROTATIONS) {
			AutoRestoreBackup backup(_view_rotation, r);

			/* Relative to the graphics of the catcher it is at the same position as without rotation, or mirrored. */
			const TileIndex shown_at = GetIndustryTileInView(catcher);
			const Point tile = TileCoordToView(TileX(shown_at), TileY(shown_at));
			const Point pos = bubble->GetViewPosition();
			Point relative = {pos.x - tile.x * static_cast<int>(TILE_SIZE), pos.y - tile.y * static_cast<int>(TILE_SIZE)};
			if (IsViewAxisSwapped()) std::swap(relative.x, relative.y);
			CHECK(relative == Point{offset.x - static_cast<int>(TILE_SIZE), offset.y});
		}
	}

	_vehicle_pool.CleanPool();
	_industry_pool.CleanPool();
}

TEST_CASE("ViewRotation - Upper corner of a tile")
{
	Map::Allocate(64, 128);

	for (ViewRotation r : ROTATIONS) {
		AutoRestoreBackup backup(_view_rotation, r);
		for (int x : {1, 20, 62}) {
			for (int y : {1, 50, 126}) {
				/* It is one of the four corners of the tile, and the upper one in the view. */
				Coord3D<int> corner = GetUpperCornerInView(TileXY(x, y));
				CHECK((corner.x == x * static_cast<int>(TILE_SIZE) || corner.x == (x + 1) * static_cast<int>(TILE_SIZE)));
				CHECK((corner.y == y * static_cast<int>(TILE_SIZE) || corner.y == (y + 1) * static_cast<int>(TILE_SIZE)));

				Point view = TileCoordToView(x, y);
				CHECK(RemapCoords(corner.x, corner.y, 0) == RemapViewCoords(view.x * TILE_SIZE, view.y * TILE_SIZE, 0));
				CHECK(RemapTileCoords(TileXY(x, y)) == RemapCoords(corner.x, corner.y, corner.z));
			}
		}
	}
}

TEST_CASE("ViewRotation - Underground")
{
	Map::Allocate(64, 128);

	for (ViewRotation r : ROTATIONS) {
		AutoRestoreBackup backup(_view_rotation, r);
		for (int x : {1, 20, 62}) {
			for (int y : {1, 50, 126}) {
				const TileIndex surface = TileXY(x, y);
				const TileIndex tile = UndergroundTile(surface);

				/* The underground turns together with the surface, so they have the same neighbours on the screen. */
				CHECK(TileAddXYInView(tile, 1, 0) == UndergroundTile(TileAddXYInView(surface, 1, 0)));
				CHECK(TileAddXYInView(tile, 0, 1) == UndergroundTile(TileAddXYInView(surface, 0, 1)));

				/* A position on the screen leads back to the same tile, which is within the map so it does not get clamped. */
				const Point pt = RemapCoords2(TileX(tile) * TILE_SIZE + 5, TileY(tile) * TILE_SIZE + 9);
				bool clamped;
				const Point world = InverseRemapCoords2(pt.x, pt.y, true, &clamped, true);
				CHECK(TileVirtXY(world.x, world.y) == tile);
				CHECK_FALSE(clamped);
			}
		}

		/* Positions outside of the map are moved to a tile underground, never to the surface next to it. */
		for (int x : {-100000, 0, 100000}) {
			for (int y : {-100000, 100000}) {
				const Point world = InverseRemapCoords2(x, y, true, nullptr, true);
				const TileIndex tile = TileVirtXY(world.x, world.y);
				CHECK(IsUndergroundTile(tile));
				CHECK(IsInnerTile(tile));
			}
		}
	}
}
