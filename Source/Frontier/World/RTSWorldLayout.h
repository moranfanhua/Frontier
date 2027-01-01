#pragma once
#include "World/RTSWorldGrid.h"
#include "Engine/DataAsset.h"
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

USTRUCT(BlueprintType)
struct FRTSTerrainProfile
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
	double WaterLevel = .27;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
	double ForestLevel = .61;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "1"))
	double RockLevel = .75;
	FRTSTerrainProfile() = default;
	FRTSTerrainProfile(double Water, double Trees, double Rocks)
	    : WaterLevel(Water), ForestLevel(Trees), RockLevel(Rocks)
	{
	}
};
UCLASS(BlueprintType)
class FRONTIER_API URTSWorldGeneration : public UDataAsset
{
	GENERATED_BODY()
public:
	URTSWorldGeneration();
	UPROPERTY(EditAnywhere)
	TMap<ERTSMapType, FRTSTerrainProfile> Terrain;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "3600", ClampMax = "5000"))
	int32 NearResourceDistance = 4000;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "3400", ClampMax = "5000"))
	int32 BaseClearing = 3400;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1450", ClampMax = "2500"))
	int32 TargetClearing = 1450;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int32 HomeRadius = 4600;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int32 ExpansionRadius = 2600;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int32 StrongholdRadius = 3200;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int32 ContestedRadius = 4500;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "5", ClampMax = "180"))
	int32 NavigationTimeout = 30;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "5"))
	int32 RetryLimit = 2;
};
UCLASS(BlueprintType)
class FRONTIER_API URTSBuildingVision : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "32"))
	int32 Foundation = 8;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "32"))
	int32 Tower = 6;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "32"))
	int32 Standard = 3;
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
	void Generate(int32 Seed, ERTSMapType Requested = ERTSMapType::Auto, const URTSWorldGeneration* Settings = nullptr);
	bool Connected() const;
};
} // namespace RTSWorld
