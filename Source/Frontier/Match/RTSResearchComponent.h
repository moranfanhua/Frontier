#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "TimerManager.h"
#include "RTSResearchComponent.generated.h"

class ARTSWorkplace;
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
	Irrigation,
	Nursery,
	Sanitation,
	Habitat,
	Cloning,
	Diet,
	Electric,
	Alloy,
	Chemistry,
	Combustion,
	Depot,
	Automation,
	Prospect,
	Purify,
	Circuit,
	Recovery,
	Calibration,
	Quantum,
	Armor,
	Optics,
	Shield,
	Rangefinder,
	Assault,
	Ambush,
	Preservation,
	ClosedLoop,
	LifeSupport,
	Cryonics,
	Resilience,
	Arcology,
	Machining,
	Spaceport,
	Propulsion,
	Fusion,
	Assembly,
	Launch,
	Archaeology,
	Decoding,
	Navigation,
	Resonance,
	Ascender,
	Upload,
	Siege,
	Logistics,
	Breach,
	Fortress,
	Command,
	Bombard,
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
	friend struct FRTSSnapshotCodec;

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
	float RelicBonus = 0;
	float Rate() const;
	float RateFor(ERTSTech Id) const;
	bool Excluded(ERTSTech Id) const;
	bool Ready(ERTSTech Id, bool AllowQueue = false) const;
	TArray<ERTSTech> Plan(ERTSTech Id) const;
	bool EnqueuePath(ERTSTech Id);
	const TArray<ERTSTech>& Orders() const
	{
		return Queue;
	}
	static int32 Branch(ERTSTech Id)
	{
		return Id == ERTSTech::Origin || Id == ERTSTech::None
		           ? -1
		           : (Id <= ERTSTech::Artillery ? (int32(Id) - 1) / 8 : ((int32(Id) - 33) / 6) % 4);
	}
	int32 Staff() const;
	void Register(ARTSWorkplace* Lab);
	void Unregister(ARTSWorkplace* Lab);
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
	friend struct FRTSVictoryCheck;
	friend struct FRTSIndustryCheck;
	friend struct FRTSArmyCheck;
	UPROPERTY(EditDefaultsOnly, Category = "Research")
	TObjectPtr<URTSTechnologyTree> Tree;
	TArray<TWeakObjectPtr<ARTSWorkplace>> Labs;
	TArray<ERTSTech> Queue;
	TMap<ERTSTech, float> Progress;
	FTimerHandle Clock;
	void Advance();
	bool Active() const;
};
