#include "RTSGameMode.h"
#include "RTSPlayerState.h"
#include "RTSUnit.h"

#include "GameFramework/PlayerController.h"
#include "RTSOwnershipComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

ARTSGameMode::ARTSGameMode()
{
	// 默认使用自定义玩家状态类
	PlayerStateClass = ARTSPlayerState::StaticClass();
}

void ARTSGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	UE_LOG(LogTemp, Display, TEXT("RTS Player joined: %s"), *GetNameSafe(NewPlayer));

	// 为新玩家分配身份
	AssignPlayerIdentity(NewPlayer);
}

void ARTSGameMode::AssignPlayerIdentity(APlayerController* NewPlayer)
{
	// 检查玩家控制器
	if (!IsValid(NewPlayer))
	{
		return;
	}

	// 获取该玩家对应的 PlayerState
	ARTSPlayerState* RTSPlayerState = NewPlayer->GetPlayerState<ARTSPlayerState>();

	if (!IsValid(RTSPlayerState))
	{
		UE_LOG(LogTemp, Error, TEXT("RTS PlayerState missing in GameMode!"));

		return;
	}

	// 观战玩家暂时不参与阵营分配
	if (RTSPlayerState->IsOnlyASpectator())
	{
		return;
	}

	// 已分配身份的玩家无需重复初始化
	if (RTSPlayerState->HasValidIdentity())
	{
		return;
	}

	// 分配玩家席位
	const int32 AssignedSlot = NextPlayerSlot;

	// 当前采用每名玩家独立阵营的规则
	const int32 AssignedTeam = AssignedSlot;

	// 初始化玩家身份
	RTSPlayerState->InitializePlayerIdentity(AssignedSlot, AssignedTeam);

	// 分配成功后更新下一个席位
	if (RTSPlayerState->HasValidIdentity())
	{
		++NextPlayerSlot;
		// 分配初始单位和建筑的归属
		AssignInitialOwnership(RTSPlayerState);
	}
}

void ARTSGameMode::AssignInitialOwnership(ARTSPlayerState* PlayerState)
{
	if (!IsValid(PlayerState) || !PlayerState->HasValidIdentity())
	{
		return;
	}

	// 获取当前玩家的席位
	const int32 PlayerSlot = PlayerState->GetPlayerSlot();

	// 统计成功分配的对象数量
	int32 AssignedCount = 0;

	// 遍历当前世界中的 Actor
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;

		if (!IsValid(Actor))
		{
			continue;
		}

		// 查找归属组件
		URTSOwnershipComponent* Ownership = Actor->FindComponentByClass<URTSOwnershipComponent>();

		// 没有归属组件则跳过
		if (!Ownership)
		{
			continue;
		}

		// 检查初始玩家席位
		if (Ownership->GetInitialPlayerSlot() != PlayerSlot)
		{
			continue;
		}

		// 已有有效归属则跳过
		if (Ownership->HasValidPlayer())
		{
			continue;
		}

		// 判断当前对象是否为需要占用人口的单位
		ARTSUnit* Unit = Cast<ARTSUnit>(Actor);

		// 开局单位也需要遵守人口上限
		if (Unit && !PlayerState->HasPopulationSpace(1))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Initial Population: No space for %s"), *Actor->GetName());

			continue;
		}

		// 为该对象分配玩家
		Ownership->AssignToPlayer(PlayerState);

		// 确认归属分配成功
		if (Ownership->IsOwnedByPlayer(PlayerState))
		{
			++AssignedCount;

			// 只有 RTS 单位需要登记人口
			if (Unit)
			{
				if (!PlayerState->RegisterPopulationUnit(Unit))
				{
					UE_LOG(LogTemp, Warning,
					       TEXT("RTS Initial Population: "
					            "Registration failed for %s"),
					       *Unit->GetName());
				}
			}
		}
	}

	UE_LOG(LogTemp, Display, TEXT("RTS Initial Ownership: Slot=%d, Assigned=%d"), PlayerSlot, AssignedCount);
}