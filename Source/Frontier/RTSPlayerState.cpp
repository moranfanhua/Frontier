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

// ==================== 阵营系统 ====================

int32 ARTSPlayerState::GetTeamID() const
{
	return TeamID;
}