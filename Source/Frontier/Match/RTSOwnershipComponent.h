#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSOwnershipComponent.generated.h"

class ARTSPlayerState;

UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class FRONTIER_API URTSOwnershipComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URTSOwnershipComponent();

	// 设置所属玩家
	void AssignToPlayer(ARTSPlayerState* NewPlayerState);

	// 获取初始玩家席位
	int32 GetInitialPlayerSlot() const;

	// 获取所属玩家状态
	ARTSPlayerState* GetOwningPlayerState() const;

	// 判断是否已经拥有有效的所属玩家
	bool HasValidPlayer() const;

	// 判断是否属于指定玩家
	bool IsOwnedByPlayer(const ARTSPlayerState* PlayerState) const;

	// 获取所属阵营
	int32 GetTeamID() const;

	// 判断是否与指定玩家属于同一阵营
	bool IsFriendlyTo(const ARTSPlayerState* PlayerState) const;

	// 仅归属有效且阵营不同的对象互为敌对，未分配阵营视为中立。
	static bool AreHostile(const AActor* A, const AActor* B);

private:
	// 编辑器中指定初始所属玩家
	UPROPERTY(EditInstanceOnly, Category = "RTS|Ownership", meta = (ClampMin = "-1"))
	int32 InitialPlayerSlot = INDEX_NONE;

	// 运行时所属玩家
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "RTS|Ownership")
	TWeakObjectPtr<ARTSPlayerState> OwningPlayerState;
};
