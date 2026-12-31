#include "RTSIncomeComponent.h"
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

bool URTSIncomeComponent::StartIncome(int32 Amount, float Interval)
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
	const FTimerDelegate Callback = FTimerDelegate::CreateUObject(this, &URTSIncomeComponent::GenerateIncome, Amount);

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

void URTSIncomeComponent::GenerateIncome(int32 Amount)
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
	Ownership->GetOwningPlayerState()->AddResources(Amount);
}

void URTSIncomeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopIncome();

	Super::EndPlay(EndPlayReason);
}
