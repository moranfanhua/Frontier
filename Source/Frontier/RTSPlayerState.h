#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "RTSPlayerState.generated.h"

// 资源发生变化时触发
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRTSResourcesChanged, int32);

// 人口发生变化时触发
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnRTSPopulationChanged, int32, int32, int32);

UCLASS()
class FRONTIER_API ARTSPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	// ==================== 事件通知 ====================

	// 资源变化事件
	FOnRTSResourcesChanged OnResourcesChanged;

	// 人口变化事件
	FOnRTSPopulationChanged OnPopulationChanged;

	// ==================== 资源系统 ====================

	// 获取当前资源
	int32 GetResources() const;

	// 检查资源是否足够
	bool CanAfford(int32 Cost) const;

	// 增加资源
	void AddResources(int32 Amount);

	// 尝试消耗资源
	bool TrySpendResources(int32 Cost);

	// ==================== 人口系统 ====================

	// 获取已使用人口
	int32 GetCurrentPopulation() const;

	// 获取预留人口
	int32 GetReservedPopulation() const;

	// 获取人口上限
	int32 GetPopulationCap() const;

	// 获取剩余可用人口
	int32 GetAvailablePopulation() const;

	// 检查人口是否足够
	bool HasPopulationSpace(int32 Amount) const;

	// ==================== 玩家与阵营系统 ====================

	// 初始化玩家身份
	void InitializePlayerIdentity(int32 InPlayerSlot, int32 InTeamID);

	// 获取玩家席位
	int32 GetPlayerSlot() const;

	// 获取阵营 ID
	int32 GetTeamID() const;

	// 判断玩家身份是否已经初始化
	bool HasValidIdentity() const;

	// 判断是否属于相同阵营
	bool IsSameTeam(const ARTSPlayerState* Other) const;

protected:
	virtual void BeginPlay() override;

private:
	// ==================== 资源数据 ====================

	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Economy")
	int32 Resources = 120;

	// ==================== 人口数据 ====================

	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Population")
	int32 CurrentPopulation = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Population")
	int32 ReservedPopulation = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Population")
	int32 PopulationCap = 12;

	// ==================== 玩家与阵营数据 ====================

	// 玩家席位
	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Team")
	int32 PlayerSlot = INDEX_NONE;

	// 阵营编号
	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Team")
	int32 TeamID = INDEX_NONE;
};