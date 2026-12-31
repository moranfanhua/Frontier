#include "RTSPlayerState.h"
#include "RTSResearchComponent.h"
#include "Buildings/RTSConstructionSite.h"
#include "RTSPopulationGrowthComponent.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/RTSSelectionComponent.h"
#include "GameFramework/PlayerController.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSHealthComponent.h"
#include "RTSOwnershipComponent.h"
#include "Buildings/RTSFoundation.h"

ARTSPlayerState::ARTSPlayerState()
{
	Research = CreateDefaultSubobject<URTSResearchComponent>(TEXT("Research"));
	Growth = CreateDefaultSubobject<URTSPopulationGrowthComponent>(TEXT("PopulationGrowth"));
}

// 在全部人口中等概率抽取一人，零人口单位不参加抽签。
bool ARTSPlayerState::ApplyFamineLoss()
{
	if (!HasAuthority() || GetNetMode() == NM_Client || GetTotalPopulation() <= 0)
		return false;
	int32 Ticket = FMath::RandHelper(GetTotalPopulation());
	ARTSUnit* Victim = nullptr;
	if (Civilians.IsValidIndex(Ticket))
		Victim = Civilians[Ticket].Get();
	else
	{
		Ticket -= Civilians.Num();
		for (const auto& Entry : PopulationUnits)
		{
			if (Ticket < Entry.Value)
			{
				Victim = Cast<ARTSUnit>(Entry.Key.ResolveObjectPtr());
				break;
			}
			Ticket -= Entry.Value;
		}
		if (!Victim)
		{
			FGuid Order;
			ARTSFoundation* Source = nullptr;
			for (const auto& Entry : PopulationReservations)
			{
				if (Entry.Value.People.IsValidIndex(Ticket))
				{
					Order = Entry.Key;
					Source = Cast<ARTSFoundation>(Entry.Value.Source.ResolveObjectPtr());
					Victim = Entry.Value.People[Ticket].Get();
					break;
				}
				Ticket -= Entry.Value.People.Num();
			}
			// 先走正常撤单流程，恢复同单人员，避免悬空预留。
			if (!IsValid(Source) || !Source->TryCancelTraining(this, Order))
				return false;
		}
	}
	if (!IsValid(Victim) || Victim->IsDead())
		return false;
	UE_LOG(LogTemp, Display, TEXT("RTS famine loss: %s"), *Victim->GetName());
	Research->Release(Victim);
	return Victim->GetHealthComponent()->ApplyDamage(MAX_int32) > 0;
}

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
	return Cost > 0 && GetSpendable() >= Cost;
}

int32 ARTSPlayerState::GetReservedResources() const
{
	int32 Total = 0;
	for (const auto& Pair : ConstructionFunds)
		Total += Pair.Value;
	return Total;
}
bool ARTSPlayerState::ReserveConstruction(ARTSConstructionSite* Site)
{
	if (!HasAuthority() || !IsValid(Site) || !Site->BelongsTo(this) || !CanAfford(Site->GetBuildCost()) ||
	    ConstructionFunds.Contains(FObjectKey(Site)))
		return false;
	ConstructionFunds.Add(FObjectKey(Site), Site->GetBuildCost());
	OnResourcesChanged.Broadcast(Resources);
	return true;
}
bool ARTSPlayerState::CommitConstruction(ARTSConstructionSite* Site)
{
	int32 Cost = 0;
	if (!HasAuthority() || !IsValid(Site) || !Site->BelongsTo(this) ||
	    !ConstructionFunds.RemoveAndCopyValue(FObjectKey(Site), Cost))
		return false;
	Resources -= Cost;
	OnResourcesChanged.Broadcast(Resources);
	return true;
}
void ARTSPlayerState::RegisterHousing(ARTSConstructionSite* Site)
{
	if (!HasAuthority() || !IsValid(Site) || !Site->BelongsTo(this) || !Site->IsBuilt() || Site->GetHousing() <= 0 ||
	    Houses.Contains(FObjectKey(Site)))
		return;
	Houses.Add(FObjectKey(Site), Site->GetHousing());
	PopulationCap += Site->GetHousing();
	RefreshPopulation();
}
void ARTSPlayerState::RemoveConstruction(ARTSConstructionSite* Site)
{
	if (!HasAuthority() || !Site)
		return;
	if (ConstructionFunds.Remove(FObjectKey(Site)))
		OnResourcesChanged.Broadcast(Resources);
	int32 Loss = 0;
	if (Houses.RemoveAndCopyValue(FObjectKey(Site), Loss))
	{
		PopulationCap -= Loss;
		RefreshPopulation();
	}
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
	return FMath::Max(0, PopulationCap - GetTotalPopulation());
}

bool ARTSPlayerState::HasPopulationSpace(int32 Amount) const
{
	return Amount >= 0 && GetAvailablePopulation() >= Amount;
}

void ARTSPlayerState::RefreshPopulation()
{
	CurrentPopulation = 0;
	for (const auto& Entry : PopulationUnits)
		CurrentPopulation += Entry.Value;
	ReservedPopulation = 0;
	for (const auto& Entry : PopulationReservations)
		ReservedPopulation += Entry.Value.People.Num();
	// 容量只限制新增人口，职业转换不占用新的住房。
	UE_LOG(LogTemp, Display,
	       TEXT("RTS Population Updated: "
	            "Player=%s, Current=%d, Reserved=%d, Cap=%d, Civilians=%d, Total=%d"),
	       *GetName(), CurrentPopulation, ReservedPopulation, PopulationCap, GetCivilianPopulation(),
	       GetTotalPopulation());

	// 通知 UI 更新人口
	OnPopulationChanged.Broadcast(CurrentPopulation, ReservedPopulation, PopulationCap);
}

bool ARTSPlayerState::TryReservePopulation(ARTSFoundation* Foundation, const FGuid& OrderId, int32 Cost)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || !IsValid(Foundation) || !OrderId.IsValid() || Cost < 0 ||
	    Cost > Civilians.Num() || PopulationReservations.Contains(OrderId))
		return false;
	const auto* Ownership = Foundation->FindComponentByClass<URTSOwnershipComponent>();
	if (!Ownership || !Ownership->IsOwnedByPlayer(this))
		return false;

	// 先完整选人，再一次性修改名单。优先征召离出口最近的平民。
	const FVector Exit = Foundation->GetUnitSpawnLocation();
	auto Candidates = Civilians;
	Candidates.RemoveAll(
	    [this](const auto& Ref)
	    {
		    auto* Person = Ref.Get();
		    auto* OwnerInfo = Person ? Person->template FindComponentByClass<URTSOwnershipComponent>() : nullptr;
		    return !OwnerInfo || !OwnerInfo->IsOwnedByPlayer(this) || Person->IsDead() || Person->IsHidden() ||
		           Research->Assigned(Person);
	    });
	if (Candidates.Num() < Cost)
		return false;
	Candidates.StableSort(
	    [Exit](const auto& A, const auto& B)
	    {
		    return FVector::DistSquared2D(A->GetActorLocation(), Exit) <
		           FVector::DistSquared2D(B->GetActorLocation(), Exit);
	    });
	Candidates.SetNum(Cost);
	PopulationReservations.Add(OrderId, FRTSPopulationReservation{FObjectKey(Foundation), Candidates});
	for (auto Ref : Candidates)
	{
		Civilians.Remove(Ref);
		auto* Person = Ref.Get();
		Person->SetRTSSelected(false);
		Person->SetActorHiddenInGame(true);
		Person->SetCanBeDamaged(false);
		Person->SetActorEnableCollision(false);
		if (auto* AI = Cast<AAIController>(Person->GetController()))
			AI->StopMovement();
		Person->GetCharacterMovement()->StopMovementImmediately();
		Person->GetCharacterMovement()->DisableMovement();
	}
	if (auto* PC = Cast<APlayerController>(GetOwner()))
		if (auto* Selection = PC->FindComponentByClass<URTSSelectionComponent>())
			Selection->CleanupInvalidUnits();
	RefreshPopulation();
	return true;
}

bool ARTSPlayerState::ReleasePopulationReservation(ARTSFoundation* Foundation, const FGuid& OrderId)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || !Foundation)
		return false;
	const auto* Record = PopulationReservations.Find(OrderId);
	if (!Record || Record->Source != FObjectKey(Foundation))
		return false;
	auto People = Record->People;
	PopulationReservations.Remove(OrderId);
	for (auto Ref : People)
	{
		if (auto* Person = Ref.Get())
		{
			Civilians.Add(Ref);
			Person->SetActorEnableCollision(true);
			FVector Spot = Person->GetActorLocation();
			if (GetWorld()->FindTeleportSpot(Person, Spot, Person->GetActorRotation()))
				Person->SetActorLocation(Spot);
			Person->SetActorHiddenInGame(false);
			Person->SetCanBeDamaged(true);
			Person->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}
	RefreshPopulation();
	return true;
}

int32 ARTSPlayerState::GetServiceCost(ARTSUnit* Unit) const
{
	return PopulationUnits.FindRef(FObjectKey(Unit));
}

bool ARTSPlayerState::ReplaceWithCivilians(ARTSUnit* Unit, const TArray<ARTSUnit*>& People)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || !IsValid(Unit) || Unit->IsDead() || People.IsEmpty() ||
	    GetServiceCost(Unit) != People.Num())
		return false;
	TSet<ARTSUnit*> Seen;
	for (auto* Person : People)
	{
		if (!IsValid(Person) || Person->IsDead() || Person->IsHidden() ||
		    Person->GetUnitType() != ERTSUnitType::Civilian || Civilians.Contains(Person) || Seen.Contains(Person))
			return false;
		auto* OwnerInfo = Person->FindComponentByClass<URTSOwnershipComponent>();
		if (!OwnerInfo || !OwnerInfo->IsOwnedByPlayer(this))
			return false;
		Seen.Add(Person);
	}
	PopulationUnits.Remove(FObjectKey(Unit));
	for (auto* Person : People)
	{
		Civilians.Add(Person);
		TrackUnit(Person);
	}
	Unit->OnCommandInterrupted.Broadcast();
	Unit->Destroy();
	RefreshPopulation();
	return true;
}

bool ARTSPlayerState::RegisterPopulationUnit(ARTSUnit* Unit, ARTSFoundation* TrainingSource, FGuid OrderId)
{
	// 只允许权威端登记人口
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return false;
	}

	// 检查单位是否有效
	if (!IsValid(Unit) || Unit->IsDead())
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

	if (PopulationUnits.Contains(UnitKey) || Civilians.Contains(Unit))
		return !TrainingSource && !OrderId.IsValid();
	if (Unit->IsHidden() || !Unit->GetDefinition())
		return false;
	const bool bCivilian = Unit->GetUnitType() == ERTSUnitType::Civilian;
	const int32 Cost = Unit->GetDefinition()->PopulationCost;
	if (Cost < 0)
		return false;
	if (TrainingSource || OrderId.IsValid())
	{
		const auto* Record = PopulationReservations.Find(OrderId);
		if (bCivilian || !IsValid(TrainingSource) || !Record || Record->Source != FObjectKey(TrainingSource) ||
		    Record->People.Num() != Cost)
			return false;
		for (auto Ref : Record->People)
			if (!Ref.IsValid())
				return false;
		auto People = Record->People;
		PopulationReservations.Remove(OrderId);
		for (auto Ref : People)
			Ref->Destroy();
	}
	else if (!HasPopulationSpace(Cost))
		return false;

	if (bCivilian)
		Civilians.Add(Unit);
	else
		PopulationUnits.Add(UnitKey, Cost);
	TrackUnit(Unit);
	RefreshPopulation();
	return true;
}

void ARTSPlayerState::TrackUnit(ARTSUnit* Unit)
{
	Unit->GetHealthComponent()->OnDeath.AddUObject(this, &ARTSPlayerState::UnregisterPopulationUnit, Unit);
	Unit->OnEndPlay.AddUniqueDynamic(this, &ARTSPlayerState::HandlePopulationUnitEndPlay);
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
	const int32 RemovedCount =
	    PopulationUnits.Remove(UnitKey) + Civilians.RemoveAll([Unit](auto Ref) { return Ref.Get(true) == Unit; });

	// 未登记过的单位无需处理
	if (RemovedCount == 0)
	{
		return;
	}

	// 解除生命周期监听
	Unit->OnEndPlay.RemoveDynamic(this, &ARTSPlayerState::HandlePopulationUnitEndPlay);
	Unit->GetHealthComponent()->OnDeath.RemoveAll(this);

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

int32 ARTSPlayerState::AvailableCivilians() const
{
	int32 N = 0;
	for (auto Person : Civilians)
		if (Person.IsValid() && !Person->IsDead() && !Person->IsHidden() && !Research->Assigned(Person.Get()))
			++N;
	return N;
}
void ARTSPlayerState::ExpandHouse(ARTSConstructionSite* Site)
{
	if (auto* Prior = Houses.Find(FObjectKey(Site)))
	{
		PopulationCap += Site->GetHousing() - *Prior;
		*Prior = Site->GetHousing();
		RefreshPopulation();
	}
}
