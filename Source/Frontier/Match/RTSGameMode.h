#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RTSGameMode.generated.h"

class ARTSPlayerState;
class ARTSRelic;

UENUM()
enum class ERTSBattleResult : uint8
{
	InProgress,
	Victory,
	Defeat
};

USTRUCT(BlueprintType)
struct FRTSGuardPost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "RTS|Guard")
	FVector Location = FVector(2350.f, -1400.f, 0.f);

	UPROPERTY(EditAnywhere, Category = "RTS|Guard", meta = (ClampMin = "1"))
	int32 MaxHealth = 110;

	UPROPERTY(EditAnywhere, Category = "RTS|Guard", meta = (ClampMin = "1"))
	int32 Damage = 16;

	UPROPERTY(EditAnywhere, Category = "RTS|Guard", meta = (ClampMin = "100"))
	float SightRadius = 600.f;

	UPROPERTY(EditAnywhere, Category = "RTS|Guard", meta = (ClampMin = "100"))
	float LeashRadius = 1050.f;

	// 非零时该守卫在约定时间离开哨位，向玩家基地发动一次进攻。
	UPROPERTY(EditAnywhere, Category = "RTS|Guard", meta = (ClampMin = "0", Units = "s"))
	float AssaultDelay = 0.f;
};

UCLASS()
class FRONTIER_API ARTSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARTSGameMode();
	virtual void StartPlay() override;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Population", meta = (ClampMin = "0"))
	int32 InitialCivilians = 4;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Food")
	TArray<FVector> PlanterSites = {FVector(100, -650, 0), FVector(100, 650, 0)};

	// 仅在 RTSTestMap 中按此配置生成守卫，无需修改关卡资产。
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Guard")
	TArray<FRTSGuardPost> GuardPosts;

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Relic")
	FVector RelicLocation = FVector(3320.f, -2560.f, 0.f);

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Relic")
	TSubclassOf<ARTSRelic> RelicClass;

	ARTSRelic* GetRelic() const;
	bool IsBaseUnderAttack() const;
	ERTSBattleResult GetBattleResult() const
	{
		return BattleResult;
	}

	// 玩家成功加入游戏后调用
	virtual void PostLogin(APlayerController* NewPlayer) override;

private:
	ERTSBattleResult BattleResult = ERTSBattleResult::InProgress;
	void FinishBattle(ERTSBattleResult Result);
	void OnRelicCaptured();
	UFUNCTION()
	void OnBaseDestroyed(AActor* Destroyed);
	TWeakObjectPtr<class ARTSFoundation> HomeBase;
	TArray<TWeakObjectPtr<class URTSGuardComponent>> Raiders;

	TWeakObjectPtr<ARTSRelic> Relic;
	void SetupRelic();

	// 下一个可分配的玩家席位
	int32 NextPlayerSlot = 0;

	// 为新玩家分配身份
	void AssignPlayerIdentity(APlayerController* NewPlayer);

	// 分配地图中预先放置的单位和建筑
	void AssignInitialOwnership(ARTSPlayerState* PlayerState);
};
