#include "RTSSelectionComponent.h"
#include "World/RTSSpace.h"
#include "RTSPlayerController.h"
#include "RTSSelectable.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSHealthComponent.h"

#include "EngineUtils.h"

URTSSelectionComponent::URTSSelectionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSSelectionComponent::BeginDrag()
{
	const auto* PC = GetOwner<ARTSPlayerController>();
	bDragging = PC && PC->GetMousePosition(DragStart.X, DragStart.Y);
}

bool URTSSelectionComponent::GetSelectionBox(FBox2D& OutBox) const
{
	const auto* PC = GetOwner<ARTSPlayerController>();
	FVector2D Current;
	if (!bDragging || !PC || !PC->GetMousePosition(Current.X, Current.Y))
	{
		return false;
	}

	OutBox = FBox2D(ForceInit);
	OutBox += DragStart;
	OutBox += Current;
	return true;
}

void URTSSelectionComponent::SetSelected(AActor* Actor, bool bSelected)
{
	if (!IsValid(Actor))
	{
		return;
	}
	if (bSelected)
	{
		if (auto* Unit = Cast<ARTSUnit>(Actor))
		{
			Unit->GetHealthComponent()->OnDeath.AddUObject(this, &URTSSelectionComponent::CleanupInvalidUnits);
		}
		Actor->OnEndPlay.AddUniqueDynamic(this, &URTSSelectionComponent::OnSelectedActorEnded);
	}
	else
	{
		if (auto* Unit = Cast<ARTSUnit>(Actor))
		{
			Unit->GetHealthComponent()->OnDeath.RemoveAll(this);
		}
		Actor->OnEndPlay.RemoveDynamic(this, &URTSSelectionComponent::OnSelectedActorEnded);
	}

	if (auto* Selectable = Cast<IRTSSelectable>(Actor))
	{
		Selectable->SetRTSSelected(bSelected);
	}
}

void URTSSelectionComponent::ApplySelection(TArray<TWeakObjectPtr<ARTSUnit>> Units, AActor* Other)
{
	const auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC)
	{
		return;
	}
	Units.RemoveAll([PC](const TWeakObjectPtr<ARTSUnit>& Entry) { return !PC->CanControlActor(Entry.Get()); });
	if (!PC->CanControlActor(Other))
	{
		Other = nullptr;
	}
	if (Other)
	{
		Units.Reset();
	}

	const TWeakObjectPtr<AActor> NextOther(Other);
	const bool bOtherChanged = !SelectedNonUnit.HasSameIndexAndSerialNumber(NextOther);
	if (!bOtherChanged && SelectedUnits == Units)
	{
		return;
	}

	// 集合只用于比较差异，数组仍保留选择顺序，确保移动时的阵位分配稳定。
	const TSet<TWeakObjectPtr<ARTSUnit>> Before(SelectedUnits);
	const TSet<TWeakObjectPtr<ARTSUnit>> After(Units);
	for (const auto& Entry : SelectedUnits)
	{
		if (!After.Contains(Entry))
		{
			SetSelected(Entry.Get(), false);
		}
	}
	for (const auto& Entry : Units)
	{
		if (!Before.Contains(Entry))
		{
			SetSelected(Entry.Get(), true);
		}
	}
	if (bOtherChanged)
	{
		SetSelected(SelectedNonUnit.Get(), false);
		SetSelected(Other, true);
	}

	SelectedUnits = MoveTemp(Units);
	SelectedNonUnit = NextOther;
	OnSelectionChanged.Broadcast();
}

void URTSSelectionComponent::SelectActor(AActor* Actor, bool bShift)
{
	const auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || !PC->CanControlActor(Actor) || !Cast<IRTSSelectable>(Actor))
	{
		if (!bShift)
		{
			ClearSelection();
		}
		else
		{
			CleanupInvalidUnits();
		}
		return;
	}

	auto* Unit = Cast<ARTSUnit>(Actor);
	if (bShift && (!Unit || PC->CanControlActor(GetNonUnit())))
	{
		CleanupInvalidUnits();
		return;
	}
	if (!Unit)
	{
		ApplySelection({}, Actor);
		return;
	}

	TArray<TWeakObjectPtr<ARTSUnit>> Next;
	if (bShift)
	{
		Next = SelectedUnits;
	}
	const TWeakObjectPtr<ARTSUnit> Key(Unit);
	if (Next.RemoveSingle(Key) == 0)
	{
		Next.Add(Key);
	}
	ApplySelection(MoveTemp(Next), nullptr);
}

void URTSSelectionComponent::BoxSelectUnits(const FBox2D& Box, bool bShift)
{
	const auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || (bShift && PC->CanControlActor(GetNonUnit())))
	{
		return;
	}
	TArray<TWeakObjectPtr<ARTSUnit>> Next;
	if (bShift)
	{
		Next = SelectedUnits;
	}
	const TSet<TWeakObjectPtr<ARTSUnit>> AlreadySelected(Next);
	for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
	{
		ARTSUnit* Unit = *It;
		const TWeakObjectPtr<ARTSUnit> Key(Unit);
		FVector2D Screen;
		if (!AlreadySelected.Contains(Key) && PC->CanControlActor(Unit) &&
		    PC->ProjectWorldLocationToScreen(RTSWorld::OnScreen(PC, Unit->GetActorLocation()), Screen, false) &&
		    Box.IsInsideOrOn(Screen))
		{
			Next.Add(Key);
		}
	}
	ApplySelection(MoveTemp(Next), nullptr);
}

void URTSSelectionComponent::ClearSelection()
{
	ApplySelection({}, nullptr);
}

void URTSSelectionComponent::CleanupInvalidUnits()
{
	ApplySelection(SelectedUnits, GetNonUnit());
}

void URTSSelectionComponent::OnSelectedActorEnded(AActor* Actor, EEndPlayReason::Type Reason)
{
	// EndPlay 触发时 Actor 可能尚未被标为失效，因此还要按对象身份移除。
	auto Next = SelectedUnits;
	Next.RemoveAll([Actor](const TWeakObjectPtr<ARTSUnit>& Entry) { return !Entry.IsValid() || Entry.Get() == Actor; });
	ApplySelection(MoveTemp(Next), GetNonUnit() == Actor ? nullptr : GetNonUnit());
}

void URTSSelectionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CancelDrag();
	OnSelectionChanged.Clear();
	for (const auto& Unit : SelectedUnits)
	{
		SetSelected(Unit.Get(), false);
	}
	SetSelected(GetNonUnit(), false);
	SelectedUnits.Reset();
	SelectedNonUnit.Reset();
	Super::EndPlay(Reason);
}
