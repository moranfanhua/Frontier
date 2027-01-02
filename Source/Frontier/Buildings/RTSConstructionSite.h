#pragma once
#include "CoreMinimal.h"
#include "ResourceNode.h"
#include "Match/RTSEconomy.h"
#include "Match/RTSResearchComponent.h"
#include "Player/RTSSelectable.h"
#include "TimerManager.h"
#include "RTSConstructionSite.generated.h"

class ARTSUnit;
class URTSIncomeComponent;
class URTSHealthComponent;
class URTSOwnershipComponent;

UCLASS(Abstract)
class FRONTIER_API ARTSConstructionSite : public AResourceNode, public IRTSSelectable
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	friend struct FRTSIndustryCheck;
	friend struct FRTSArmyCheck;
	friend struct FRTSVictoryCheck;
	ARTSConstructionSite();
	ERTSProcess Process = ERTSProcess::None;
	int Watts = 0;
	bool Automated = false;
	bool CanUpgrade(const URTSResearchComponent* R) const
	{
		return UpgradeTech != ERTSTech::None && R->Has(UpgradeTech) &&
		       (!IsUpgraded() || (Process == ERTSProcess::Workshop && !Automated && R->Has(ERTSTech::Automation)));
	}
	FRTSBundle Materials;
	FRTSBundle Bill(int Ore) const
	{
		auto Result = Materials;
		Result.Ore = Ore;
		return Result;
	}
	FRTSBundle Quote(const URTSResearchComponent* R) const
	{
		return Bill(Price(R));
	}
	FRTSBundle UpgradeBill(const URTSResearchComponent* R) const
	{
		if (Process == ERTSProcess::Workshop && IsUpgraded())
			return FRTSBundle(40, 0, 4, 0, 0, 3, 3);
		if (UpgradeTech == ERTSTech::Calibration)
			return FRTSBundle(UpgradeCost(R), 3, 2);
		return FRTSBundle(UpgradeCost(R), 1, UpgradeTech == ERTSTech::Targeting ? 1 : 0);
	}
	ERTSTech Unlock = ERTSTech::None;
	ERTSTech UpgradeTech = ERTSTech::None;
	bool IsUpgraded() const
	{
		return bUpgraded;
	}
	static int32 UpgradeCost(const URTSResearchComponent* R)
	{
		return R->Has(ERTSTech::Recycling) ? 20 : 30;
	}
	int32 Price(const URTSResearchComponent* R) const
	{
		return FMath::Max(1, BuildCost - (R->Has(ERTSTech::Prefab) ? 5 : 0) - (R->Has(ERTSTech::Industry) ? 8 : 0));
	}
	bool Upgrade(ARTSPlayerState* Account);
	bool Plan(ARTSPlayerState* Account);
	bool BelongsTo(const ARTSPlayerState* Account) const;
	bool IsBuilt() const override
	{
		return bComplete;
	}
	bool IsPaid() const
	{
		return bPaid;
	}
	int32 GetHousing() const
	{
		return Housing;
	}
	float Fraction() const
	{
		return FMath::Clamp(Elapsed / BuildSeconds, 0.f, 1.f);
	}
	FVector HalfSize() const
	{
		return FVector(Size.X * .5, Size.Y * .5, 85);
	}
	const FString& Label() const
	{
		return NameText;
	}
	virtual void SetRTSSelected(bool Selected) override;
	void SetPreview(bool Allowed, bool Affordable);
	void BeginWork(URTSBuilderComponent* Builder);
	void DetachWorker(const URTSBuilderComponent* Builder);
	bool InReach(FVector Feet) const;
	static bool FindStand(ARTSUnit* Unit, FVector Center, FRotator Rotation, FVector Half, FVector& Out);
	URTSIncomeComponent* GetProduction() const
	{
		return Income;
	}

protected:
	virtual void Completed(ARTSPlayerState* Account);
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type Reason) override;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Build")
	FVector2D Size = FVector2D(160, 160);
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Build", meta = (ClampMin = "0"))
	int32 Housing = 0;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Build")
	FString NameText;
	void Part(FName Id, FVector Position, FVector Dimensions, FLinearColor Color);
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<URTSHealthComponent> Health;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<URTSOwnershipComponent> Ownership;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<URTSIncomeComponent> Income;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Marker;
	UPROPERTY()
	TObjectPtr<class UBoxComponent> Blocker;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	TArray<FLinearColor> Palette;
	TWeakObjectPtr<URTSBuilderComponent> Worker;
	FTimerHandle WorkTimer;
	float Elapsed = 0;
	double NextClear = 0;
	bool bPaid = false;
	bool bComplete = false;
	bool bUpgraded = false;
	void Work();
	void Paint();
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> FinishedModel;
	void Killed();
	bool ClearFootprint();
};
