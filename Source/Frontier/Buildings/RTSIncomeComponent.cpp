#include "RTSIncomeComponent.h"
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
	Cycles = 60.f / Interval;
	BaseAmount = Amount;
	OutputType = Type;
	const FTimerDelegate Callback = FTimerDelegate::CreateUObject(this, &URTSIncomeComponent::GenerateIncome);

	// 启动循环定时器
	GetWorld()->GetTimerManager().SetTimer(IncomeTimerHandle, Callback, Interval, true);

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
		return BaseAmount + int32(R->Has(ERTSTech::Hydro)) +
		       (GetOwner()->IsA<ARTSGreenhouse>() && R->Has(ERTSTech::Biosphere) ? 2 : 0);
	if (GetOwner()->IsA<ARTSFoundation>())
		return BaseAmount + int32(R->Has(ERTSTech::Robotics));
	return BaseAmount + int32(R->Has(ERTSTech::Mining)) + int32(R->Has(ERTSTech::Smelting));
}
void URTSIncomeComponent::GenerateIncome()
{
	// 再次检查执行权限
	if (!CanRunIncome())
	{
		return;
	}

	// 获取当前建筑的归属组件
	const auto* Ownership = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();

	// 没有有效归属时跳过本轮生产
	if (!IsValid(Ownership) || !Ownership->HasValidPlayer())
	{
		return;
	}

	// 向当前所属玩家发放资源
	const auto* Mode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
	if (Mode && Mode->GetBattleResult() != ERTSBattleResult::InProgress)
		return;
	auto* Account = Ownership->GetOwningPlayerState();
	const int32 Amount = Yield();
	if (OutputType == ERTSIncomeType::Food)
		Account->GetGrowth()->AddFood(Amount);
	else
		Account->AddResources(Amount);
}

void URTSIncomeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopIncome();

	Super::EndPlay(EndPlayReason);
}
