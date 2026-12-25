#include "RTSPlayerState.h"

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