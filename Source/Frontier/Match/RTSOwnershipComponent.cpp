#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"

#include "GameFramework/Actor.h"

URTSOwnershipComponent::URTSOwnershipComponent()
{
	// 归属组件无需每帧更新
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSOwnershipComponent::AssignToPlayer(ARTSPlayerState* NewPlayerState)
{
	AActor* OwnerActor = GetOwner();

	// 检查组件所属的 Actor
	if (!IsValid(OwnerActor))
	{
		return;
	}

	// 只允许权威端分配归属
	if (GetNetMode() == NM_Client || !OwnerActor->HasAuthority())
	{
		return;
	}

	// 检查玩家状态
	if (!IsValid(NewPlayerState) || !NewPlayerState->HasValidIdentity())
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Ownership: Invalid PlayerState!"));

		return;
	}

	// 避免重复分配
	if (OwningPlayerState.Get() == NewPlayerState)
	{
		return;
	}

	// 保存所属玩家
	OwningPlayerState = NewPlayerState;

	UE_LOG(LogTemp, Display, TEXT("RTS Ownership Assigned: %s -> %s, Slot=%d, Team=%d"), *OwnerActor->GetName(),
	       *NewPlayerState->GetName(), NewPlayerState->GetPlayerSlot(), NewPlayerState->GetTeamID());
}

int32 URTSOwnershipComponent::GetInitialPlayerSlot() const
{
	return InitialPlayerSlot;
}

ARTSPlayerState* URTSOwnershipComponent::GetOwningPlayerState() const
{
	return OwningPlayerState.Get();
}

bool URTSOwnershipComponent::HasValidPlayer() const
{
	return OwningPlayerState.IsValid() && OwningPlayerState->HasValidIdentity();
}

bool URTSOwnershipComponent::IsOwnedByPlayer(const ARTSPlayerState* PlayerState) const
{
	return IsValid(PlayerState) && HasValidPlayer() && OwningPlayerState.Get() == PlayerState;
}

int32 URTSOwnershipComponent::GetTeamID() const
{
	if (!HasValidPlayer())
	{
		return INDEX_NONE;
	}

	return OwningPlayerState->GetTeamID();
}

bool URTSOwnershipComponent::IsFriendlyTo(const ARTSPlayerState* PlayerState) const
{
	if (!HasValidPlayer())
	{
		return false;
	}

	return OwningPlayerState->IsSameTeam(PlayerState);
}

bool URTSOwnershipComponent::AreHostile(const AActor* A, const AActor* B)
{
	if (!IsValid(A) || !IsValid(B) || A == B || A->IsActorBeingDestroyed() || B->IsActorBeingDestroyed() ||
	    A->GetWorld() != B->GetWorld())
	{
		return false;
	}
	const auto* Left = A->FindComponentByClass<URTSOwnershipComponent>();
	const auto* Right = B->FindComponentByClass<URTSOwnershipComponent>();
	return Left && Right && Left->HasValidPlayer() && Right->HasValidPlayer() &&
	       Left->GetTeamID() != Right->GetTeamID();
}
