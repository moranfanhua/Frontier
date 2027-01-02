#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Buildings/RTSBuildingModel.h"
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
};

UCLASS()
class FRONTIER_API ARTSGameMode : public AGameModeBase
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSGameMode();

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Visual")
	TMap<TSubclassOf<AActor>, FRTSBuildingModel> BuildingModels;

	UPROPERTY(VisibleAnywhere, Category = "Threat")
	TObjectPtr<class URTSThreatDirector> Director;
	virtual void StartPlay() override;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class URTSVictory> Victory;
	void ContinueGame();
	friend class URTSVictory;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Population", meta = (ClampMin = "0"))
	int32 InitialCivilians = 4;

	TWeakObjectPtr<class ARTSWorldMap> WorldMap;
	// 关卡可直接摆放晶矿，缺省位置由各地图使用的模式配置。
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Map")
	TArray<FVector> CrystalLocations = {FVector(1800, -1300, 0), FVector(3650, -2970, 0)};

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Guard")
	TArray<FRTSGuardPost> GuardPosts;

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Relic")
	FVector RelicLocation = FVector(4500.f, -3400.f, 0.f);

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

	TWeakObjectPtr<ARTSRelic> Relic;
	void SetupRelic();
	void StartColony();
	void RecoverWorld(const TCHAR* Reason);
	bool NavigationReady() const;
	double StartupTime = 0;

	// 下一个可分配的玩家席位
	int32 NextPlayerSlot = 0;

	// 为新玩家分配身份
	void AssignPlayerIdentity(APlayerController* NewPlayer);

	// 分配地图中预先放置的单位和建筑
	void AssignInitialOwnership(ARTSPlayerState* PlayerState);
};
