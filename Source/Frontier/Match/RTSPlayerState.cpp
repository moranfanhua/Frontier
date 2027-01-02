#include "RTSPlayerState.h"
#include "Match/RTSSession.h"
#include "World/RTSSpace.h"
#include "Buildings/Extractor.h"
#include "RTSResearchComponent.h"
#include "Buildings/RTSIncomeComponent.h"
#include "Buildings/RTSResearchLab.h"
#include "UObject/ConstructorHelpers.h"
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
	static ConstructorHelpers::FObjectFinder<URTSEconomyRules> Rules(TEXT("/Game/RTS/Data/DA_Economy.DA_Economy"));
	Economy = Rules.Object;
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
			AActor* Source = nullptr;
			for (const auto& Entry : PopulationReservations)
			{
				if (Entry.Value.People.IsValidIndex(Ticket))
				{
					Order = Entry.Key;
					Source = Cast<AActor>(Entry.Value.Source.ResolveObjectPtr());
					Victim = Entry.Value.People[Ticket].Get();
					break;
				}
				Ticket -= Entry.Value.People.Num();
			}
			// 先走正常撤单流程，恢复同单人员，避免悬空预留。
			if (!IsValid(Source) || !Source->FindComponentByClass<URTSUnitProductionComponent>() ||
			    !Source->FindComponentByClass<URTSUnitProductionComponent>()->TryCancelTraining(this, Order))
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
	Stock = EconomyRules()->Initial;
	if (auto* Session = URTSGameInstance::Get(GetWorld()); Session && Session->Configured)
	{
		const auto& R = Session->Rules;
		constexpr float Factors[] = {1.5f, 1.f, .8f, .6f};
		for (int i = 0; i < 8; i++)
			Stock.At(i) = FMath::RoundToInt(Stock.At(i) * Factors[R.Difficulty] * (.5f + .5f * R.Initial));
	}
	for (int i = 0; i < FRTSBundle::Count; ++i)
		if (Stock.At(i) > 0)
			VisibleMaterials.Add(i);

	if (!HasAuthority())
	{
		return;
	}

	UE_LOG(LogTemp, Display, TEXT("RTS PlayerState initialized: %s"), *GetName());

	UE_LOG(LogTemp, Display, TEXT("RTS Resources: %d"), Stock.Ore);

	UE_LOG(LogTemp, Display, TEXT("RTS Population: %d / %d, Reserved: %d"), CurrentPopulation, PopulationCap,
	       ReservedPopulation);

	UE_LOG(LogTemp, Display, TEXT("RTS Team ID: %d"), TeamID);
}

// ==================== 资源系统 ====================

int32 ARTSPlayerState::GetResources() const
{
	return Stock.Ore;
}
int32 ARTSPlayerState::GetReservedResources() const
{
	return Reserved().Ore;
}
bool ARTSPlayerState::CanAfford(int32 cost) const
{
	return cost > 0 && CanPay(FRTSBundle(cost));
}
bool ARTSPlayerState::TrySpendResources(int32 cost)
{
	return Spend(FRTSBundle(cost));
}
FRTSBundle ARTSPlayerState::Reserved() const
{
	FRTSBundle result;
	for (const auto& pair : ConstructionFunds)
		for (int i = 0; i < FRTSBundle::Count; ++i)
			result.At(i) += pair.Value.At(i);
	return result;
}
FRTSBundle ARTSPlayerState::Capacity() const
{
	auto* Rules = EconomyRules();
	FRTSBundle result = Rules->Limits;
	for (auto Ref : Facilities)
		if (Ref.IsValid() && (Ref->Process == ERTSProcess::Warehouse || Ref->Process == ERTSProcess::Depot))
			for (int i = 0; i < FRTSBundle::Count; ++i)
				result.At(i) = int32(FMath::Min<int64>(
				    MAX_int32, int64(result.At(i)) +
				                   int64(Rules->Expansion.At(i)) * (Ref->Process == ERTSProcess::Depot ? 3 : 1)));
	return result;
}
int ARTSPlayerState::ArmyLimit() const
{
	return 12 + (Research->Has(ERTSTech::Logistics) ? 6 : 0) + (Research->Has(ERTSTech::Command) ? 12 : 0);
}
FRTSPower ARTSPlayerState::Grid() const
{
	FRTSPower power;
	power.Supply = EconomyRules()->BaseSupply;
	power.Demand = ProjectLoad + MobileWatts + 2 * FMath::Max(0, MilitaryCount - ArmyLimit());
	for (auto Weak : Drives)
		if (auto* Mine = Weak.Get())
		{
			auto* Node = Cast<AResourceNode>(Mine->GetOwner());
			if (Node && Node->RemainingOre() != 0 && !Mine->FindComponentByClass<URTSIncomeComponent>()->IsPaused())
				power.Demand += 8;
		}
	for (auto Ref : Facilities)
		if (auto* Site = Ref.Get())
		{
			if (Site->Process == ERTSProcess::Generator)
				power.Supply += EconomyRules()->GeneratorSupply;
			if (Site->Process == ERTSProcess::Turbine && Site->GetProduction()->HasFuel())
				power.Supply += 100;
			if (!Site->GetProduction()->IsPaused())
				power.Demand += Site->Watts;
		}
	return power;
}
void ARTSPlayerState::RegisterFacility(ARTSConstructionSite* Site)
{
	if (!HasAuthority() || !IsValid(Site) || !Site->IsBuilt() || !Site->BelongsTo(this))
		return;
	Facilities.Add(Site);
	for (const auto& Row : EconomyRules()->Recipes)
		if (Row.Machine == Site->Process)
			for (int i = 0; i < FRTSBundle::Count; ++i)
				if (Row.Output.At(i))
					VisibleMaterials.Add(i);
	if (Site->Process == ERTSProcess::Pump || Site->IsA<ARTSGreenhouse>())
		VisibleMaterials.Add(int32(ERTSMaterial::Water));
	if (Site->Process == ERTSProcess::Workshop)
		VisibleMaterials.Add(int32(ERTSMaterial::Parts));
}
FRTSBundle ARTSPlayerState::Missing(const FRTSBundle& Bill) const
{
	auto held = Reserved();
	FRTSBundle missing;
	for (int i = 0; i < FRTSBundle::Count; ++i)
		missing.At(i) = FMath::Max(0, Bill.At(i) - (Stock.At(i) - held.At(i)));
	return missing;
}
bool ARTSPlayerState::CanPay(const FRTSBundle& Bill) const
{
	return Bill.Valid() && Missing(Bill).Empty();
}
bool ARTSPlayerState::CanProduce(const FRTSBundle& Input, const FRTSBundle& Output) const
{
	if (!CanPay(Input) || !Output.Valid())
		return false;
	auto limits = Capacity();
	for (int i = 0; i < FRTSBundle::Count; ++i)
		if (Output.At(i) > 0 && int64(Stock.At(i)) - Input.At(i) + Output.At(i) > limits.At(i))
			return false;
	return true;
}
bool ARTSPlayerState::Exchange(const FRTSBundle& Input, const FRTSBundle& Output)
{
	if (!HasAuthority() || !CanProduce(Input, Output))
		return false;
	for (int i = 0; i < FRTSBundle::Count; ++i)
	{
		Stock.At(i) += Output.At(i) - Input.At(i);
		if (Stock.At(i) > 0)
			VisibleMaterials.Add(i);
	}
	OnResourcesChanged.Broadcast(Stock.Ore);
	return true;
}
bool ARTSPlayerState::Spend(const FRTSBundle& Bill)
{
	return !Bill.Empty() && Exchange(Bill, {});
}
void ARTSPlayerState::Refund(const FRTSBundle& Bill)
{
	// 退款是已有资产的返还，仓库拆除或刚好满仓时允许临时超容，不截断。
	if (!HasAuthority() || !Bill.Valid())
		return;
	for (int i = 0; i < FRTSBundle::Count; ++i)
		if (Bill.At(i) > MAX_int32 - Stock.At(i))
			return;
	for (int i = 0; i < FRTSBundle::Count; ++i)
		Stock.At(i) += Bill.At(i);
	OnResourcesChanged.Broadcast(Stock.Ore);
}
void ARTSPlayerState::AddResources(int32 Amount)
{
	if (Amount > 0)
		Exchange({}, FRTSBundle(Amount));
}
bool ARTSPlayerState::ReserveConstruction(ARTSConstructionSite* Site)
{
	if (!HasAuthority() || !IsValid(Site) || !Site->BelongsTo(this) || ConstructionFunds.Contains(FObjectKey(Site)))
		return false;
	const auto bill = Site->Bill(Site->GetBuildCost());
	if (bill.Empty() || !CanPay(bill))
		return false;
	ConstructionFunds.Add(FObjectKey(Site), bill);
	OnResourcesChanged.Broadcast(Stock.Ore);
	return true;
}
bool ARTSPlayerState::CommitConstruction(ARTSConstructionSite* Site)
{
	if (!HasAuthority() || !IsValid(Site) || !Site->BelongsTo(this))
		return false;
	FRTSBundle bill;
	if (!ConstructionFunds.RemoveAndCopyValue(FObjectKey(Site), bill))
		return false;
	if (Spend(bill))
		return true;
	ConstructionFunds.Add(FObjectKey(Site), bill);
	return false;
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
	Facilities.Remove(Site);
	if (ConstructionFunds.Remove(FObjectKey(Site)))
		OnResourcesChanged.Broadcast(Stock.Ore);
	int32 Loss = 0;
	if (Houses.RemoveAndCopyValue(FObjectKey(Site), Loss))
	{
		PopulationCap -= Loss;
		RefreshPopulation();
	}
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
	MilitaryCount = MobileWatts = 0;
	for (const auto& Entry : PopulationUnits)
	{
		CurrentPopulation += Entry.Value;
		if (auto* U = Cast<ARTSUnit>(Entry.Key.ResolveObjectPtr()); U && U->GetDefinition())
		{
			auto* D = U->GetDefinition();
			MobileWatts += D->Watts;
			MilitaryCount += U->HasAbility(ERTSUnitAbility::Attack) || U->HasAbility(ERTSUnitAbility::Heal);
		}
	}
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

bool ARTSPlayerState::TryReservePopulation(AActor* Foundation, const FGuid& OrderId, int32 Cost)
{
	if (GetNetMode() == NM_Client || !HasAuthority() || !IsValid(Foundation) || !OrderId.IsValid() || Cost < 0 ||
	    Cost > Civilians.Num() || PopulationReservations.Contains(OrderId))
		return false;
	const auto* Ownership = Foundation->FindComponentByClass<URTSOwnershipComponent>();
	if (!Ownership || !Ownership->IsOwnedByPlayer(this))
		return false;

	// 先完整选人，再一次性修改名单。优先征召离出口最近的平民。
	auto* Queue = Foundation->FindComponentByClass<URTSUnitProductionComponent>();
	if (!Queue)
		return false;
	const FVector Exit = Queue->GetUnitSpawnLocation();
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
	    [this, Exit](const auto& A, const auto& B)
	    {
		    return RTSWorld::Squared(GetWorld(), A->GetActorLocation(), Exit) <
		           RTSWorld::Squared(GetWorld(), B->GetActorLocation(), Exit);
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

bool ARTSPlayerState::ReleasePopulationReservation(AActor* Foundation, const FGuid& OrderId)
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

bool ARTSPlayerState::RegisterPopulationUnit(ARTSUnit* Unit, AActor* TrainingSource, FGuid OrderId)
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
	int32 Cost = Unit->GetDefinition()->PopulationCost;
	if (Cost < 0)
		return false;
	if (TrainingSource || OrderId.IsValid())
	{
		const auto* Record = PopulationReservations.Find(OrderId);
		if (bCivilian || !IsValid(TrainingSource) || !Record || Record->Source != FObjectKey(TrainingSource) ||
		    Record->People.Num() > Cost)
			return false;
		for (auto Ref : Record->People)
			if (!Ref.IsValid())
				return false;
		Cost = Record->People.Num();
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
