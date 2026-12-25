#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RTSGameMode.generated.h"

class ARTSPlayerState;

UCLASS()
class FRONTIER_API ARTSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARTSGameMode();

	// 玩家成功加入游戏后调用
	virtual void PostLogin(APlayerController* NewPlayer) override;

private:
	// 下一个可分配的玩家席位
	int32 NextPlayerSlot = 0;

	// 为新玩家分配身份
	void AssignPlayerIdentity(APlayerController* NewPlayer);

	// 分配地图中预先放置的单位和建筑
	void AssignInitialOwnership(ARTSPlayerState* PlayerState);
};