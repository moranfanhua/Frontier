#include "RTSCommandComponent.h"
#include "World/RTSSpace.h"
#include "Buildings/RTSResearchLab.h"

#include "Buildings/ResourceNode.h"
#include "Buildings/Extractor.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "RTSFormationSolver.h"
#include "Buildings/RTSFoundation.h"
#include "RTSPlayerController.h"
#include "Match/RTSPlayerState.h"
#include "RTSSelectionComponent.h"
#include "Units/RTSUnit.h"

URTSCommandComponent::URTSCommandComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ERTSContextResult URTSCommandComponent::HandleContextCommand(AActor* Target, const FVector& Point,
                                                             const URTSSelectionComponent& Selection)
{
	// 本节支持单机和主机，远程客户端的服务器请求留给联网阶段。
	if (GetNetMode() == NM_Client || !IsValid(Target) || Selection.GetOwner() != GetOwner())
	{
		return ERTSContextResult::Ignored;
	}

	// 先处理敌方目标，混编时只为能攻击的单位替换指令。
	const auto* Ownership = Target->FindComponentByClass<URTSOwnershipComponent>();
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || PC->IsBattlefieldLocked())
		return ERTSContextResult::Ignored;
	auto* Player = PC ? PC->GetPlayerState<ARTSPlayerState>() : nullptr;
	if (Ownership && Ownership->HasValidPlayer() && Player && !Ownership->IsFriendlyTo(Player))
	{
		const auto* HP = Target->FindComponentByClass<URTSHealthComponent>();
		if (!HP || HP->IsDead() || Selection.GetUnits().IsEmpty())
			return ERTSContextResult::Ignored;
		bool bIssued = false;
		const auto Recipients = Selection.GetUnits();
		for (const auto& Entry : Recipients)
		{
			auto* Unit = Entry.Get();
			if (!PC->CanControlActor(Unit))
				continue;
			if (auto* Attack = Unit->FindComponentByClass<URTSAttackComponent>())
			{
				bIssued |= Attack->TryAttack(Target);
			}
		}
		return bIssued ? ERTSContextResult::AttackIssued : ERTSContextResult::NeedsAttacker;
	}

	if (Player && Ownership && Ownership->IsFriendlyTo(Player))
	{
		bool Sent = false;
		for (auto Ref : Selection.GetUnits())
			if (PC->CanControlActor(Ref.Get()))
				Sent |= Ref->OrderSupport(Target);
		if (Sent)
			return ERTSContextResult::MoveIssued;
	}
	if (auto* Lab = Cast<ARTSWorkplace>(Target); Lab && Lab->IsBuilt() && Player && PC->CanControlActor(Lab))
	{
		auto Units = Selection.GetUnits();
		int32 Count = 0;
		for (auto Ref : Units)
			if (Lab->Assign(Ref.Get(), Player))
				++Count;
		Player->OnBuildFeedback.Broadcast(
		    FText::FromString(Count ? FString::Printf(TEXT("已派遣 %d 名平民前往岗位"), Count)
		                            : FString(TEXT("请选择平民，检查岗位与通路"))));
		return Count ? ERTSContextResult::MoveIssued : ERTSContextResult::Ignored;
	}
	// 命中已建设施时，沿用所属矿点的重复建造提示。
	if (auto* Node = Cast<AResourceNode>(Target->IsA<AExtractor>() ? Target->GetOwner() : Target))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Node: %s | +%d every %.1fs"), *Node->GetName(), Node->GetIncomeAmount(),
		       Node->GetIncomeInterval());
		return Selection.GetUnits().IsEmpty() ? ERTSContextResult::Ignored
		                                      : IssueBuildCommand(Selection.GetUnits(), Node);
	}
	if (!Target->ActorHasTag(TEXT("RTSGround")) || Point.ContainsNaN())
	{
		return ERTSContextResult::Ignored;
	}

	if (auto* Foundation = Cast<ARTSFoundation>(Selection.GetNonUnit()))
	{
		return IssueRallyPointCommand(Foundation, Point) ? ERTSContextResult::RallySet : ERTSContextResult::Ignored;
	}
	if (auto* Site = Cast<ARTSConstructionSite>(Selection.GetNonUnit());
	    Site && Site->IsBuilt() && PC->CanControlActor(Site))
		if (auto* Q = Site->FindComponentByClass<URTSUnitProductionComponent>())
			return Q->TrySetRallyPoint(Player, Point) ? ERTSContextResult::RallySet : ERTSContextResult::Ignored;
	return IssueMoveCommand(Selection.GetUnits(), Point) ? ERTSContextResult::MoveIssued : ERTSContextResult::Ignored;
}

bool URTSCommandComponent::IssueMoveCommand(const TArray<TWeakObjectPtr<ARTSUnit>>& Units, const FVector& Point)
{
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || Units.IsEmpty())
	{
		return false;
	}

	// 先过滤权限，并固定本次指令的成员顺序。执行移动可能同步触发其他事件。
	TArray<TWeakObjectPtr<ARTSUnit>> Recipients;
	Recipients.Reserve(Units.Num());
	for (const auto& Entry : Units)
	{
		// 排除无权控制和正在施工的单位
		auto* Builder = Entry.IsValid() ? Entry->FindComponentByClass<URTSBuilderComponent>() : nullptr;
		if (PC->CanControlActor(Entry.Get()) && (!Entry->IsConstructing() || (Builder && Builder->CanLeaveSite())))
		{
			Recipients.Add(Entry);
		}
	}
	if (Recipients.IsEmpty())
	{
		return false;
	}

	constexpr float Spacing = 150.f;
	TArray<FVector> Grid;
	TArray<FVector> Goals;
	FRTSFormationSolver::GenerateGridFormation(Point, Recipients.Num(), Spacing, Grid);
	if (!FRTSFormationSolver::TryProjectFormation(GetWorld(), Grid, Spacing, Goals))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Formation: No valid formation found!"));
		return false;
	}

	for (int32 i = 0; i < Recipients.Num(); ++i)
	{
		if (auto* Unit = Recipients[i].Get(); PC->CanControlActor(Unit))
		{
			Unit->MoveToLocationCommand(Goals[i]);
		}
	}
	return true;
}

ERTSContextResult URTSCommandComponent::IssueBuildCommand(const TArray<TWeakObjectPtr<ARTSUnit>>& Units,
                                                          AResourceNode* Node)
{
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || !IsValid(Node))
	{
		return ERTSContextResult::Ignored;
	}
	// 按水平距离选择一名工人，距离相同则保留选择顺序靠前的单位。
	URTSBuilderComponent* BestBuilder = nullptr;
	double BestDistanceSq = 0.0;
	for (const auto& Entry : Units)
	{
		auto* Unit = Entry.Get();
		// 排除无权控制、正在施工和缺少建造能力的单位
		if (!PC->CanControlActor(Unit) || Unit->IsConstructing() || !Unit->HasAbility(ERTSUnitAbility::BuildExtractor))
		{
			continue;
		}
		auto* Builder = Unit->FindComponentByClass<URTSBuilderComponent>();
		if (!IsValid(Builder) || !Builder->IsRegistered())
		{
			continue;
		}
		const double DistanceSq = RTSWorld::Squared(GetWorld(), Unit->GetActorLocation(), Node->GetActorLocation());
		if (!BestBuilder || DistanceSq < BestDistanceSq)
		{
			BestBuilder = Builder;
			BestDistanceSq = DistanceSq;
		}
	}

	if (!BestBuilder)
	{
		return ERTSContextResult::NeedsBuilder;
	}

	// 已经完工的矿点不允许重复建设
	if (Node->IsBuilt())
	{
		return ERTSContextResult::NodeBuilt;
	}

	// 检查矿点是否已经被其他工人预占
	if (Node->IsReserved() && !Node->IsReservedBy(BestBuilder))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Reserve: Busy %s"), *Node->GetName());

		return ERTSContextResult::NodeReserved;
	}

	return BestBuilder->TryBuildExtractorCommand(PC->GetPlayerState<ARTSPlayerState>(), Node)
	           ? ERTSContextResult::BuildAssigned
	           : ERTSContextResult::BuildRejected;
}

bool URTSCommandComponent::IssueRallyPointCommand(ARTSFoundation* Foundation, const FVector& Point)
{
	auto* PC = GetOwner<ARTSPlayerController>();
	return PC && PC->CanControlActor(Foundation) &&
	       Foundation->TrySetRallyPoint(PC->GetPlayerState<ARTSPlayerState>(), Point);
}

ERTSTrainResult URTSCommandComponent::IssueTrainCommand(ARTSFoundation* Foundation, ERTSUnitType Type)
{
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || !PC->CanControlActor(Foundation))
	{
		return ERTSTrainResult::Rejected;
	}
	return Foundation->TryTrainUnit(PC->GetPlayerState<ARTSPlayerState>(), Type);
}

bool URTSCommandComponent::IssueCancelTrainingCommand(ARTSFoundation* Foundation, FGuid OrderId)
{
	auto* PC = GetOwner<ARTSPlayerController>();
	return PC && OrderId.IsValid() && PC->CanControlActor(Foundation) &&
	       Foundation->TryCancelTraining(PC->GetPlayerState<ARTSPlayerState>(), OrderId);
}
