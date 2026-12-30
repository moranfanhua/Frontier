#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSRelic.generated.h"

class ARTSPlayerState;

struct FRTSRelicOccupants
{
	int32 Soldiers = 0;
	int32 Enemies = 0;
};

// 遗迹是可穿行的地标。地面指令和占领判定互不干扰。
UCLASS()
class FRONTIER_API ARTSRelic : public AActor
{
	GENERATED_BODY()

public:
	ARTSRelic();

	float GetRadius() const
	{
		return CaptureRadius;
	}
	bool ContainsPoint(const FVector& Point) const;
	FRTSRelicOccupants CountOccupants(const ARTSPlayerState* Player) const;
	virtual void BeginPlay() override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Relic", meta = (ClampMin = "100", Units = "cm"))
	float CaptureRadius = 380.f;
};
