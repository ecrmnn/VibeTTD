/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file station_layout_type.h Functions related to station layouts. */

#ifndef STATION_LAYOUT_TYPE_H
#define STATION_LAYOUT_TYPE_H

#include "newgrf_station.h"
#include "station_map.h"

template <StationType T>
class RailStationTileLayout {
private:
	std::span<const StationGfx> layout{}; ///< Predefined tile layout.
	uint platforms; ///< Number of platforms.
	uint length; ///< Length of platforms.
	bool reverse_tracks; ///< Whether the layout starts at the last track.
	bool reverse_platforms; ///< Whether the layout starts at the far end of the platforms.

	/**
	 * Get the position in the layout to use for a tile of the station.
	 * @param position The position of the tile, counted along the first platform, then along the second, and so on.
	 * @return The position in the layout, which is counted from another corner when the layout is reversed.
	 */
	uint GetLayoutPosition(uint position) const
	{
		return this->GetLayoutPlatform(position / this->length) * this->length + this->GetLayoutTile(position % this->length);
	}

public:
	/**
	 * Create the layout of a station.
	 * @param spec The specification of the station, or \c nullptr for the default one.
	 * @param platforms The number of platforms.
	 * @param length The length of the platforms.
	 * @param reverse_tracks Whether the layout starts at the last track.
	 * @param reverse_platforms Whether the layout starts at the far end of the platforms.
	 */
	RailStationTileLayout(const StationSpec *spec, uint8_t platforms, uint8_t length, bool reverse_tracks = false, bool reverse_platforms = false) :
			platforms(platforms), length(length), reverse_tracks(reverse_tracks), reverse_platforms(reverse_platforms)
	{
		if (spec == nullptr) return;

		/* Look for a predefined layout for the required size. */
		auto found = spec->layouts.find(GetStationLayoutKey(platforms, length));
		if (found != std::end(spec->layouts)) this->layout = found->second;
	}

	/**
	 * Get the platform in the layout to use for a platform of the station.
	 * @param platform The number of the platform in the station.
	 * @return The number of the platform in the layout.
	 */
	uint GetLayoutPlatform(uint platform) const
	{
		return this->reverse_tracks ? this->platforms - 1 - platform : platform;
	}

	/**
	 * Get the tile along the platform in the layout to use for one of the station.
	 * @param tile The number of the tile along the platform in the station.
	 * @return The number of the tile along the platform in the layout.
	 */
	uint GetLayoutTile(uint tile) const
	{
		return this->reverse_platforms ? this->length - 1 - tile : tile;
	}

	/**
	 * Get the graphics to build for a tile, given the ones in the layout, or the other way around.
	 * The northern and southern part of the large roof trade places when the tracks are reversed.
	 * Predefined layouts stay as they are, as these numbers may be anything in a NewGRF.
	 * @param gfx The graphics in the layout.
	 * @return The graphics to build.
	 */
	StationGfx GetBuiltGfx(StationGfx gfx) const
	{
		return this->reverse_tracks && this->layout.empty() && IsInsideMM(gfx, 4, 8) ? gfx ^ 2 : gfx;
	}

	class Iterator {
		const RailStationTileLayout &stl; ///< Station tile layout being iterated.
		uint position = 0; ///< Position within iterator.
	public:
		using value_type = StationGfx;
		using difference_type = std::ptrdiff_t;
		using iterator_category = std::forward_iterator_tag;
		using pointer = void;
		using reference = void;

		Iterator(const RailStationTileLayout &stl) : stl(stl) {}

		bool operator==(const Iterator &rhs) const { return this->position == rhs.position; }
		bool operator==(const std::default_sentinel_t &) const { return this->position == this->stl.platforms * this->stl.length; }

		/**
		 * Dereference operator.
		 * @return The StationGfx value associated with the index this iterator points to.
		 */
		StationGfx operator*() const;

		Iterator &operator++()
		{
			++this->position;
			return *this;
		}

		Iterator operator++(int)
		{
			Iterator result = *this;
			++*this;
			return result;
		}
	};

	Iterator begin() const { return Iterator(*this); }
	std::default_sentinel_t end() const { return std::default_sentinel_t(); }
};

#endif /* STATION_LAYOUT_TYPE_H */
