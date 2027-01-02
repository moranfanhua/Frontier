#pragma once
#include "CoreMinimal.h"
#include "Buildings/RTSConstructionSite.h"
#include "RTSVictory.generated.h"

class URTSThreatDirector;
class ARTSRelic;
UENUM()
enum class ERTSRoute : uint8
{
	Conquest,
	Launch,
	Ascension,
	Settlement,
	None
};
USTRUCT()
struct FRTSModulePlan
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere)
	FString Name;
	UPROPERTY(EditAnywhere)
	FRTSBundle Materials;
	UPROPERTY(EditAnywhere)
	ERTSTech Tech = ERTSTech::Spaceport;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int Seconds = 30;
};
UCLASS(BlueprintType)
class FRONTIER_API URTSVictoryRules : public UDataAsset
{
	GENERATED_BODY()
public:
	URTSVictoryRules();
	UPROPERTY(EditAnywhere, EditFixedSize)
	TArray<FRTSModulePlan> Modules;
	UPROPERTY(EditAnywhere)
	FRTSBundle LaunchCost = FRTSBundle(0, 0, 0, 0, 0, 0, 0, 60);
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0"))
	int LaunchFood = 100;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int LaunchSeconds = 360;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int DecodeSeconds = 180;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int ExperimentSeconds = 420;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int SettlementSeconds = 600;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int Population = 80;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int Housing = 100;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int Technologies = 35;
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1"))
	int Grace = 45;
	bool Valid() const;
};
UCLASS(Abstract)
class FRONTIER_API ARTSMonument : public ARTSConstructionSite
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	void Configure(const TCHAR* Name, ERTSTech Tech, FRTSBundle Bill, int SizeCm, FLinearColor Color);

protected:
	void Completed(ARTSPlayerState*) override
	{
	}
};
UCLASS()
class FRONTIER_API ARTSSpaceport : public ARTSMonument
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSSpaceport();
};
UCLASS()
class FRONTIER_API ARTSObservatory : public ARTSMonument
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSObservatory();
};
UCLASS()
class FRONTIER_API ARTSAscender : public ARTSMonument
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSAscender();
};

struct FRTSGoalLine
{
	FString Name, Detail;
	bool Done = false;
	int Module = INDEX_NONE;
};
UCLASS()
class FRONTIER_API URTSVictory : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	URTSVictory();
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<URTSVictoryRules> Rules;
	void Start(ARTSPlayerState* OwnerPlayer, URTSThreatDirector* Enemy, ARTSRelic* Point);
	void EndPlay(const EEndPlayReason::Type Reason) override;
	void Captured();
	void Conquered();
	void Act(ERTSRoute Route, int Module = INDEX_NONE);
	TArray<FRTSGoalLine> Goals(ERTSRoute Route) const;
	FString Summary(ERTSRoute Route) const;
	FString Ending() const;
	static const TCHAR* Name(ERTSRoute Route);
	AActor* Focus(ERTSRoute Route) const;
	bool BuildingAllowed(const ARTSConstructionSite* Type, FVector At, FString& Reason) const;
	ERTSRoute Tracked = ERTSRoute::Conquest, Active = ERTSRoute::None, Won = ERTSRoute::None;
	int Elapsed = 0, Shortage = 0, Peak = 0, TechCount = 0, WaveCount = 0;
	int Duration(ERTSRoute Route) const;
	int Job = INDEX_NONE, Remaining = 0;
	FString Record, Problem;

private:
	friend struct FRTSVictoryCheck;
	TWeakObjectPtr<ARTSPlayerState> Player;
	TWeakObjectPtr<URTSThreatDirector> Director;
	TWeakObjectPtr<ARTSRelic> Relic;
	TWeakObjectPtr<ARTSSpaceport> Port;
	TWeakObjectPtr<ARTSObservatory> Station;
	TWeakObjectPtr<ARTSAscender> Core;
	TWeakObjectPtr<AActor> Protected;
	FTimerHandle Clock;
	TSet<int> Modules;
	float Decoded = 0;
	int NextWave = 0, NextFault = 0, Fault = 0;
	bool Held = false, Industry = false, Advanced = false;
	void TickSecond();
	void Survey();
	void Notify(const FString& Text) const;
	void ResetCrisis(bool Failed);
	void Win(ERTSRoute Route);
	void UpdateLoad();
};
