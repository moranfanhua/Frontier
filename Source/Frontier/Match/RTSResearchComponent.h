#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "TimerManager.h"
#include "RTSResearchComponent.generated.h"

class ARTSResearchLab;
class ARTSPlayerState;
class ARTSUnit;
UENUM()
enum class ERTSTech : uint8
{
	Origin,
	Storage,
	Greenhouse,
	Nutrition,
	Cultivation,
	Medicine,
	Hydro,
	Ecology,
	Biosphere,
	Housing,
	Prefab,
	Mining,
	Construction,
	Smelting,
	Recycling,
	Robotics,
	Industry,
	Instruments,
	Network,
	Field,
	Compute,
	Training,
	Relay,
	Simulation,
	Academy,
	Drill,
	Defense,
	Weapons,
	Targeting,
	Rifling,
	Radar,
	Loader,
	Artillery,
	None
};

USTRUCT()
struct FRTSTechRow
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere)
	FString Title;
	UPROPERTY(EditAnywhere)
	FString Effect;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int32 Cost = 60;
	UPROPERTY(EditAnywhere)
	TArray<ERTSTech> Parents;
};

UCLASS()
class FRONTIER_API URTSTechnologyTree : public UDataAsset
{
	GENERATED_BODY()
public:
	URTSTechnologyTree();
	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Technology")
	TArray<FRTSTechRow> Rows;
	bool IsUsable() const;
};

UCLASS()
class FRONTIER_API URTSResearchComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URTSResearchComponent();
	static URTSResearchComponent* For(const AActor* Actor);
	const FRTSTechRow& Row(ERTSTech Id) const;
	bool Has(ERTSTech Id) const;
	bool Request(ERTSTech Id, bool Priority = false);
	bool Remove(ERTSTech Id);
	int32 Position(ERTSTech Id) const
	{
		return Queue.IndexOfByKey(Id);
	}
	ERTSTech Current() const
	{
		return Queue.IsEmpty() ? ERTSTech::None : Queue[0];
	}
	float Points(ERTSTech Id) const
	{
		return Progress.FindRef(Id);
	}
	float Rate() const;
	float RateFor(ERTSTech Id) const;
	bool Ready(ERTSTech Id, bool AllowQueue = false) const;
	TArray<ERTSTech> Plan(ERTSTech Id) const;
	bool EnqueuePath(ERTSTech Id);
	const TArray<ERTSTech>& Orders() const
	{
		return Queue;
	}
	static int32 Branch(ERTSTech Id)
	{
		return Id == ERTSTech::Origin || Id == ERTSTech::None ? -1 : (int32(Id) - 1) / 8;
	}
	int32 Staff() const;
	void Register(ARTSResearchLab* Lab);
	void Unregister(ARTSResearchLab* Lab);
	bool Assigned(ARTSUnit* Unit) const;
	void Release(ARTSUnit* Unit);
	bool UsingAsset() const
	{
		return Tree != nullptr;
	}

protected:
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend struct FRTSResearchCheck;
	UPROPERTY(EditDefaultsOnly, Category = "Research")
	TObjectPtr<URTSTechnologyTree> Tree;
	TArray<TWeakObjectPtr<ARTSResearchLab>> Labs;
	TArray<ERTSTech> Queue;
	TMap<ERTSTech, float> Progress;
	FTimerHandle Clock;
	void Advance();
	bool Active() const;
};
