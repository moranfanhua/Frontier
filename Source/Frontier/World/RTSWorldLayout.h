#pragma once
#include "World/RTSWorldGrid.h"
#include "RTSWorldLayout.generated.h"

UENUM(BlueprintType)
enum class ERTSMapType : uint8
{
	Auto UMETA(DisplayName = "按种子选择"),
	Plains UMETA(DisplayName = "平原"),
	Canyon UMETA(DisplayName = "峡谷"),
	Lakes UMETA(DisplayName = "湖泊"),
	Forest UMETA(DisplayName = "森林"),
	Basin UMETA(DisplayName = "盆地"),
	Mountains UMETA(DisplayName = "群山")
};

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

enum class ERegion : uint8
{
	Wild,
	Home,
	Expansion,
	Stronghold,
	Contested
};

struct FPass
{
	FVector CenterPoint = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;
	FVector At(int Along, int Across) const
	{
		return CenterPoint + CellSize * (Forward * Along + FVector(-Forward.Y, Forward.X, 0) * Across);
	}
};

struct FLayout
{
	ERTSMapType Type = ERTSMapType::Auto;
	FPass Pass;
	TArray<ERegion> Regions;
	TArray<uint8> Tiles;
	TArray<FVector> Camps, Ore, Crystals;
	FVector Headquarters = FVector::ZeroVector;
	FVector Relic = FVector::ZeroVector;
	bool Passable(int32 I) const
	{
		return Tiles[I] != Water && Tiles[I] != Rock;
	}
	void Generate(int32 Seed, ERTSMapType Requested = ERTSMapType::Auto);
	bool Connected() const;
};
} // namespace RTSWorld
