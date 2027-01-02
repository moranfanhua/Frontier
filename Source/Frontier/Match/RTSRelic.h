#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSRelic.generated.h"

class ARTSPlayerState;

enum class ERTSRelicState : uint8
{
	Vacant,
	Guarded,
	Capturing,
	Contested,
	Receding,
	Captured
};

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
	friend struct FRTSSnapshotCodec;

public:
	ARTSRelic();

	float GetRadius() const
	{
		return CaptureRadius;
	}
	bool ContainsPoint(const FVector& Point) const;
	FRTSRelicOccupants CountOccupants(const ARTSPlayerState* Player) const;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void StartCapture(ARTSPlayerState* Player);
	void StopCapture();
	FSimpleMulticastDelegate OnCaptured;
	bool Controlled = false;
	ERTSRelicState GetCaptureState() const
	{
		return State;
	}
	float GetElapsed() const
	{
		return Elapsed;
	}
	float GetDuration() const
	{
		return Duration;
	}
	float GetFraction() const
	{
		return Elapsed / Duration;
	}

private:
	TWeakObjectPtr<ARTSPlayerState> CapturingPlayer;
	ERTSRelicState State = ERTSRelicState::Vacant;
	float Elapsed = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Relic", meta = (ClampMin = "1", Units = "s"))
	float Duration = 20.f;

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Relic", meta = (ClampMin = "0.01"))
	float DecayRate = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Relic", meta = (ClampMin = "100", Units = "cm"))
	float CaptureRadius = 380.f;
};
