#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "UObject/ObjectKey.h"
#include "RTSEconomy.h"
#include "RTSPlayerState.generated.h"

class URTSResearchComponent;
class URTSPopulationGrowthComponent;
class ARTSConstructionSite;
class ARTSUnit;
class ARTSFoundation;

// 资源发生变化时触发
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRTSResourcesChanged, int32);

// 建造反馈事件
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRTSBuildFeedback, const FText&);

// 人口发生变化时触发
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnRTSPopulationChanged, int32, int32, int32);

struct FRTSPopulationReservation
{
	FObjectKey Source;
	TArray<TWeakObjectPtr<ARTSUnit>> People;
};

UCLASS()
class FRONTIER_API ARTSPlayerState : public APlayerState
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSPlayerState();
	URTSResearchComponent* GetResearch() const
	{
		return Research;
	}
	int32 AvailableCivilians() const;
	void RefreshStaff()
	{
		RefreshPopulation();
	}
	void ExpandHouse(ARTSConstructionSite* Site);
	URTSPopulationGrowthComponent* GetGrowth() const
	{
		return Growth;
	}
	bool ApplyFamineLoss();
	// ==================== 事件通知 ====================

	// 资源变化事件
	FOnRTSResourcesChanged OnResourcesChanged;

	// 人口变化事件
	FOnRTSPopulationChanged OnPopulationChanged;

	// 建造反馈事件
	FOnRTSBuildFeedback OnBuildFeedback;

	// ==================== 资源系统 ====================

	// 获取当前资源
	const URTSEconomyRules* EconomyRules() const
	{
		return Economy ? Economy.Get() : GetDefault<URTSEconomyRules>();
	}
	const FRTSBundle& Inventory() const
	{
		return Stock;
	}
	FRTSBundle Capacity() const;
	FRTSBundle Reserved() const;
	int ProjectLoad = 0;
	int ArmySize() const
	{
		return MilitaryCount;
	}
	int ArmyLimit() const;
	int VehicleLoad() const
	{
		return MobileWatts;
	}
	FRTSPower Grid() const;
	FRTSBundle Missing(const FRTSBundle& Bill) const;
	bool CanPay(const FRTSBundle& Bill) const;
	bool CanProduce(const FRTSBundle& Input, const FRTSBundle& Output) const;
	bool Exchange(const FRTSBundle& Input, const FRTSBundle& Output);
	bool Spend(const FRTSBundle& Bill);
	void Refund(const FRTSBundle& Bill);
	TSet<TWeakObjectPtr<class AExtractor>> Drives;
	void RegisterFacility(ARTSConstructionSite* Site);
	bool Discovered(int i) const
	{
		return VisibleMaterials.Contains(i) || Stock.At(i) > 0;
	}
	bool HasIndustry() const
	{
		return !Facilities.IsEmpty();
	}

	int32 GetResources() const;
	int32 GetReservedResources() const;
	int32 GetSpendable() const
	{
		return Stock.Ore - GetReservedResources();
	}
	bool ReserveConstruction(ARTSConstructionSite* Site);
	bool CommitConstruction(ARTSConstructionSite* Site);
	void RemoveConstruction(ARTSConstructionSite* Site);
	void RegisterHousing(ARTSConstructionSite* Site);

	// 检查资源是否足够
	bool CanAfford(int32 Cost) const;

	// 增加资源
	void AddResources(int32 Amount);

	// 尝试消耗资源
	bool TrySpendResources(int32 Cost);

	// ==================== 人口系统 ====================

	// 获取在役人口
	int32 GetCurrentPopulation() const;
	int32 GetCivilianPopulation() const
	{
		return Civilians.Num();
	}
	int32 GetTotalPopulation() const
	{
		return CurrentPopulation + ReservedPopulation + Civilians.Num();
	}
	int32 GetServiceCost(ARTSUnit* Unit) const;
	bool ReplaceWithCivilians(ARTSUnit* Unit, const TArray<ARTSUnit*>& People);

	// 获取预留人口
	int32 GetReservedPopulation() const;

	// 获取人口上限
	int32 GetPopulationCap() const;

	// 获取剩余居住空间
	int32 GetAvailablePopulation() const;

	// 检查人口是否足够
	bool HasPopulationSpace(int32 Amount) const;

	// 订单锁定具体平民，零人订单也保留来源
	bool TryReservePopulation(AActor* Foundation, const FGuid& OrderId, int32 Cost);
	bool ReleasePopulationReservation(AActor* Foundation, const FGuid& OrderId);

	// 预放单位沿用单参数调用。训练单位必须同时提供基地和订单号。
	bool RegisterPopulationUnit(ARTSUnit* Unit, AActor* TrainingSource = nullptr, FGuid OrderId = FGuid());

	// 注销一个已登记的单位
	void UnregisterPopulationUnit(ARTSUnit* Unit);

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
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<URTSResearchComponent> Research;
	UPROPERTY(VisibleAnywhere, Category = "RTS|Economy")
	TObjectPtr<URTSPopulationGrowthComponent> Growth;
	// ==================== 资源数据 ====================

	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Economy")
	FRTSBundle Stock;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Economy")
	TObjectPtr<URTSEconomyRules> Economy;
	TSet<int> VisibleMaterials;
	TSet<TWeakObjectPtr<ARTSConstructionSite>> Facilities;
	TMap<FObjectKey, FRTSBundle> ConstructionFunds;
	TMap<FObjectKey, int32> Houses;

	// ==================== 人口数据 ====================

	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Population")
	int32 CurrentPopulation = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Population")
	int32 ReservedPopulation = 0;

	UPROPERTY(EditDefaultsOnly, Category = "RTS|Population", meta = (ClampMin = "0"))
	int32 PopulationCap = 12;

	// 当前已经登记人口的单位集合
	TMap<FObjectKey, int32> PopulationUnits;
	TArray<TWeakObjectPtr<ARTSUnit>> Civilians;
	void TrackUnit(ARTSUnit* Unit);

	// 订单号 → 下单基地。允许同一基地同时持有多个名额。
	TMap<FGuid, FRTSPopulationReservation> PopulationReservations;

	// 单位退出游戏世界时的回调
	UFUNCTION()
	void HandlePopulationUnitEndPlay(AActor* EndedActor, EEndPlayReason::Type EndPlayReason);

	// 刷新并广播人口数据
	void RefreshPopulation();

	// ==================== 玩家与阵营数据 ====================

	// 玩家席位
	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Team")
	int32 PlayerSlot = INDEX_NONE;

	// 阵营编号
	UPROPERTY(VisibleInstanceOnly, Category = "RTS|Team")
	int32 TeamID = INDEX_NONE;

private:
	int MilitaryCount = 0, MobileWatts = 0;
};