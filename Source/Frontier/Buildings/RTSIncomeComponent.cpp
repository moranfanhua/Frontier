#include "RTSIncomeComponent.h"
#include "Extractor.h"
#include "RTSResearchLab.h"
#include "RTSFoundation.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

URTSIncomeComponent::URTSIncomeComponent()
{
	// 收入系统通过定时器运行
	PrimaryComponentTick.bCanEverTick = false;
}

bool URTSIncomeComponent::CanRunIncome() const
{
	const AActor* Owner = GetOwner();

	return HasBegunPlay() && GetWorld() && IsValid(Owner) && !Owner->IsActorBeingDestroyed() &&
	       GetNetMode() != NM_Client && Owner->HasAuthority();
}

bool URTSIncomeComponent::StartIncome(int32 Amount, float Interval, ERTSIncomeType Type)
{
	if (!CanRunIncome())
	{
		return false;
	}

	// 检查生产参数
	if (Amount <= 0 || !FMath::IsFinite(Interval) || Interval < 0.1f)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Income: invalid settings on %s"), *GetNameSafe(GetOwner()));

		return false;
	}

	// 创建定时器委托
	Progress = 0;
	Cycles = 60.f / Interval;
	BaseAmount = Amount;
	OutputType = Type;
	const FTimerDelegate Callback = FTimerDelegate::CreateUObject(this, &URTSIncomeComponent::GenerateIncome);

	// 启动循环定时器
	GetWorld()->GetTimerManager().SetTimer(
	    IncomeTimerHandle, Callback, Type == ERTSIncomeType::Resources && !IsPoweredMine() ? Interval : .1f, true);

	UE_LOG(LogTemp, Display, TEXT("RTS Income: %s +%d every %.2fs"), *GetNameSafe(GetOwner()), Amount, Interval);

	return IsIncomeActive();
}

void URTSIncomeComponent::StopIncome()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IncomeTimerHandle);
	}
}

bool URTSIncomeComponent::IsIncomeActive() const
{
	UWorld* World = GetWorld();

	return World && World->GetTimerManager().IsTimerActive(IncomeTimerHandle);
}

void URTSIncomeComponent::TogglePaused()
{
	if (!CanRunIncome())
		return;
	auto& Timers = GetWorld()->GetTimerManager();
	if (IsPaused())
		Timers.UnPauseTimer(IncomeTimerHandle);
	else
		Timers.PauseTimer(IncomeTimerHandle);
}
bool URTSIncomeComponent::IsPaused() const
{
	return GetWorld() && GetWorld()->GetTimerManager().IsTimerPaused(IncomeTimerHandle);
}
float URTSIncomeComponent::GetProgress() const
{
	if (OutputType != ERTSIncomeType::Resources || IsPoweredMine())
		return IsTurbine() ? BurnTime / 10 : Progress;
	auto& Timers = GetWorld()->GetTimerManager();
	const float Rate = Timers.GetTimerRate(IncomeTimerHandle);
	return Rate > 0 ? FMath::Clamp(Timers.GetTimerElapsed(IncomeTimerHandle) / Rate, 0.f, 1.f) : 0.f;
}
int32 URTSIncomeComponent::Yield() const
{
	auto* R = URTSResearchComponent::For(GetOwner());
	if (!R)
		return BaseAmount;
	if (OutputType == ERTSIncomeType::Food)
		return BaseAmount + int32(!GetOwner()->IsA<ARTSGreenhouse>() && R->Has(ERTSTech::Nursery)) +
		       int32(R->Has(ERTSTech::Hydro)) +
		       (GetOwner()->IsA<ARTSGreenhouse>() && R->Has(ERTSTech::Biosphere) ? 2 : 0);
	if (GetOwner()->IsA<ARTSFoundation>())
		return BaseAmount + int32(R->Has(ERTSTech::Robotics));
	return (IsCrystal() ? BaseAmount
	                    : BaseAmount + int32(R->Has(ERTSTech::Mining)) + int32(R->Has(ERTSTech::Smelting))) *
	       (IsPoweredMine() ? 2 : 1);
}
ARTSPlayerState* URTSIncomeComponent::Account() const
{
	auto* Info = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();
	return Info && Info->HasValidPlayer() ? Info->GetOwningPlayerState() : nullptr;
}
const FRTSRecipe* URTSIncomeComponent::Recipe() const
{
	auto* P = Account();
	auto* Site = Cast<ARTSConstructionSite>(GetOwner());
	return P && Site ? P->EconomyRules()->Find(Site->Process, RecipeIndex) : nullptr;
}
void URTSIncomeComponent::StartProcess()
{
	if (auto* Row = Recipe())
		StartIncome(1, Row->Seconds, ERTSIncomeType::Industry);
}
bool URTSIncomeComponent::IsPoweredMine() const
{
	auto* Mine = Cast<AExtractor>(GetOwner());
	return Mine && Mine->Electric;
}
bool URTSIncomeComponent::IsCrystal() const
{
	return Cast<ARTSCrystalNode>(GetOwner()->GetOwner()) != nullptr;
}
bool URTSIncomeComponent::IsTurbine() const
{
	auto* Site = Cast<ARTSConstructionSite>(GetOwner());
	return Site && Site->Process == ERTSProcess::Turbine;
}
bool URTSIncomeComponent::CanSwitch() const
{
	auto* P = Account();
	auto* Site = Cast<ARTSConstructionSite>(GetOwner());
	if (!P || !Site || !P->EconomyRules()->Find(Site->Process, 1))
		return false;
	return Site->Process != ERTSProcess::Purifier || P->GetResearch()->Has(ERTSTech::Recovery);
}
FRTSBundle URTSIncomeComponent::Outputs() const
{
	auto* Row = Recipe();
	if (!Row)
		return {};
	auto Out = Row->Output;
	auto* Site = CastChecked<ARTSConstructionSite>(GetOwner());
	if (Site->IsUpgraded() && Site->Process == ERTSProcess::Workshop)
		Out.Parts *= 2;
	return Out;
}
void URTSIncomeComponent::NextRecipe()
{
	if (!CanRunIncome() || OutputType != ERTSIncomeType::Industry || !CanSwitch())
		return;
	bool paused = IsPaused();
	++RecipeIndex;
	if (!Recipe())
		RecipeIndex = 0;
	StartProcess();
	if (paused)
		TogglePaused();
}
FRTSBundle URTSIncomeComponent::Inputs() const
{
	if (auto* Row = Recipe())
		return Row->Input;
	if (IsTurbine())
		return FRTSBundle(0, 0, 0, 0, 0, 0, 0, 2);
	return GetOwner()->IsA<ARTSGreenhouse>()
	           ? FRTSBundle(0, 0, 0, Account() && Account()->GetResearch()->Has(ERTSTech::Irrigation) ? 1 : 2)
	           : FRTSBundle();
}
float URTSIncomeComponent::Speed() const
{
	auto* P = Account();
	if (!P || IsTurbine() || (OutputType == ERTSIncomeType::Resources && !IsPoweredMine()))
		return 1.f;
	float Rate = P->Grid().Factor();
	if (auto* Site = Cast<ARTSConstructionSite>(GetOwner()))
	{
		if (Site->Process == ERTSProcess::Pump && P->GetResearch()->Has(ERTSTech::Sanitation))
			Rate *= 1.25f;
		if (Site->IsUpgraded() && (Site->Process == ERTSProcess::Pump || Site->Process == ERTSProcess::Foundry))
			Rate *= 1.5f;
	}
	return Rate;
}
FString URTSIncomeComponent::Blocked() const
{
	auto* P = Account();
	if (!P)
		return TEXT("未接入");
	if (IsPaused())
		return TEXT("已暂停");
	if (auto* Workplace = Cast<ARTSWorkplace>(GetOwner());
	    Workplace && !Workplace->Automated && Workplace->Staff() == 0)
		return TEXT("缺少平民");
	if (OutputType == ERTSIncomeType::Resources)
	{
		if (auto* Node = Cast<AResourceNode>(GetOwner()->GetOwner()); Node && Node->RemainingOre() == 0)
			return TEXT("矿脉枯竭");
		if (IsCrystal())
			return P->Inventory().Crystal >= P->Capacity().Crystal ? TEXT("晶矿满仓") : TEXT("");
		return P->Inventory().Ore >= P->Capacity().Ore ? TEXT("矿石满仓") : TEXT("");
	}
	if (IsTurbine() && BurnTime > 0)
		return {};
	if (auto lack = P->Missing(Inputs()); !lack.Empty())
		return TEXT("缺 ") + lack.Describe();
	if (IsTurbine())
		return {};
	if (OutputType == ERTSIncomeType::Food)
		return P->GetGrowth()->GetFood() >= P->GetGrowth()->GetFoodCap() ? TEXT("食物满仓") : TEXT("");
	auto* Row = Recipe();
	if (!Row)
		return TEXT("配方不可用");
	return P->CanProduce(Row->Input, Outputs()) ? TEXT("") : TEXT("产物满仓");
}
float URTSIncomeComponent::EffectiveCycles() const
{
	return IsIncomeActive() && Blocked().IsEmpty() ? Cycles * Speed() : 0.f;
}
float URTSIncomeComponent::PerMinute() const
{
	return Yield() * EffectiveCycles();
}
void URTSIncomeComponent::GenerateIncome()
{
	if (!CanRunIncome())
		return;
	auto* P = Account();
	const auto* Mode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
	if (!P || (Mode && Mode->GetBattleResult() != ERTSBattleResult::InProgress) || !Blocked().IsEmpty())
		return;
	if (OutputType == ERTSIncomeType::Resources)
	{
		auto* Node = Cast<AResourceNode>(GetOwner()->GetOwner());
		if (IsPoweredMine())
		{
			Progress += .1 * Cycles * Speed() / 60.;
			if (Progress < 1. - 1.e-6)
				return;
			Progress = FMath::Max(0., Progress - 1.);
		}
		int idx = IsCrystal() ? int(ERTSMaterial::Crystal) : int(ERTSMaterial::Ore);
		int amount = FMath::Min(Yield(), P->Capacity().At(idx) - P->Inventory().At(idx));
		if (Node && Node->RemainingOre() >= 0)
			amount = FMath::Min(amount, Node->RemainingOre());
		FRTSBundle Delivery;
		Delivery.At(idx) = amount;
		if (amount > 0 && P->Exchange({}, Delivery) && IsValid(Node))
			Node->RecordExtraction(amount);
		return;
	}
	if (IsTurbine())
	{
		BurnTime = FMath::Max(0., BurnTime - .1);
		if (BurnTime < 1e-6)
			BurnTime = P->Spend(Inputs()) ? 10. : 0.;
		return;
	}
	// 先计工时，交付时整批结算，暂停和断料不会吞掉原料。
	Progress += .1 * Cycles * Speed() / 60.;
	if (Progress < 1. - 1.e-6)
		return;
	if (OutputType == ERTSIncomeType::Food)
	{
		auto cost = Inputs();
		if (!cost.Empty() && !P->Spend(cost))
			return;
		P->GetGrowth()->AddFood(Yield());
	}
	else
	{
		auto* Row = Recipe();
		if (!Row || !P->Exchange(Row->Input, Outputs()))
			return;
	}
	Progress = FMath::Max(0., Progress - 1.);
}
void URTSIncomeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopIncome();

	Super::EndPlay(EndPlayReason);
}
