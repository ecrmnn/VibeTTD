/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file vibettd_sl.cpp Code handling saving and loading of data that only exists in VibeTTD.
 *
 * VibeTTD does not have its own savegame versions, as OpenTTD would use the same numbers for something else.
 * Instead, a savegame that contains data OpenTTD does not know is marked, and starts with a list of the
 * features it needs. All other savegames are the same as those of OpenTTD. See docs/savegame_format.md.
 */

#include "../stdafx.h"

#include "saveload.h"
#include "saveload_error.hpp"
#include "saveload_internal.h"

#include "../station_base.h"
#include "../tile_map.h"
#include "../tunnel_map.h"

#include "table/strings.h"

#include "../safeguards.h"

/** Properties of a feature that can be needed to load a savegame. */
struct FeatureInfo {
	std::string_view name; ///< Name of the feature in savegames, which may never change.
	uint16_t version; ///< Current version of the data of the feature, to be increased when that data changes.
	bool (*is_used)(); ///< Function to check whether the current game uses the feature.
};

/**
 * Check whether anything has been built underground, or for it on the surface.
 * @return \c true iff there is at least one subway entrance, or one underground tile that is not solid rock.
 */
static bool IsUndergroundUsed()
{
	/* The entrances of a station remain when its platforms are removed. */
	for (const Station *st : Station::Iterate()) {
		if (!st->subway_entrances.IsEmpty()) return true;
	}

	for (Tile t : Map::IterateUnderground()) {
		if (!IsTileType(t, TileType::Clear) && !IsTileType(t, TileType::Void)) return true;
	}
	return false;
}

/** All features. */
static constexpr EnumIndexArray<FeatureInfo, VibeTTDFeature, VibeTTDFeature::End> _features{{{
	{"underground", 2, IsUndergroundUsed}, // VibeTTDFeature::Underground. Since version 2 there are subway entrances (StationType::SubwayEntrance).
}}};

static VibeTTDFeatures _features_to_save; ///< The features that are used by the game that is being saved.
static EnumIndexArray<uint16_t, VibeTTDFeature, VibeTTDFeature::End> _loaded_versions{}; ///< Version of each feature in the savegame that is being loaded, or 0 when the savegame does not use it.

/**
 * Determine which features the current game uses, just before saving it.
 * @return \c true iff the savegame has to be marked, because OpenTTD cannot load it.
 */
bool DetermineVibeTTDFeaturesToSave()
{
	_features_to_save.Reset();
	for (VibeTTDFeature feature : EnumRange(VibeTTDFeature::End)) {
		if (_features[feature].is_used()) _features_to_save.Set(feature);
	}
	return _features_to_save.Any();
}

/** Forget which features the previously loaded savegame used. */
void ResetLoadedVibeTTDFeatures()
{
	_loaded_versions = {};
}

/**
 * Get the version of the data of a feature in the savegame that is being loaded.
 * @param feature The feature.
 * @return The version, or 0 when the savegame does not use the feature.
 */
uint16_t GetLoadedVibeTTDFeatureVersion(VibeTTDFeature feature)
{
	return _loaded_versions[feature];
}

/** A feature as it is stored in the savegame. */
struct SavedFeature {
	std::string name; ///< Name of the feature.
	uint16_t version = 0; ///< Version of the data.
};

/** Description of a #SavedFeature. */
static const SaveLoad _feature_desc[] = {
	SaveLoad::String("name", SLE_OBJECT_ADDRESS(SavedFeature, name)),
	SaveLoad::Variable<VarFileType::U16>("version", SLE_OBJECT_ADDRESS(SavedFeature, version)),
};

/** The features that are needed to load the savegame. */
struct VIBEChunkHandler : ChunkHandler {
	/** Create the handler of this chunk. */
	VIBEChunkHandler() : ChunkHandler("VIBE", ChunkType::Table) {}

	bool IsNeeded() const override { return _features_to_save.Any(); }

	void Save() const override
	{
		SlTableHeader(_feature_desc);

		int index = 0;
		for (VibeTTDFeature feature : _features_to_save) {
			SavedFeature saved{std::string{_features[feature].name}, _features[feature].version};
			SlSetArrayIndex(index++);
			SlObject(&saved, _feature_desc);
		}
	}

	void Load() const override
	{
		const std::vector<SaveLoad> slt = SlTableHeader(_feature_desc);

		while (SlIterateArray() != -1) {
			SavedFeature saved;
			SlObject(&saved, slt);

			auto it = std::ranges::find(_features, saved.name, &FeatureInfo::name);
			if (it == std::end(_features) || saved.version > it->version) SlError(STR_GAME_SAVELOAD_ERROR_UNKNOWN_FEATURE, saved.name);

			_loaded_versions[static_cast<VibeTTDFeature>(std::distance(std::begin(_features), it))] = saved.version;
		}
	}

	void LoadCheck(size_t) const override { this->Load(); }
};

/** The data of an underground tile, as it is stored in the savegame. The height is always 0. */
struct SavedTile {
	uint8_t type; ///< Type of the tile, and other bits. @see Tile::type
	uint8_t m1; ///< Primarily used for ownership information.
	uint16_t m2; ///< Primarily used for indices to towns, industries and stations.
	uint8_t m3; ///< General purpose.
	uint8_t m4; ///< General purpose.
	uint8_t m5; ///< General purpose.
	uint8_t m6; ///< General purpose.
	uint8_t m7; ///< Primarily used for newgrf support.
	uint16_t m8; ///< General purpose.
};

/** Description of a #SavedTile. */
static const SaveLoad _underground_tile_desc[] = {
	SaveLoad::Variable<VarFileType::U8>("type", SLE_OBJECT_ADDRESS(SavedTile, type)),
	SaveLoad::Variable<VarFileType::U8>("m1", SLE_OBJECT_ADDRESS(SavedTile, m1)),
	SaveLoad::Variable<VarFileType::U16>("m2", SLE_OBJECT_ADDRESS(SavedTile, m2)),
	SaveLoad::Variable<VarFileType::U8>("m3", SLE_OBJECT_ADDRESS(SavedTile, m3)),
	SaveLoad::Variable<VarFileType::U8>("m4", SLE_OBJECT_ADDRESS(SavedTile, m4)),
	SaveLoad::Variable<VarFileType::U8>("m5", SLE_OBJECT_ADDRESS(SavedTile, m5)),
	SaveLoad::Variable<VarFileType::U8>("m6", SLE_OBJECT_ADDRESS(SavedTile, m6)),
	SaveLoad::Variable<VarFileType::U8>("m7", SLE_OBJECT_ADDRESS(SavedTile, m7)),
	SaveLoad::Variable<VarFileType::U16>("m8", SLE_OBJECT_ADDRESS(SavedTile, m8)),
};

/** The underground tiles that are not solid rock, by the index of the tile above them. */
struct UGMPChunkHandler : ChunkHandler {
	/** Create the handler of this chunk. */
	UGMPChunkHandler() : ChunkHandler("UGMP", ChunkType::SparseTable) {}

	bool IsNeeded() const override { return _features_to_save.Test(VibeTTDFeature::Underground); }

	void Save() const override
	{
		SlTableHeader(_underground_tile_desc);

		for (TileIndex tile : Map::IterateUnderground()) {
			if (IsTileType(tile, TileType::Clear) || IsTileType(tile, TileType::Void)) continue;

			Tile t(tile);
			SavedTile saved{t.type(), t.m1(), t.m2(), t.m3(), t.m4(), t.m5(), t.m6(), t.m7(), t.m8()};
			SlSetArrayIndex(SurfaceTile(tile).base());
			SlObject(&saved, _underground_tile_desc);
		}
	}

	void Load() const override
	{
		const std::vector<SaveLoad> slt = SlTableHeader(_underground_tile_desc);

		int index;
		while ((index = SlIterateArray()) != -1) {
			if (static_cast<uint>(index) >= Map::Size()) SlErrorCorrupt("Invalid underground tile");
			TileIndex tile = UndergroundTile(TileIndex{static_cast<uint32_t>(index)});
			if (!IsInnerTile(tile)) SlErrorCorrupt("Invalid underground tile");

			SavedTile saved{};
			SlObject(&saved, slt);

			Tile t(tile);
			t.type() = saved.type;
			t.m1() = saved.m1;
			t.m2() = saved.m2;
			t.m3() = saved.m3;
			t.m4() = saved.m4;
			t.m5() = saved.m5;
			t.m6() = saved.m6;
			t.m7() = saved.m7;
			t.m8() = saved.m8;
		}
	}
};

/** Make sure that tunnels in savegames without anything underground are not mistaken for subway ramps. */
void AfterLoadSubwayRamps()
{
	if (GetLoadedVibeTTDFeatureVersion(VibeTTDFeature::Underground) != 0) return;

	for (Tile t : Map::Iterate()) {
		/* OpenTTD does not use this bit, so it can contain anything in old savegames. */
		if (IsTunnelTile(t)) ClrBit(t.m2(), 0);
	}
}

static const VIBEChunkHandler VIBE; ///< Handler of the chunk with the used features.
/** Chunks that have to be loaded before all other ones. */
static const ChunkHandlerRef vibettd_chunk_handlers[] = {
	VIBE,
};

static const UGMPChunkHandler UGMP; ///< Handler of the chunk with the underground tiles.
/** Chunks with everything that is underground. */
static const ChunkHandlerRef underground_chunk_handlers[] = {
	UGMP,
};

extern const ChunkHandlerTable _vibettd_chunk_handlers = vibettd_chunk_handlers; ///< Table with #vibettd_chunk_handlers.
extern const ChunkHandlerTable _underground_chunk_handlers = underground_chunk_handlers; ///< Table with #underground_chunk_handlers.
