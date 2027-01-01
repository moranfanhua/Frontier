#include "RTSPopulationGrowthComponent.h"
#include "RTSPlayerState.h"
#include "RTSResearchComponent.h"
#include "RTSGameMode.h"
#include "Buildings/RTSFoundation.h"
#include "Engine/World.h"

URTSPopulationGrowthComponent::URTSPopulationGrowthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSPopulationGrowthComponent::Start(ARTSFoundation* Home)
{
	if (bStarted || !IsValid(Home) || GetNetMode() == NM_Client || !GetOwner()->HasAuthority())
		return;
	bStarted = true;
	Base = Home;
	SetFoodTicks(int64(InitialFood) * 60);
	GetWorld()->GetTimerManager().SetTimer(Clock, this, &URTSPopulationGrowthComponent::AdvanceSecond, 1.f, true);
}

void URTSPopulationGrowthComponent::Stop()
{
	if (GetWorld())
		GetWorld()->GetTimerManager().ClearTimer(Clock);
	Base.Reset();
}

void URTSPopulationGrowthComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Stop();
	Super::EndPlay(Reason);
}

void URTSPopulationGrowthComponent::SetFoodTicks(int64 Value)
{
	const int64 Next = FMath::Clamp<int64>(Value, 0, int64(FoodCap) * 60);
	if (Next == FoodTicks)
		return;
	FoodTicks = Next;
	if (Next > 0)
		HungerSeconds = 0;
	OnFoodChanged.Broadcast();
}

void URTSPopulationGrowthComponent::AddFood(int32 Amount)
{
	if (Amount > 0 && Base.IsValid() && GetNetMode() != NM_Client && GetOwner()->HasAuthority())
		SetFoodTicks(FoodTicks + int64(Amount) * 60);
}

// 归一化 Logistic 导数。半容量时最快，两端为零。
double URTSPopulationGrowthComponent::PopulationFactor(int32 People, int32 Capacity)
{
	if (People <= 0 || Capacity <= 0 || People >= Capacity)
		return 0;
	const double X = double(People) / Capacity;
	return 4 * X * (1 - X);
}

double URTSPopulationGrowthComponent::GetRate() const
{
	const auto* P = GetOwner<ARTSPlayerState>();
	if (!P || !Base.IsValid() || FoodTicks < int64(RequiredFood()) * 60)
		return 0;
	const double Food = GetFood();
	const double Factor = Food >= 150 ? 1.5 : Food >= 100 ? 1.25 : Food >= 50 ? 1.0 : 0.75;
	return PopulationFactor(P->GetTotalPopulation(), P->GetPopulationCap()) * Factor / PeakSeconds *
	       (P->GetResearch()->Has(ERTSTech::Medicine) ? 1.2 : 1.) *
	       (P->GetResearch()->Has(ERTSTech::Cloning) ? 1.35 : 1.);
}

void URTSPopulationGrowthComponent::AdvanceSecond()
{
	auto* P = GetOwner<ARTSPlayerState>();
	auto* Mode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
	if (Mode && Mode->GetBattleResult() == ERTSBattleResult::Victory)
		return;
	if (!P || !Base.IsValid() || !Mode || Mode->GetBattleResult() != ERTSBattleResult::InProgress)
	{
		Stop();
		return;
	}
	const int32 People = P->GetTotalPopulation();
	bWaitingForExit = false;
	if (People <= 0)
	{
		Progress = 0;
		HungerSeconds = 0;
		return;
	}
	SetFoodTicks(FoodTicks - People);
	if (FoodTicks == 0)
	{
		++HungerSeconds;
		if (HungerSeconds >= 120 && (HungerSeconds - 120) % 30 == 0)
			P->ApplyFamineLoss();
		return;
	}
	const double Rate = GetRate();
	if (Rate <= 0)
		return;
	Progress = FMath::Min(1., Progress + Rate);
	if (Progress < 1. - 1.e-9)
		return;
	// 消除分数累加产生的尾差，等待期间对外始终报告 100%。
	Progress = 1.;
	// 满进度后每秒重试，成功交付一次才扣一次食物。
	if (!Base->AddCivilian(P))
	{
		bWaitingForExit = true;
		return;
	}
	Progress = 0;
	SetFoodTicks(FoodTicks - int64(RequiredFood()) * 60);
}

int32 URTSPopulationGrowthComponent::RequiredFood() const
{
	if (GetOwner<ARTSPlayerState>()->GetResearch()->Has(ERTSTech::Diet))
		return FMath::Max(1, BirthCost - 10);
	return GetOwner<ARTSPlayerState>()->GetResearch()->Has(ERTSTech::Nutrition) ? FMath::Max(1, BirthCost - 4)
	                                                                            : BirthCost;
}
