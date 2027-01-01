#pragma once
#include "World/RTSWorldGrid.h"

namespace RTSWorld
{
enum ETile : uint8
{
	Water,
	Shore,
	Meadow,
	Grass,
	Forest,
	Rock,
	Road,
	Pine,
	Tip,
	Tuft,
	Pebble,
	Trail,
	Ripple,
	Bark,
	Fern,
	Count
};

inline const FVector HomeCenter(-1000, 0, 0);

struct FLayout
{
	TArray<uint8> Tiles;
	TArray<FVector> Camps, Ore, Crystals;
	FVector Relic = FVector::ZeroVector;
	bool Passable(int32 I) const
	{
		return Tiles[I] != Water && Tiles[I] != Rock;
	}
	void Generate(int32 Seed);
	bool Connected() const;
};
} // namespace RTSWorld
