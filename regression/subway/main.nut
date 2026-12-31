/** Tests for rail lines on the underground layer of the map. */
class SubwayTest extends AIController {
	/* Everything is built around these places of test.sav. */
	static CITY_X = 55; ///< Ketford, the biggest town of the map.
	static CITY_Y = 72;
	static MAIL = 2; ///< Cargo type of mail.
	static TOWN_X = 22; ///< Sardingham.
	static TOWN_Y = 48;

	trains = null; ///< The trains that are running.
	visits = null; ///< Per train, the stations it visited.
	town_entrance = null; ///< The entrance of the station at Sardingham.
	freight_train = null; ///< The train that waits for mail at the city station.
	engines = null; ///< The locomotive, passenger wagon and mail wagon for the trains.

	function Start();
};

/** Get a tile on the surface. */
function S(x, y) { return AIMap.GetTileIndex(x, y); }

/** Get a tile that is underground. */
function U(x, y) { return AIMap.GetUndergroundTile(AIMap.GetTileIndex(x, y)); }

/** Describe a tile. */
function Name(tile)
{
	if (!AIMap.IsValidTile(tile)) return "invalid";
	return (AIMap.IsUndergroundTile(tile) ? "underground " : "surface ") + AIMap.GetTileX(tile) + "," + AIMap.GetTileY(tile);
}

/** Print the result of a command. */
function Report(what, result)
{
	print("  " + what + ": " + (result ? "ok" : "failed, " + AIError.GetLastErrorString()));
	return result;
}

function SubwayTest::TestMap()
{
	print("");
	print("--Map--");
	local surface = S(10, 20);
	local underground = U(10, 20);
	print("  Map size is the size of the surface: " + (AIMap.GetMapSize() == AIMap.GetMapSizeX() * AIMap.GetMapSizeY()));
	print("  Tiles: " + Name(surface) + " / " + Name(underground));
	print("  Back to the surface: " + Name(AIMap.GetSurfaceTile(underground)));
	print("  Already on that layer: " + Name(AIMap.GetSurfaceTile(surface)) + " / " + Name(AIMap.GetUndergroundTile(underground)));
	print("  Invalid tile: " + Name(AIMap.GetUndergroundTile(AIMap.TILE_INVALID)));
	print("  Borders: " + Name(U(0, 20)) + " / " + Name(U(20, 0)) + " / " + Name(AIMap.GetTileIndex(10, AIMap.GetMapSizeY() + 5)));
	print("  Distances: " + AIMap.DistanceManhattan(surface, underground) + " " + AIMap.DistanceManhattan(S(13, 24), underground) + " " + AIMap.DistanceSquare(S(13, 24), underground) + " " + AIMap.DistanceFromEdge(underground));
	print("  Slope and height: " + AITile.GetSlope(underground) + " " + AITile.GetMinHeight(underground) + " " + AITile.GetMaxHeight(underground));
	print("  Buildable below land: " + AITile.IsBuildable(U(20, 20)) + " " + AITile.IsBuildableRectangle(U(20, 20), 5, 5) + ", below the sea: " + AITile.IsBuildable(underground) + " " + AITile.IsBuildableRectangle(underground, 5, 5));
	print("  Closest town: " + AITown.GetName(AITile.GetClosestTown(U(CITY_X, CITY_Y))));
	print("  Same coverage as above: " + (AITile.GetCargoAcceptance(U(CITY_X, CITY_Y), 0, 1, 1, 3) == AITile.GetCargoAcceptance(S(CITY_X, CITY_Y), 0, 1, 1, 3)));
}

/** Ordinary tunnels and the subway do not block each other, unless their entrances are on the same tile. */
function SubwayTest::TestTunnels()
{
	print("");
	print("--Ordinary tunnels--");
	/* A ridge with a slope on both sides. */
	for (local x = 95; x <= 100; x++) for (local y = 94; y <= 101; y++) if (!AITile.IsBuildable(S(x, y)) || AITile.HasTreeOnTile(S(x, y))) AITile.DemolishTile(S(x, y));
	Report("Ridge", AITile.RaiseTile(S(97, 95), AITile.SLOPE_N) && AITile.LevelTiles(S(97, 95), S(99, 101)));

	Report("Tunnel", AITunnel.BuildTunnel(AIVehicle.VT_RAIL, S(96, 96)));
	Report("Track crossing below the tunnel", AIRail.BuildRailTrack(U(97, 96), AIRail.RAILTRACK_NW_SE));
	Report("Track below the entrance", AIRail.BuildRailTrack(U(96, 96), AIRail.RAILTRACK_NE_SW));
	Report("Track first", AIRail.BuildRailTrack(U(97, 98), AIRail.RAILTRACK_NW_SE));
	Report("Tunnel above that track", AITunnel.BuildTunnel(AIVehicle.VT_RAIL, S(96, 98)));
	Report("Ramp on an entrance", AITunnel.BuildSubwayRamp(S(99, 96)));
	Report("Ramp next to a tunnel", AITunnel.BuildSubwayRamp(S(96, 97)));
	Report("Tunnel on a ramp", AITunnel.BuildTunnel(AIVehicle.VT_RAIL, S(96, 97)));
	Report("Tunnel ending on a ramp", AITunnel.BuildTunnel(AIVehicle.VT_RAIL, S(99, 97)));
	print("  Other ends: " + Name(AITunnel.GetOtherTunnelEnd(S(96, 96))) + " / " + Name(AITunnel.GetOtherTunnelEnd(S(96, 97))) + " / " + Name(AITunnel.GetOtherTunnelEnd(S(96, 98))));
}

/** Water cannot be built above a subway. Uses the ridge and the tunnels of TestTunnels. */
function SubwayTest::TestWaterAbove()
{
	print("");
	print("--Water above a subway--");
	Report("Track", AIRail.BuildRailTrack(U(95, 103), AIRail.RAILTRACK_NE_SW));
	Report("Canal above the track", AIMarine.BuildCanal(S(95, 103)));
	Report("Canal next to it", AIMarine.BuildCanal(S(95, 104)));
	Report("Track below the canal", AIRail.BuildRailTrack(U(95, 104), AIRail.RAILTRACK_NE_SW));
	Report("Remove the track", AITile.DemolishTile(U(95, 103)));
	Report("Canal without the track", AIMarine.BuildCanal(S(95, 103)));

	/* A lock on the slope at x = 96, with its lower end at x = 95 and its upper end at x = 97. */
	Report("Track below the upper end of a lock", AIRail.BuildRailTrack(U(97, 100), AIRail.RAILTRACK_NW_SE));
	Report("Lock above the track", AIMarine.BuildLock(S(96, 100)));
	Report("Remove the track", AITile.DemolishTile(U(97, 100)));
	Report("Lock without the track", AIMarine.BuildLock(S(96, 100)));
}

/** Find empty land where passengers are accepted, in a deterministic order, and make it flat. */
function SubwayTest::FindFlatLandInTown(width, height)
{
	local radius = AIStation.GetCoverageRadius(AIStation.STATION_TRAIN);
	local towns = AITownList();
	towns.Valuate(AITown.GetPopulation);
	towns.Sort(AIList.SORT_BY_VALUE, AIList.SORT_DESCENDING);
	foreach (town, _ in towns) {
		local centre = AITown.GetLocation(town);
		for (local r = 2; r < 14; r++) {
			for (local dx = -r; dx <= r; dx++) for (local dy = -r; dy <= r; dy++) {
				if (abs(dx) != r && abs(dy) != r) continue;
				local x = AIMap.GetTileX(centre) + dx;
				local y = AIMap.GetTileY(centre) + dy;
				if (x < 2 || y < 2 || !AITile.IsBuildableRectangle(S(x, y), width, height) || !AITile.IsBuildableRectangle(U(x, y), width, height)) continue;
				local good = true;
				for (local i = 0; i < width && good; i++) for (local j = 0; j < height && good; j++) {
					good = !AIRoad.IsRoadTile(S(x + i, y + j)) && !AITile.IsCoastTile(S(x + i, y + j));
				}
				foreach (tile in [S(x + 1, y + 1), S(x + 1, y + 3), S(x + 5, y + 3)]) good = good && AITile.GetCargoAcceptance(tile, 0, 1, 1, radius) >= 8;
				if (!good) continue;
				for (local i = 0; i < width; i++) for (local j = 0; j < height; j++) if (AITile.HasTreeOnTile(S(x + i, y + j))) AITile.DemolishTile(S(x + i, y + j));
				/* Trees elsewhere make up for it, or the town refuses the station. */
				for (local i = -12; i < 0; i++) for (local j = -12; j <= 12; j++) {
					if (AITown.GetRating(town, AICompany.COMPANY_SELF) >= AITown.TOWN_RATING_MEDIOCRE) break;
					local tile = S(x + i, y + j);
					if (AIMap.IsValidTile(tile) && AITile.GetClosestTown(tile) == town && AITile.IsBuildable(tile)) AITile.PlantTree(tile);
				}
				if (AITile.LevelTiles(S(x, y), S(x + width, y + height)) || AIError.GetLastError() == AIError.ERR_ALREADY_BUILT || AITile.GetSlope(S(x + 2, y + 3)) == AITile.SLOPE_FLAT) return [x, y];
			}
		}
	}
	return null;
}

/** The road in front of a subway entrance must be at the same height, and near houses. */
function SubwayTest::TestEntrancesOnHill()
{
	print("");
	print("--Entrances on a hill--");
	/* Far away from any houses. */
	AIRoad.BuildRoad(S(97, 106), S(97, 107));
	AIRail.BuildRailStation(U(97, 108), AIRail.RAILTRACK_NW_SE, 1, 1, AIStation.STATION_NEW);
	Report("Without houses nearby", AIRail.BuildSubwayEntrance(S(96, 106), S(97, 106), AIStation.GetStationID(U(97, 108))));

	local place = this.FindFlatLandInTown(6, 7);
	print("  Found flat land in a town: " + (place != null));
	if (place == null) return;
	local x = place[0];
	local y = place[1];
	Report("Hill", AITile.RaiseTile(S(x + 2, y + 3), AITile.SLOPE_ELEVATED));
	Report("Road over the hill", AIRoad.BuildRoad(S(x + 2, y + 1), S(x + 2, y + 5)));
	Report("Road next to the hill", AIRoad.BuildRoad(S(x + 4, y + 2), S(x + 4, y + 4)));
	Report("Station", AIRail.BuildRailStation(U(x + 2, y + 3), AIRail.RAILTRACK_NW_SE, 1, 1, AIStation.STATION_NEW));
	local station = AIStation.GetStationID(U(x + 2, y + 3));
	Report("At the foot of the hill", AIRail.BuildSubwayEntrance(S(x + 1, y + 1), S(x + 2, y + 1), station));
	Report("Next to a road going up", AIRail.BuildSubwayEntrance(S(x + 1, y + 2), S(x + 2, y + 2), station));
	Report("At the top of the hill", AIRail.BuildSubwayEntrance(S(x + 1, y + 3), S(x + 2, y + 3), station));
	Report("Above a road", AIRail.BuildSubwayEntrance(S(x + 3, y + 3), S(x + 4, y + 3), station));

	/* The road cannot be removed while an entrance needs it. */
	Report("Demolish the road at the top", AITile.DemolishTile(S(x + 2, y + 3)));
	Report("Remove the whole road", AIRoad.RemoveRoad(S(x + 2, y + 1), S(x + 2, y + 5)));
	print("  What remains: " + AIRoad.IsRoadTile(S(x + 2, y + 1)) + " " + AIRoad.IsRoadTile(S(x + 2, y + 2)) + " " + AIRoad.IsRoadTile(S(x + 2, y + 3)) + " " + AIRoad.IsRoadTile(S(x + 2, y + 4)) + " " + AIRoad.IsRoadTile(S(x + 2, y + 5)));
	Report("Bus stop at the top", AIRoad.BuildDriveThroughRoadStation(S(x + 2, y + 3), S(x + 2, y + 2), AIRoad.ROADVEHTYPE_BUS, AIStation.STATION_NEW));
	Report("Demolish the bus stop with the road", AITile.DemolishTile(S(x + 2, y + 3)));
	Report("Remove the bus stop only", AIRoad.RemoveRoadStation(S(x + 2, y + 3)));
	print("  The road is still there: " + AIRoad.IsRoadTile(S(x + 2, y + 3)));
	Report("Demolish the entrance", AITile.DemolishTile(S(x + 1, y + 3)));
	Report("Demolish the road at the top", AITile.DemolishTile(S(x + 2, y + 3)));

	Report("Entrance at the other road", AIRail.BuildSubwayEntrance(S(x + 5, y + 3), S(x + 4, y + 3), station));
	Report("Level crossing in front of it", AIRail.BuildRailTrack(S(x + 4, y + 3), AIRail.RAILTRACK_NE_SW));
	Report("Demolish the crossing", AITile.DemolishTile(S(x + 4, y + 3)));
	Report("Remove the rails", AIRail.RemoveRailTrack(S(x + 4, y + 3), AIRail.RAILTRACK_NE_SW));
	print("  The road is still there: " + AIRoad.IsRoadTile(S(x + 4, y + 3)));
}

/** Everything except rail construction must be refused underground. */
function SubwayTest::TestRefused()
{
	print("");
	print("--Refused underground--");
	AIRoad.SetCurrentRoadType(AIRoad.ROADTYPE_ROAD);
	Report("Road", AIRoad.BuildRoad(U(20, 20), U(25, 20)));
	Report("Road stop", AIRoad.BuildDriveThroughRoadStation(U(20, 20), U(21, 20), AIRoad.ROADVEHTYPE_BUS, AIStation.STATION_NEW));
	Report("Road depot", AIRoad.BuildRoadDepot(U(20, 20), U(21, 20)));
	Report("Raising land", AITile.RaiseTile(U(20, 20), AITile.SLOPE_N));
	Report("Lowering land", AITile.LowerTile(U(20, 20), AITile.SLOPE_N));
	Report("Trees", AITile.PlantTree(U(20, 20)));
	Report("Canal", AIMarine.BuildCanal(U(20, 20)));
	Report("Tunnel", AITunnel.BuildTunnel(AIVehicle.VT_RAIL, U(20, 20)));
	Report("Bridge", AIBridge.BuildBridge(AIVehicle.VT_RAIL, AIBridgeList_Length(5).Begin(), U(20, 20), U(24, 20)));
	Report("Rail waypoint", AIRail.BuildRailWaypoint(U(20, 20)));
	Report("Sign", AISign.IsValidSign(AISign.BuildSign(U(20, 20), "Mind the gap")));
	Report("Demolishing rock", AITile.DemolishTile(U(20, 20)));
	Report("Ramp from below", AITunnel.BuildSubwayRamp(U(20, 20)));
	print("  There is a lake: " + AITile.IsWaterTile(S(32, 57)) + ", buildable below it: " + AITile.IsBuildable(U(32, 57)));
	Report("Track below water", AIRail.BuildRailTrack(U(32, 57), AIRail.RAILTRACK_NE_SW));
	Report("Station below water", AIRail.BuildRailStation(U(30, 57), AIRail.RAILTRACK_NE_SW, 1, 4, AIStation.STATION_NEW));
	Report("Depot below water", AIRail.BuildRailDepot(U(32, 57), U(33, 57)));
	Report("Ramp on flat land", AITunnel.BuildSubwayRamp(S(70, 80)));
	Report("Rail to the other layer", AIRail.BuildRail(S(20, 20), S(21, 20), U(25, 20)));
	Report("Rail over the border", AIRail.BuildRail(U(20, 124), U(20, 125), S(20, 1)));
	Report("Station over the border", AIRail.BuildRailStation(U(20, 125), AIRail.RAILTRACK_NW_SE, 1, 4, AIStation.STATION_NEW));
	local list = AITileList();
	list.AddRectangle(S(20, 20), U(22, 22));
	print("  Tiles in a rectangle between layers: " + list.Count());
	list.AddRectangle(U(20, 20), U(22, 22));
	print("  Tiles in an underground rectangle: " + list.Count());
}

function SubwayTest::BuildLine()
{
	print("");
	print("--Building--");

	/* Ketford: two platforms below the centre, with signals and a junction at both ends. */
	Report("City station", AIRail.BuildRailStation(U(54, 72), AIRail.RAILTRACK_NE_SW, 2, 4, AIStation.STATION_NEW));
	foreach (y in [72, 73]) {
		Report("City platform exits", AIRail.BuildRail(U(57, y), U(58, y), U(59, y)) && AIRail.BuildRail(U(54, y), U(53, y), U(52, y)));
		Report("City signals", AIRail.BuildSignal(U(58, y), U(57, y), AIRail.SIGNALTYPE_PBS) && AIRail.BuildSignal(U(53, y), U(54, y), AIRail.SIGNALTYPE_PBS));
	}
	Report("City junctions", AIRail.BuildRail(U(58, 73), U(59, 73), U(59, 72)) && AIRail.BuildRail(U(59, 73), U(59, 72), U(60, 72)) &&
			AIRail.BuildRail(U(53, 73), U(52, 73), U(52, 72)) && AIRail.BuildRail(U(52, 73), U(52, 72), U(51, 72)));

	/* West to Sardingham, past the lake, with a curve and a depot. */
	Report("Line west", AIRail.BuildRail(U(53, 72), U(52, 72), U(22, 72)));
	Report("Curve", AIRail.BuildRail(U(23, 72), U(22, 72), U(22, 71)));
	Report("Line north", AIRail.BuildRail(U(22, 72), U(22, 71), U(22, 50)));
	Report("Town station", AIRail.BuildRailStation(U(22, 47), AIRail.RAILTRACK_NW_SE, 1, 4, AIStation.STATION_NEW));
	Report("Depot", AIRail.BuildRailDepot(U(48, 73), U(48, 72)));
	Report("Depot junction", AIRail.BuildRail(U(48, 73), U(48, 72), U(47, 72)) && AIRail.BuildRail(U(48, 73), U(48, 72), U(49, 72)));

	/* East to a station on the surface. */
	Report("Slope for the ramp", AITile.RaiseTile(S(75, 72), AITile.SLOPE_N | AITile.SLOPE_E));
	local costs = AIAccounting();
	{
		local test = AITestMode();
		Report("Test ramp", AITunnel.BuildSubwayRamp(S(75, 72)));
		print("  Not built by a test: " + !AITunnel.IsSubwayRampTile(S(75, 72)));
	}
	local estimate = costs.GetCosts();
	costs.ResetCosts();
	Report("Ramp", AITunnel.BuildSubwayRamp(S(75, 72)));
	print("  Estimate is right: " + (estimate == costs.GetCosts() && estimate > 0));
	print("  Ends: " + Name(AITunnel.GetOtherTunnelEnd(S(75, 72))) + " / " + Name(AITunnel.GetOtherTunnelEnd(U(74, 72))));
	print("  Both ends are ramps: " + AITunnel.IsSubwayRampTile(S(75, 72)) + " " + AITunnel.IsSubwayRampTile(U(74, 72)) + ", also tunnels: " + AITunnel.IsTunnelTile(S(75, 72)));
	print("  Nothing else changed: " + AITunnel.IsSubwayRampTile(U(75, 72)) + " " + AITunnel.IsSubwayRampTile(S(74, 72)));
	Report("Ramp on a ramp", AITunnel.BuildSubwayRamp(S(75, 72)));
	Report("Line east", AIRail.BuildRail(U(58, 72), U(59, 72), U(74, 72)));
	Report("Surface station", AIRail.BuildRailStation(S(79, 72), AIRail.RAILTRACK_NE_SW, 1, 4, AIStation.STATION_NEW));
	Report("Surface line", AIRail.BuildRail(S(75, 72), S(76, 72), S(79, 72)));
	Report("Surface depot", AIRail.BuildRailDepot(S(77, 73), S(77, 72)) &&
			AIRail.BuildRail(S(77, 73), S(77, 72), S(76, 72)) && AIRail.BuildRail(S(77, 73), S(77, 72), S(78, 72)));

	print("  Signal: " + (AIRail.GetSignalType(U(58, 72), U(57, 72)) == AIRail.SIGNALTYPE_PBS));
	print("  Connected: " + AIRail.AreTilesConnected(U(23, 72), U(22, 72), U(22, 71)));
	print("  City station is at " + Name(AIStation.GetLocation(AIStation.GetStationID(U(54, 72)))) + ", " + AIStation.GetName(AIStation.GetStationID(U(54, 72))));
	print("  City station tiles: " + AITileList_StationType(AIStation.GetStationID(U(54, 72)), AIStation.STATION_TRAIN).Count());
	print("  City station covers " + AITileList_StationCoverage(AIStation.GetStationID(U(54, 72))).Count() + " tiles, the first is " + Name(AITileList_StationCoverage(AIStation.GetStationID(U(54, 72))).Begin()));
	print("  Rail pieces: " + AIInfrastructure.GetRailPieceCount(AICompany.COMPANY_SELF, AIRail.GetCurrentRailType()) + ", signals: " + AIInfrastructure.GetInfrastructurePieceCount(AICompany.COMPANY_SELF, AIInfrastructure.INFRASTRUCTURE_SIGNALS) + ", stations: " + AIInfrastructure.GetInfrastructurePieceCount(AICompany.COMPANY_SELF, AIInfrastructure.INFRASTRUCTURE_STATION));
}

/** Combine a subway station with road stops on the surface. */
function SubwayTest::TestJoining()
{
	print("");
	print("--Joining--");
	local city = AIStation.GetStationID(U(54, 72));
	print("  Underground is not adjacent to the surface: " + (AIStation.GetStationID(S(54, 72)) == AIStation.GetStationID(U(54, 72))));
	Report("Surface platform", AIRail.BuildRailStation(S(60, 76), AIRail.RAILTRACK_NW_SE, 1, 2, city));
	print("  Same station: " + (AIStation.GetStationID(S(60, 76)) == city) + ", tiles: " + AITileList_StationType(city, AIStation.STATION_TRAIN).Count());
	Report("Too far away", AIRail.BuildRailStation(S(75, 76), AIRail.RAILTRACK_NW_SE, 1, 2, city));
	Report("Remove surface platform", AITile.DemolishTile(S(60, 76)));
	print("  Underground platforms are still there: " + AIRail.IsRailStationTile(U(54, 72)) + ", tiles: " + AITileList_StationType(city, AIStation.STATION_TRAIN).Count());
}

/** Find the first place around a tile where a subway entrance can be built, and the tile in front of it, in a deterministic order. */
function SubwayTest::FindEntrance(x, y, station)
{
	local test = AITestMode();
	for (local r = 0; r < 8; r++) {
		for (local dx = -r; dx <= r; dx++) for (local dy = -r; dy <= r; dy++) {
			if (abs(dx) != r && abs(dy) != r) continue;
			local tile = S(x + dx, y + dy);
			foreach (offset in [S(1, 0), S(0, 1), -S(1, 0), -S(0, 1)]) {
				if (AIRail.BuildSubwayEntrance(tile, tile + offset, station)) return [tile, tile + offset];
			}
		}
	}
	return [AIMap.TILE_INVALID, AIMap.TILE_INVALID];
}

/** Only the area around the entrances of an underground station is served. */
function SubwayTest::TestEntrances()
{
	print("");
	print("--Entrances--");
	local city = AIStation.GetStationID(U(54, 72));
	local town = AIStation.GetStationID(U(22, 48));
	print("  Tiles covered without entrance: " + AITileList_StationCoverage(city).Count() + " " + AITileList_StationCoverage(town).Count());

	local place = this.FindEntrance(56, 70, city);
	local first = place[0];
	local front = place[1];
	print("  In front of it is a road: " + AIRoad.IsRoadTile(front));
	Report("Facing away from the road", AIRail.BuildSubwayEntrance(first, first + first - front, city));
	Report("Without a road", AIRail.BuildSubwayEntrance(S(60, 77), S(61, 77), city));
	local pieces = AIInfrastructure.GetInfrastructurePieceCount(AICompany.COMPANY_SELF, AIInfrastructure.INFRASTRUCTURE_STATION);
	print("  Not built by a test: " + !AIRail.IsSubwayEntranceTile(first));
	Report("City entrance at " + Name(first) + " facing " + Name(front), AIRail.BuildSubwayEntrance(first, front, city));
	print("  Is an entrance: " + AIRail.IsSubwayEntranceTile(first) + ", of the city station: " + (AIStation.GetStationID(first) == city) + ", a rail station: " + AIRail.IsRailStationTile(first));
	print("  Infrastructure: " + (AIInfrastructure.GetInfrastructurePieceCount(AICompany.COMPANY_SELF, AIInfrastructure.INFRASTRUCTURE_STATION) - pieces));
	print("  Tiles covered by one entrance: " + AITileList_StationCoverage(city).Count() + ", accepts passengers: " + (AITile.GetCargoAcceptance(first, 0, 1, 1, AIStation.GetCoverageRadius(AIStation.STATION_TRAIN)) >= 8));

	place = this.FindEntrance(60, 75, AIStation.STATION_JOIN_ADJACENT);
	local second = place[0];
	Report("Second entrance at " + Name(second) + " for the closest station", AIRail.BuildSubwayEntrance(second, place[1], AIStation.STATION_JOIN_ADJACENT));
	print("  Of the city station: " + (AIStation.GetStationID(second) == city) + ", tiles covered: " + AITileList_StationCoverage(city).Count());

	Report("On top of an entrance", AIRail.BuildSubwayEntrance(first, front, city));
	Report("Rail over an entrance", AIRail.BuildRailTrack(first, AIRail.RAILTRACK_NE_SW));
	Report("Underground", AIRail.BuildSubwayEntrance(U(56, 70), U(57, 70), city));
	Report("Front is not adjacent", AIRail.BuildSubwayEntrance(first, first + S(2, 0), city));
	Report("Front is the tile itself", AIRail.BuildSubwayEntrance(first, first, city));
	Report("As a new station", AIRail.BuildSubwayEntrance(first, first + S(1, 0), AIStation.STATION_NEW));
	Report("Too far from the city station", AIRail.BuildSubwayEntrance(S(80, 76), S(81, 76), city));
	Report("No station nearby", AIRail.BuildSubwayEntrance(S(100, 20), S(101, 20), AIStation.STATION_JOIN_ADJACENT));
	Report("For a station without underground platforms", AIRail.BuildSubwayEntrance(S(80, 74), S(81, 74), AIStation.GetStationID(S(79, 72))));

	Report("Remove the second entrance", AITile.DemolishTile(second));
	print("  Is gone: " + !AIRail.IsSubwayEntranceTile(second) + ", tiles covered: " + AITileList_StationCoverage(city).Count());

	place = this.FindEntrance(21, 48, town);
	local other = place[0];
	Report("Town entrance at " + Name(other), AIRail.BuildSubwayEntrance(other, place[1], town));
	this.town_entrance = other;
}

/** Find the best locomotive, the first passenger wagon, and the first mail wagon. */
function SubwayTest::ChooseEngines()
{
	local locos = AIEngineList(AIVehicle.VT_RAIL);
	locos.Valuate(AIEngine.IsWagon);
	locos.KeepValue(0);
	locos.Valuate(AIEngine.HasPowerOnRail, AIRail.GetCurrentRailType());
	locos.KeepValue(1);
	locos.Valuate(AIEngine.GetPower);
	locos.Sort(AIList.SORT_BY_VALUE, AIList.SORT_DESCENDING);
	local wagons = AIEngineList(AIVehicle.VT_RAIL);
	wagons.Valuate(AIEngine.IsWagon);
	wagons.KeepValue(1);
	wagons.Valuate(AIEngine.GetCargoType);
	local mail_wagons = AIEngineList(AIVehicle.VT_RAIL);
	mail_wagons.Valuate(AIEngine.IsWagon);
	mail_wagons.KeepValue(1);
	mail_wagons.Valuate(AIEngine.GetCargoType);
	mail_wagons.KeepValue(MAIL);
	wagons.KeepValue(0);
	return [locos.Begin(), wagons.Begin(), mail_wagons.Begin()];
}

function SubwayTest::BuildTrain(name, depot, length, from, to)
{
	local engines = this.engines;
	local train = AIVehicle.BuildVehicle(depot, engines[0]);
	if (!Report(name + " in the depot at " + Name(depot), AIVehicle.IsValidVehicle(train))) return;
	for (local i = 0; i < length; i++) {
		local wagon = AIVehicle.BuildVehicle(depot, engines[i == 0 ? 2 : 1]);
		if (AIVehicle.IsValidVehicle(wagon)) AIVehicle.MoveWagon(wagon, 0, train, 0);
	}
	print("  Length: " + AIVehicle.GetLength(train) + ", wagons: " + (AIVehicle.GetNumWagons(train) - 1));
	Report("Orders", AIOrder.AppendOrder(train, from, AIOrder.OF_NON_STOP_INTERMEDIATE) && AIOrder.AppendOrder(train, to, AIOrder.OF_NON_STOP_INTERMEDIATE));
	print("  Order destinations: " + Name(AIOrder.GetOrderDestination(train, 0)) + " / " + Name(AIOrder.GetOrderDestination(train, 1)));
	AIVehicle.SetName(train, name);
	Report("Start", AIVehicle.StartStopVehicle(train));
	this.trains.append(train);
	this.visits[train] <- [];
}

function SubwayTest::BuildTrains()
{
	print("");
	print("--Trains--");
	this.trains = [];
	this.visits = {};
	this.engines = this.ChooseEngines();
	this.BuildTrain("Metro", U(48, 73), 5, U(54, 72), U(22, 48));
	this.BuildTrain("Suburban", S(77, 73), 7, S(80, 72), U(54, 72));
}

/** Let the trains run, and remember where they stop. */
function SubwayTest::Run(ticks, reverse_in_ramp)
{
	local layers = {};
	local reversals = 0;
	for (local end = this.GetTick() + ticks; this.GetTick() < end; this.Sleep(3)) {
		foreach (train in this.trains) {
			local tile = AIVehicle.GetLocation(train);
			if (AIVehicle.GetState(train) == AIVehicle.VS_CRASHED) { print("  Crashed: " + AIVehicle.GetName(train) + " at " + Name(tile)); return; }
			layers[AIVehicle.GetName(train) + (AIMap.IsUndergroundTile(tile) ? " underground" : " on the surface")] <- true;
			if (AIVehicle.GetState(train) == AIVehicle.VS_AT_STATION) {
				local visit = Name(AIStation.GetLocation(AIStation.GetStationID(tile))) + (AIMap.IsUndergroundTile(tile) ? " (underground platform)" : " (surface platform)");
				local list = this.visits[train];
				if (list.len() == 0 || list[list.len() - 1] != visit) list.append(visit);
			}
			if (reverse_in_ramp && reversals < 12 && AITunnel.IsSubwayRampTile(tile) && AIVehicle.ReverseVehicle(train)) {
				reversals++;
				this.Sleep(7 + reversals * 5);
			}
		}
	}
	if (reverse_in_ramp) print("  Reversed in the ramp: " + reversals);
	foreach (train in this.trains) {
		local name = AIVehicle.GetName(train);
		print("  " + name + " was underground: " + (name + " underground" in layers) + ", on the surface: " + (name + " on the surface" in layers));
	}
}

function SubwayTest::PrintVisits(count)
{
	foreach (train in this.trains) {
		print("  " + AIVehicle.GetName(train) + " made at least " + count + " stops: " + (this.visits[train].len() >= count));
		foreach (i, visit in this.visits[train]) if (i < 3) print("    " + visit);
		print("    Carries passengers: " + (AIVehicle.GetCargoLoad(train, 0) > 0));
	}
}

/** Print the cargoes that a station accepts. */
function SubwayTest::PrintAccepted(station)
{
	local accepted = "";
	foreach (cargo, _ in AICargoList_StationAccepting(station)) accepted += " " + AICargo.GetCargoLabel(cargo);
	print("    Accepts:" + accepted);
}

/** Build a train for one cargo, wait until it stops at a station, and return where that is. Afterwards the train is sold, unless it is still needed. */
function SubwayTest::FirstStop(depot, wagon_type, station, flags, sell)
{
	local train = AIVehicle.BuildVehicle(depot, this.engines[0]);
	local wagon = AIVehicle.BuildVehicle(depot, wagon_type);
	if (!AIVehicle.IsValidVehicle(train) || !AIVehicle.IsValidVehicle(wagon)) return "nowhere, not built";
	AIVehicle.MoveWagon(wagon, 0, train, 0);
	AIOrder.AppendOrder(train, station, flags);
	AIVehicle.StartStopVehicle(train);
	for (local i = 0; i < 1500 && AIVehicle.GetState(train) != AIVehicle.VS_AT_STATION; i++) this.Sleep(1);
	local stop = AIVehicle.GetState(train) == AIVehicle.VS_AT_STATION ? (AIMap.IsUndergroundTile(AIVehicle.GetLocation(train)) ? "underground" : "on the surface") : "nowhere";
	if (!sell) {
		this.freight_train = train;
		return stop;
	}
	AIVehicle.SendVehicleToDepot(train);
	for (local i = 0; i < 1500 && !AIVehicle.IsStoppedInDepot(train); i++) this.Sleep(1);
	return stop + (AIVehicle.SellVehicle(train) ? "" : ", not sold");
}

/** Stations with platforms on both levels handle other cargo than passengers only on the surface. */
function SubwayTest::TestFreight()
{
	print("");
	print("--Freight at stations with both levels--");

	/* The entrance of the city station is near houses with mail, but the new platform on the surface is not. */
	local city = AIStation.GetStationID(U(54, 72));
	local radius = AIStation.GetCoverageRadius(AIStation.STATION_TRAIN);
	Report("Surface platform outside the city", AIRail.BuildRailStation(S(63, 64), AIRail.RAILTRACK_NE_SW, 1, 2, city));
	Report("Depot next to it", AIRail.BuildRailDepot(S(65, 64), S(64, 64)));
	print("  Mail around the platform: " + AITile.GetCargoProduction(S(63, 64), MAIL, 2, 1, radius) + " " + AITile.GetCargoAcceptance(S(63, 64), MAIL, 2, 1, radius));
	print("  Mail around the entrance: " + (AITile.GetCargoProduction(S(55, 68), MAIL, 1, 1, radius) > 0) + " " + (AITile.GetCargoAcceptance(S(55, 68), MAIL, 1, 1, radius) >= 8));
	this.PrintAccepted(city);
	print("  Mail train stops " + this.FirstStop(S(65, 64), this.engines[2], S(63, 64), AIOrder.OF_FULL_LOAD_ANY, false));

	/* The train needs the rail type that was there before the conversion. */
	Report("Convert the line back", AIRail.ConvertRailType(U(70, 72), U(74, 72), AIRail.GetCurrentRailType()));
	Report("Ramp", AITunnel.BuildSubwayRamp(S(75, 72)));

	/* The platform underground is closer to the depot than the one on the surface. */
	Report("Line to an underground platform", AIRail.BuildRail(U(71, 72), U(72, 72), U(72, 71)) && AIRail.BuildRail(U(72, 72), U(72, 71), U(73, 71)) && AIRail.BuildRail(U(72, 71), U(73, 71), U(75, 71)));
	Report("Underground platform", AIRail.BuildRailStation(U(75, 71), AIRail.RAILTRACK_NE_SW, 1, 4, AIStation.GetStationID(S(79, 72))));
	Report("Depot underground", AIRail.BuildRailDepot(U(70, 73), U(70, 72)) && AIRail.BuildRail(U(70, 73), U(70, 72), U(71, 72)));
	print("  Passenger train stops " + this.FirstStop(U(70, 73), this.engines[1], S(79, 72), AIOrder.OF_NONE, true));
	print("  Mail train stops " + this.FirstStop(U(70, 73), this.engines[2], S(79, 72), AIOrder.OF_NONE, true));
	Report("Disconnect the surface platform", AITile.DemolishTile(S(78, 72)));
	print("  Mail train stops " + this.FirstStop(U(70, 73), this.engines[2], S(79, 72), AIOrder.OF_NONE, true));

	/* Meanwhile the other train waited for mail. */
	print("  Mail is served in the city: " + AIStation.HasCargoRating(city, MAIL) + ", mail from around the entrance: " + (AIStation.GetCargoWaiting(city, MAIL) + AIVehicle.GetCargoLoad(this.freight_train, MAIL)));
}

function SubwayTest::Start()
{
	AICompany.SetLoanAmount(AICompany.GetMaxLoanAmount());
	local rails = AIRailTypeList();
	AIRail.SetCurrentRailType(rails.Begin());

	this.TestMap();
	this.TestRefused();
	this.BuildLine();
	this.TestJoining();
	this.TestEntrances();
	this.BuildTrains();

	print("");
	print("--Running--");
	this.Run(12000, false);
	this.PrintVisits(3);
	print("  Paid for passengers: " + (AICompany.GetQuarterlyIncome(AICompany.COMPANY_SELF, AICompany.CURRENT_QUARTER) + AICompany.GetQuarterlyIncome(AICompany.COMPANY_SELF, AICompany.CURRENT_QUARTER + 1) > 0));
	foreach (tile in [U(54, 72), U(22, 48), S(80, 72)]) {
		local station = AIStation.GetStationID(tile);
		print("  Passengers are served at " + AIStation.GetName(station) + ": " + AIStation.HasCargoRating(station, 0) + ", mail: " + AIStation.HasCargoRating(station, MAIL) + ", waiting mail: " + (AIStation.GetCargoWaiting(station, MAIL) > 0));
		this.PrintAccepted(station);
	}

	/* Only the part on the surface handles other cargo. */
	local city = AIStation.GetStationID(U(54, 72));
	Report("Add a surface platform", AIRail.BuildRailStation(S(60, 76), AIRail.RAILTRACK_NW_SE, 1, 2, city));
	this.PrintAccepted(city);
	Report("Remove it", AITile.DemolishTile(S(60, 76)));

	print("");
	print("--Reversing in the ramp--");
	this.Run(5000, true);

	print("");
	print("--Removing--");
	local suburban = this.trains[1];
	for (local i = 0; i < 4000 && !AITunnel.IsSubwayRampTile(AIVehicle.GetLocation(suburban)); i++) this.Sleep(1);
	Report("Ramp with a train inside", AITunnel.RemoveTunnel(S(75, 72)));
	Report("Rail below a train", AITile.DemolishTile(AIVehicle.GetLocation(this.trains[0])));
	foreach (train in this.trains) AIVehicle.SendVehicleToDepot(train);
	for (local i = 0; i < 6000; i++) {
		local stopped = 0;
		foreach (train in this.trains) if (AIVehicle.IsStoppedInDepot(train)) stopped++;
		if (stopped == this.trains.len()) break;
		this.Sleep(1);
	}
	foreach (train in this.trains) {
		local name = AIVehicle.GetName(train);
		Report("Sell " + name, AIVehicle.SellVehicle(train));
	}
	Report("Ramp from below", AITunnel.RemoveTunnel(U(74, 72)));
	print("  Both ends are gone: " + !AITunnel.IsTunnelTile(S(75, 72)) + " " + !AITunnel.IsTunnelTile(U(74, 72)));
	print("  The tile below is rock again: " + AITile.IsBuildable(U(74, 72)));
	local electrified = AIRailTypeList();
	electrified.Valuate(AIRail.TrainHasPowerOnRail, AIRail.GetCurrentRailType());
	electrified.RemoveItem(AIRail.GetCurrentRailType());
	Report("Convert rail", AIRail.ConvertRailType(U(20, 45), U(74, 75), electrified.Begin()));
	print("  Converted: " + (AIRail.GetRailType(U(22, 60)) == electrified.Begin()) + ", only underground: " + (AIRail.GetRailType(S(77, 72)) == AIRail.GetCurrentRailType()));
	Report("Town station", AIRail.RemoveRailStationTileRectangle(U(22, 47), U(22, 50), false));
	print("  Platforms are gone: " + !AIRail.IsRailStationTile(U(22, 47)));
	local town = AIStation.GetStationID(this.town_entrance);
	print("  The entrance remains: " + AIRail.IsSubwayEntranceTile(this.town_entrance) + ", tiles covered: " + AITileList_StationCoverage(town).Count());
	Report("Second entrance without platforms", AIRail.BuildSubwayEntrance(this.town_entrance + S(0, 1), this.town_entrance + S(1, 1), town));
	Report("Entrance", AITile.DemolishTile(this.town_entrance));
	print("  Is gone: " + !AIRail.IsSubwayEntranceTile(this.town_entrance));

	this.TestTunnels();
	this.TestWaterAbove();
	this.TestEntrancesOnHill();
	this.TestFreight();
	print("END");
}
