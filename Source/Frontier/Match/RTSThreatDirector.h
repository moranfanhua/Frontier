#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "TimerManager.h"
#include "RTSThreatDirector.generated.h"

class ARTSUnit;
class ARTSFoundation;
class ARTSPlayerState;
class URTSUnitDefinition;
class URTSRaiderComponent;

UENUM(BlueprintType)
enum class ERTSHostile : uint8
{
	Infantry,
	Runner,
	Bulwark,
	Marksman,
	Volatile,
	Lancer,
	Captain,
	Count UMETA(Hidden)
};
UENUM()
enum class ERTSObjective : uint8
{
	Siege,
	Raid,
	Sabotage,
	Pincer
};
enum class ERTSPhase : uint8
{
	Muster,
	March,
	Fight,
	Retreat
};

USTRUCT(BlueprintType)
struct FRTSEnemySpec
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere)
	FString Title;
	UPROPERTY(EditAnywhere)
	int32 HP = 100;
	UPROPERTY(EditAnywhere)
	int32 Damage = 15;
	UPROPERTY(EditAnywhere)
	int32 Reach = 180;
	UPROPERTY(EditAnywhere)
	int32 Speed = 350;
	UPROPERTY(EditAnywhere)
	int32 Cost = 30;
	UPROPERTY(EditAnywhere)
	int32 Tier = 1;
	UPROPERTY(EditAnywhere)
	FLinearColor Tint = FLinearColor::Red;
	UPROPERTY(EditAnywhere)
	FVector Scale = FVector::OneVector;
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<class URTSUnitVisual> VisualConfig;
};

UCLASS(BlueprintType)
class FRONTIER_API URTSThreatRules : public UDataAsset
{
	GENERATED_BODY()
public:
	URTSThreatRules();
	UPROPERTY(EditAnywhere, EditFixedSize)
	TArray<FRTSEnemySpec> Enemies;
	UPROPERTY(EditAnywhere)
	TArray<FVector> Outposts;
	UPROPERTY(EditAnywhere)
	TArray<FVector> Borders;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "60"))
	float FirstAttack = 300;
	UPROPERTY(EditAnywhere)
	FVector Headquarters = FVector(-5200, 4850, 0);
	UPROPERTY(EditAnywhere)
	TArray<FVector> TowerOffsets = {FVector(680, -120, 0), FVector(120, -680, 0)};
	UPROPERTY(EditAnywhere, meta = (ClampMin = "10"))
	float RallySeconds = 30;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "30"))
	float SafeSeconds = 100;
	UPROPERTY(EditAnywhere)
	int32 Seed = 0;
	bool Valid() const;
	// 新叙述者可在此替换间隔与预算曲线，行军和战斗不依赖曲线实现。
	virtual int Budget(float Threat, float Recovery, int Camps) const;
	virtual float Interval(FRandomStream& Stream, int Tier, int Camps, float Recovery) const;
};

UCLASS()
class FRONTIER_API ARTSEnemyCamp : public AActor
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSEnemyCamp();
	void BeginPlay() override;
	int Sector = 0;
	bool CommandPost = false;
	float NextShot = 0;
	float Reserve = 90, ReadyAt = 0, NextGuard = 0;
	float ControlRadius = 1450;
	TArray<TWeakObjectPtr<ARTSUnit>> Patrol;
	bool Known = false;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class URTSHealthComponent> HP;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class URTSOwnershipComponent> Team;

private:
	void DestroyCamp();
};

// 同一套编队偏移供出兵和地图导航检查使用。
struct FRTSRaidFormation
{
	FVector Origin, Forward;
	FVector Right() const
	{
		return FVector(-Forward.Y, Forward.X, 0);
	}
	FVector Rally(int Lane) const
	{
		return Origin + Forward * 850 + Right() * (Lane ? 480 : -480);
	}
	FVector SpawnPoint(int Slot) const
	{
		return Origin + Forward * (570 + 155 * (Slot / 4)) + Right() * ((Slot % 4 - 1.5) * 154);
	}
};

struct FRTSRaid
{
	TWeakObjectPtr<ARTSEnemyCamp> Source;
	TWeakObjectPtr<AActor> Goal;
	TArray<TWeakObjectPtr<ARTSUnit>> Members;
	ERTSObjective Mission = ERTSObjective::Siege;
	ERTSPhase Phase = ERTSPhase::Muster;
	FVector Origin = FVector::ZeroVector, Rally = FVector::ZeroVector;
	float Launch = 0, End = 0;
	int Initial = 0, Cost = 0;
	bool External = false, Identified = false, Counter = false, Finale = false;
};

UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSThreatDirector : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	URTSThreatDirector();
	void Start(ARTSPlayerState* Team, ARTSFoundation* Base, const URTSUnitDefinition* Soldier);
	void Stop();
	void EndPlay(const EEndPlayReason::Type Reason) override;
	bool UnderAttack() const;
	int Tier() const
	{
		return FMath::Clamp(int(Score / 20) + 1, 1, 5);
	}
	FString Status() const;
	FString Intel() const;
	bool Warning() const;
	FVector Contact();
	int Revision = 0;
	TWeakObjectPtr<ARTSEnemyCamp> HQ;
	TArray<TWeakObjectPtr<ARTSEnemyCamp>> Towers;
	bool Crisis = false;
	int CampCount() const
	{
		return Camps.Num();
	}
	int WaveCount() const
	{
		return Wave;
	}
	bool Reinforce(AActor* Goal, int Stage, bool Counter = false);
	void StandDown();
	void Defend(float Now);
	float NextTransfer = 90, NextCounter = 0;

	UPROPERTY(EditDefaultsOnly, Category = "Threat")
	TObjectPtr<URTSThreatRules> Rules;

private:
	friend struct FRTSThreatCheck;
	friend struct FRTSVictoryCheck;
	friend class URTSVictory;
	int32 ContactIndex = 0, ReportIndex = 0;
	FTimerHandle Clock;
	FRandomStream Random;
	TWeakObjectPtr<ARTSPlayerState> Faction, Colony;
	TWeakObjectPtr<ARTSFoundation> Home;
	TWeakObjectPtr<const URTSUnitDefinition> Template;
	TArray<TWeakObjectPtr<ARTSEnemyCamp>> Camps;
	TArray<TWeakObjectPtr<AActor>> Targets;
	TArray<FRTSRaid> Groups;
	float Score = 0, NextEvent = 0, NextSurvey = 0, Recovery = 0, LossUntil = 0;
	int PreviousPopulation = 0, PreviousBuildings = 0, PreviousHealth = 0, Wave = 0;
	bool Radar = false, Advanced = false, Scouted = false;
	void TickThreat();
	void Survey(float Now);
	void Maintain(float Now);
	void Dispatch(float Now);
	void Command(FRTSRaid& Group, float Now);
	void WeakenRelic();
	AActor* ChooseGoal(ERTSObjective Mission, FVector From) const;
	ARTSUnit* Spawn(ERTSHostile Kind, FVector At, bool Elite = false);
	bool Muster(ARTSEnemyCamp* Camp, ERTSObjective Mission, int Points, float Launch, int Lane);
	const FRTSRaid* Report() const;
};