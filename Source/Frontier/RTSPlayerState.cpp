#include "RTSPlayerState.h"
#include "RTSUnit.h"
#include "RTSOwnershipComponent.h"
#include "RTSFoundation.h"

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

bool ARTSPlayerState::TryReservePopulation(ARTSFoundation* Foundation)
{
	// 只允许权威端修改人口
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return false;
	}

	// 检查基地是否有效
	if (!IsValid(Foundation))
	{
		return false;
	}

	// 获取基地归属
	const URTSOwnershipComponent* Ownership = Foundation->FindComponentByClass<URTSOwnershipComponent>();

	// 只能为自己的基地预留人口
	if (!Ownership || !Ownership->IsOwnedByPlayer(this))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Population: Invalid foundation ownership"));

		return false;
	}

	const FObjectKey FoundationKey(Foundation);

	// 防止同一个基地重复预留
	if (PopulationReservations.Contains(FoundationKey))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Population: Already reserved"));

		return false;
	}

	// 检查剩余人口
	if (!HasPopulationSpace(1))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Population: Population cap reached"));

		return false;
	}

	// 添加预留记录
	PopulationReservations.Add(FoundationKey);

	UE_LOG(LogTemp, Display, TEXT("RTS Population Reserved: %s"), *Foundation->GetName());

	RefreshPopulation();

	return true;
}

void ARTSPlayerState::ReleasePopulationReservation(ARTSFoundation* Foundation)
{
	// 只允许权威端修改人口
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	if (!Foundation)
	{
		return;
	}

	const FObjectKey FoundationKey(Foundation);

	// 尝试移除预留记录
	const int32 RemovedCount = PopulationReservations.Remove(FoundationKey);

	// 没有对应的预留记录
	if (RemovedCount == 0)
	{
		return;
	}

	UE_LOG(LogTemp, Display, TEXT("RTS Population Reservation Released: %s"), *Foundation->GetName());

	RefreshPopulation();
}

bool ARTSPlayerState::RegisterPopulationUnit(ARTSUnit* Unit, ARTSFoundation* TrainingSource)
{
	// 只允许权威端登记人口
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return false;
	}

	// 检查单位是否有效
	if (!IsValid(Unit))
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

	// 防止重复登记
	if (PopulationUnits.Contains(UnitKey))
	{
		return true;
	}

	// 情况一：基地训练完成的单位
	if (TrainingSource)
	{
		if (!IsValid(TrainingSource))
		{
			return false;
		}

		const FObjectKey FoundationKey(TrainingSource);

		// 必须存在对应的预留记录
		if (!PopulationReservations.Contains(FoundationKey))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Population: Reservation missing"));

			return false;
		}

		// 消耗该基地的预留名额
		PopulationReservations.Remove(FoundationKey);
	}
	// 情况二：开局预放等未预留人口的单位
	else
	{
		if (!HasPopulationSpace(1))
		{
			UE_LOG(LogTemp, Display, TEXT("RTS Population: Population cap reached"));

			return false;
		}
	}

	// 登记正式人口
	PopulationUnits.Add(UnitKey);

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