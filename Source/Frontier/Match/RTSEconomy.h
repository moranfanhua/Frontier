#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTSEconomy.generated.h"

// 口粮使用人口组件的 1/60 精度，电力是流量，两者不参与材料预留。
UENUM(BlueprintType)
enum class ERTSMaterial : uint8
{
	Ore,
	Metal,
	Parts,
	Water
};
UENUM(BlueprintType)
enum class ERTSProcess : uint8
{
	None,
	Foundry,
	Pump,
	Workshop,
	Generator,
	Warehouse
};
USTRUCT(BlueprintType)
struct FRONTIER_API FRTSBundle
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0"))
	int32 Ore = 0;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0"))
	int32 Metal = 0;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0"))
	int32 Parts = 0;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0"))
	int32 Water = 0;
	FRTSBundle() = default;
	explicit FRTSBundle(int32 O, int32 M = 0, int32 P = 0, int32 W = 0) : Ore(O), Metal(M), Parts(P), Water(W)
	{
	}
	int32& At(int i)
	{
		check(i >= 0 && i < 4);
		return i == 0 ? Ore : i == 1 ? Metal : i == 2 ? Parts : Water;
	}
	int32 At(int i) const
	{
		check(i >= 0 && i < 4);
		return i == 0 ? Ore : i == 1 ? Metal : i == 2 ? Parts : Water;
	}
	bool Valid() const
	{
		return Ore >= 0 && Metal >= 0 && Parts >= 0 && Water >= 0;
	}
	bool Empty() const
	{
		return !Ore && !Metal && !Parts && !Water;
	}
	FString Describe() const;
	static const TCHAR* Name(int i);
};
USTRUCT(BlueprintType)
struct FRONTIER_API FRTSRecipe
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere)
	ERTSProcess Machine = ERTSProcess::None;
	UPROPERTY(EditAnywhere)
	FString Title;
	UPROPERTY(EditAnywhere)
	FRTSBundle Input;
	UPROPERTY(EditAnywhere)
	FRTSBundle Output;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0.1"))
	float Seconds = 6;
	bool Valid() const
	{
		return Input.Valid() && Output.Valid() && !Output.Empty() && FMath::IsFinite(Seconds) && Seconds >= .1f &&
		       !Title.IsEmpty();
	}
};
UCLASS(BlueprintType)
class FRONTIER_API URTSEconomyRules : public UDataAsset
{
	GENERATED_BODY()
public:
	URTSEconomyRules();
	UPROPERTY(EditAnywhere)
	FRTSBundle Initial = FRTSBundle(120, 12);
	UPROPERTY(EditAnywhere)
	FRTSBundle Limits = FRTSBundle(1000, 300, 100, 200);
	UPROPERTY(EditAnywhere)
	FRTSBundle Expansion = FRTSBundle(500, 150, 50, 100);
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int32 BaseSupply = 30;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int32 GeneratorSupply = 40;
	UPROPERTY(EditAnywhere)
	TArray<FRTSRecipe> Recipes;
	const FRTSRecipe* Find(ERTSProcess type, int index) const;
};
struct FRTSPower
{
	int Supply = 0, Demand = 0;
	float Factor() const
	{
		return Demand > 0 ? FMath::Clamp(float(Supply) / Demand, 0.f, 1.f) : 1.f;
	}
};
