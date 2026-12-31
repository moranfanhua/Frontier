#include "RTSPlayerState.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSHealthComponent.h"
#include "RTSOwnershipComponent.h"
#include "Buildings/RTSFoundation.h"

void ARTSPlayerState::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
	}

	UE_LOG(LogTemp, Display, TEXT("RTS PlayerState initialized: %s"), *GetName());

	UE_LOG(LogTemp, Display, TEXT("RTS Resources: %d"), Resources);

	UE_LOG(LogTemp, Display, TEXT("RTS Population: %d / %d, Reserved: %d"), CurrentPopulation, PopulationCap,
	       ReservedPopulation);

	UE_LOG(LogTemp, Display, TEXT("RTS Team ID: %d"), TeamID);
}

// ==================== 资源系统 ====================

int32 ARTSPlayerState::GetResources() const
{
	return Resources;
}

bool ARTSPlayerState::CanAfford(int32 Cost) const
{
	return Cost > 0 && Resources >= Cost;
}

void ARTSPlayerState::AddResources(int32 Amount)
{
	// 只有权威端能够修改资源
	if (!HasAuthority())
	{
		return;
	}

	// 拒绝非法数量
	if (Amount <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Invalid resource amount: %d"), Amount);

		return;
	}

	// 防止整数溢出
	if (Amount > MAX_int32 - Resources)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Resource overflow!"));

		return;
	}

	// 增加资源
	Resources += Amount;

	UE_LOG(LogTemp, Display, TEXT("RTS Resources +%d, Total: %d"), Amount, Resources);

	// 通知所有资源变化监听者
	OnResourcesChanged.Broadcast(Resources);
}

bool ARTSPlayerState::TrySpendResources(int32 Cost)
{
	// 只有权威端能够扣除资源
	if (!HasAuthority())
	{
		return false;
	}

	// 检查资源是否足够
	if (!CanAfford(Cost))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spend Failed: Resources=%d, Cost=%d"), Resources, Cost);

		return false;
	}

	// 扣除资源
	Resources -= Cost;

	UE_LOG(LogTemp, Display, TEXT("RTS Resources -%d, Total: %d"), Cost, Resources);

	// 通知所有资源变化监听者
	OnResourcesChanged.Broadcast(Resources);

	return true;
}

// ==================== 人口系统 ====================

int32 ARTSPlayerState::GetCurrentPopulation() const
{
	return CurrentPopulation;
}

int32 ARTSPlayerState::GetReservedPopulation() const
{
	return ReservedPopulation;
}

int32 ARTSPlayerState::GetPopulationCap() const
{
	return PopulationCap;
}

int32 ARTSPlayerState::GetAvailablePopulation() const
{
	return FMath::Max(0, PopulationCap - CurrentPopulation - ReservedPopulation);
}

bool ARTSPlayerState::HasPopulationSpace(int32 Amount) const
{
	return Amount > 0 && GetAvailablePopulation() >= Amount;
}

void ARTSPlayerState::RefreshPopulation()
{
	// 更新实际人口
	CurrentPopulation = PopulationUnits.Num();

	// 更新预留人口
	ReservedPopulation = PopulationReservations.Num();

	// 检查人口数据是否合法
	ensureMsgf(CurrentPopulation + ReservedPopulation <= PopulationCap, TEXT("RTS Population overflow!"));

	UE_LOG(LogTemp, Display,
	       TEXT("RTS Population Updated: "
	            "Player=%s, Current=%d, Reserved=%d, Cap=%d"),
	       *GetName(), CurrentPopulation, ReservedPopulation, PopulationCap);

	// 通知 UI 更新人口
	OnPopulationChanged.Broadcast(CurrentPopulation, ReservedPopulation, PopulationCap);
}

bool ARTSPlayerState::TryReservePopulation(ARTSFoundation* Foundation, const FGuid& OrderId)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || !IsValid(Foundation) || !OrderId.IsValid())
	{
		return false;
	}

	const auto* Ownership = Foundation->FindComponentByClass<URTSOwnershipComponent>();
	if (!Ownership || !Ownership->IsOwnedByPlayer(this) || PopulationReservations.Contains(OrderId))
	{
		return false;
	}

	if (!HasPopulationSpace(1))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Queue: Population cap reached"));
		return false;
	}

	PopulationReservations.Add(OrderId, FObjectKey(Foundation));
	RefreshPopulation();
	return true;
}

bool ARTSPlayerState::ReleasePopulationReservation(ARTSFoundation* Foundation, const FGuid& OrderId)
{
	// EndPlay 期间基地可能已在销毁中，仍需用它的对象键清账。
	if (GetNetMode() == NM_Client || !HasAuthority() || !Foundation)
	{
		return false;
	}

	const FObjectKey* SourceKey = PopulationReservations.Find(OrderId);
	if (!SourceKey || *SourceKey != FObjectKey(Foundation))
	{
		return false;
	}

	PopulationReservations.Remove(OrderId);
	RefreshPopulation();
	return true;
}

bool ARTSPlayerState::RegisterPopulationUnit(ARTSUnit* Unit, ARTSFoundation* TrainingSource, FGuid OrderId)
{
	// 只允许权威端登记人口
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return false;
	}

	// 检查单位是否有效
	if (!IsValid(Unit) || Unit->IsDead())
	{
		return false;
	}

	// 获取单位归属组件
	const URTSOwnershipComponent* Ownership = Unit->FindComponentByClass<URTSOwnershipComponent>();

	// 检查单位是否属于当前玩家
	if (!Ownership || !Ownership->IsOwnedByPlayer(this))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Population: Invalid ownership"));

		return false;
	}

	const FObjectKey UnitKey(Unit);

	if (PopulationUnits.Contains(UnitKey))
	{
		// 不能让已有单位核销另一张订单
		return TrainingSource == nullptr && !OrderId.IsValid();
	}

	if (TrainingSource || OrderId.IsValid())
	{
		const FObjectKey* SourceKey = PopulationReservations.Find(OrderId);
		if (!IsValid(TrainingSource) || !SourceKey || *SourceKey != FObjectKey(TrainingSource))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Queue: Reservation mismatch"));
			return false;
		}

		// 先移除预留，增加已用后只广播一次
		PopulationReservations.Remove(OrderId);
	}
	else if (!HasPopulationSpace(1))
	{
		return false;
	}

	// 登记正式人口
	PopulationUnits.Add(UnitKey);

	// 生命归零时立即归还人口，直接 Destroy 时仍由 OnEndPlay 兜底。
	Unit->GetHealthComponent()->OnDeath.AddUObject(this, &ARTSPlayerState::UnregisterPopulationUnit, Unit);

	// 监听单位离开游戏世界
	Unit->OnEndPlay.AddUniqueDynamic(this, &ARTSPlayerState::HandlePopulationUnitEndPlay);

	UE_LOG(LogTemp, Display, TEXT("RTS Population Registered: %s"), *Unit->GetName());

	// 统一刷新正式人口和预留人口
	RefreshPopulation();

	return true;
}

void ARTSPlayerState::UnregisterPopulationUnit(ARTSUnit* Unit)
{
	// 只允许权威端修改人口
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	if (!Unit)
	{
		return;
	}

	const FObjectKey UnitKey(Unit);

	// 移除已经登记的单位
	const int32 RemovedCount = PopulationUnits.Remove(UnitKey);

	// 未登记过的单位无需处理
	if (RemovedCount == 0)
	{
		return;
	}

	// 解除生命周期监听
	Unit->OnEndPlay.RemoveDynamic(this, &ARTSPlayerState::HandlePopulationUnitEndPlay);
	Unit->GetHealthComponent()->OnDeath.RemoveAll(this);

	UE_LOG(LogTemp, Display, TEXT("RTS Population Unregistered: %s"), *Unit->GetName());

	// 刷新人口数据
	RefreshPopulation();
}

void ARTSPlayerState::HandlePopulationUnitEndPlay(AActor* EndedActor, EEndPlayReason::Type EndPlayReason)
{
	// 将退出游戏世界的 Actor 转换为 RTS 单位
	ARTSUnit* Unit = Cast<ARTSUnit>(EndedActor);

	if (!Unit)
	{
		return;
	}

	// 注销该单位占用的人口
	UnregisterPopulationUnit(Unit);
}

// ==================== 玩家与阵营系统 ====================

void ARTSPlayerState::InitializePlayerIdentity(int32 InPlayerSlot, int32 InTeamID)
{
	// 只有权威端可以初始化身份
	if (!HasAuthority())
	{
		return;
	}

	// 拒绝非法编号
	if (InPlayerSlot < 0 || InTeamID < 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Invalid player identity!"));

		return;
	}

	// 防止重复初始化
	if (HasValidIdentity())
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Player identity already initialized!"));

		return;
	}

	// 保存身份信息
	PlayerSlot = InPlayerSlot;
	TeamID = InTeamID;

	UE_LOG(LogTemp, Display, TEXT("RTS Identity Assigned: %s, Slot=%d, Team=%d"), *GetName(), PlayerSlot, TeamID);
}

int32 ARTSPlayerState::GetPlayerSlot() const
{
	return PlayerSlot;
}

int32 ARTSPlayerState::GetTeamID() const
{
	return TeamID;
}

bool ARTSPlayerState::HasValidIdentity() const
{
	return PlayerSlot >= 0 && TeamID >= 0;
}

bool ARTSPlayerState::IsSameTeam(const ARTSPlayerState* Other) const
{
	// 检查对方是否有效
	if (!IsValid(Other))
	{
		return false;
	}

	// 双方都必须已经初始化阵营
	if (!HasValidIdentity() || !Other->HasValidIdentity())
	{
		return false;
	}

	// 比较双方阵营
	return TeamID == Other->GetTeamID();
}
