#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSPlacementComponent.generated.h"

class ARTSConstructionSite;
class ARTSUnit;
class SWidget;

namespace SaveTest
{
struct FRun;
}

UCLASS()
class FRONTIER_API URTSPlacementComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct SaveTest::FRun;

public:
	URTSPlacementComponent();
	bool IsActive() const
	{
		return bActive;
	}
	void Open();
	void Choose(int32 Index);
	void Rotate();
	void Cancel();
	void UpdateCursor(bool bConfirm = false);
	void Demolish();
	ARTSConstructionSite* PlaceAt(int32 Index, FVector Point, int32 Turns);
	FText GetStatus() const
	{
		return Status;
	}

private:
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Build")
	TArray<TSubclassOf<ARTSConstructionSite>> Catalog;
	friend class SRTSBattleHUD;
	friend struct FRTSIndustryCheck;
	friend struct FRTSVictoryCheck;
	friend struct FRTSSnapshotCodec;
	TWeakObjectPtr<ARTSConstructionSite> Preview;
	int32 Choice = INDEX_NONE;
	int32 QuarterTurns = 0;
	bool bActive = false;
	FText Status;
	double NextCheck = 0;
	void UpdatePreviewAt(FVector Point);
	ARTSUnit* BuilderFor(FVector Point) const;
	FString Check(const ARTSConstructionSite* Type, ARTSUnit* Worker, FVector& Center, FRotator Rotation) const;
	void EndPlay(const EEndPlayReason::Type Reason) override;
};
