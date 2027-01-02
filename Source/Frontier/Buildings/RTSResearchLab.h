#pragma once
#include "CoreMinimal.h"
#include "RTSPlanter.h"
#include "Match/RTSResearchComponent.h"
#include "RTSResearchLab.generated.h"

UCLASS(Abstract)
class FRONTIER_API ARTSWorkplace : public ARTSConstructionSite
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	int Seats() const
	{
		return Process == ERTSProcess::Workshop ? (Automated ? 0 : 1) : (IsUpgraded() ? 4 : 3);
	}
	bool Assign(ARTSUnit* Person, ARTSPlayerState* Account);
	bool Contains(ARTSUnit* Person) const;
	int32 Staff() const;
	int32 Incoming() const
	{
		return Arrivals.Num();
	}
	void Release(ARTSUnit* Person);
	void Withdraw();

protected:
	void Completed(ARTSPlayerState* Account) override;
	void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend struct FRTSVictoryCheck;
	TArray<TWeakObjectPtr<ARTSUnit>> People;
	TMap<TWeakObjectPtr<ARTSUnit>, double> Arrivals;
	FTimerHandle Doors;
	void Admit();
	void CancelArrival(ARTSUnit* Person);
};

UCLASS()
class FRONTIER_API ARTSResearchLab : public ARTSWorkplace
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSResearchLab();
};
UCLASS()
class FRONTIER_API ARTSGreenhouse : public ARTSPlanter
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSGreenhouse();
};

UCLASS()
class FRONTIER_API ARTSGranary : public ARTSConstructionSite
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSGranary();
	int CapacityBonus = 0;

protected:
	void Completed(ARTSPlayerState* Account) override;
	void EndPlay(const EEndPlayReason::Type Reason) override;
};

UCLASS()
class FRONTIER_API ARTSTower : public ARTSConstructionSite
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSTower();

protected:
	void Completed(ARTSPlayerState* Account) override;

private:
	FTimerHandle FireTimer;
	void Fire();
};
