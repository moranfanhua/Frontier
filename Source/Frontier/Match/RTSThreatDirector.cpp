#include "RTSThreatDirector.h"
#include "Match/RTSSession.h"
#include "World/RTSSpace.h"
#include "RTSGameMode.h"
#include "RTSVictory.h"
#include "RTSRelic.h"
#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"
#include "RTSResearchComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSConstructionSite.h"
#include "Buildings/RTSResearchLab.h"
#include "Buildings/Extractor.h"
#include "Buildings/ResourceNode.h"
#include "Combat/RTSHealthComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSGuardComponent.h"
#include "Combat/RTSRaiderComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "UObject/ConstructorHelpers.h"

using K = ERTSHostile;
using MissionType = ERTSObjective;
using Stage = ERTSPhase;

URTSThreatRules::URTSThreatRules()
{
	auto Add = [&](const TCHAR* Name, int HP, int D, int Range, int Speed, int Cost, int Tier, FLinearColor Color,
	               FVector Size)
	{
		auto& S = Enemies.AddDefaulted_GetRef();
		S.Title = Name;
		S.HP = HP;
		S.Damage = D;
		S.Reach = Range;
		S.Speed = Speed;
		S.Cost = Cost;
		S.Tier = Tier;
		S.Tint = Color;
		S.Scale = Size;
	};
	Add(TEXT("步兵"), 100, 15, 180, 350, 30, 1, {.96f, .035f, .025f}, {1, 1, 1});
	Add(TEXT("疾行兽"), 55, 10, 130, 580, 20, 1, {1, .23f, .02f}, {1.4, .75, .55});
	Add(TEXT("重甲卫士"), 320, 22, 180, 220, 90, 2, {.42f, .025f, .06f}, {1.42, 1.42, 1.14});
	Add(TEXT("远射兵"), 80, 18, 650, 320, 50, 2, {.85f, .045f, .4f}, {.8, .8, 1.15});
	Add(TEXT("爆裂虫"), 70, 8, 120, 380, 45, 2, {1, .6f, .02f}, {1.2, 1.2, .68});
	Add(TEXT("冲锋骑兵"), 180, 28, 200, 450, 80, 3, {.94f, .15f, .04f}, {1.5, .85, 1.15});
	Add(TEXT("战地指挥官"), 150, 12, 550, 300, 120, 4, {.64f, .045f, .73f}, {1.06, 1.06, 1.38});
	Outposts = {FVector(5650, 3650, 0), FVector(-4150, -5650, 0)};
	Borders = {FVector(-7200, 3400, 0), FVector(1350, 7200, 0), FVector(6850, -6700, 0)};
}
bool URTSThreatRules::Valid() const
{
	if (Enemies.Num() != int(K::Count) || Borders.IsEmpty() || Outposts.IsEmpty() || FirstAttack <= RallySeconds ||
	    RallySeconds < 5 || SafeSeconds < 10)
		return false;
	for (auto& S : Enemies)
		if (S.HP <= 0 || S.Cost <= 0 || S.Speed <= 0 || S.Reach < 100 || S.Damage <= 0 || S.Tier < 1 || S.Tier > 5)
			return false;
	return true;
}
int URTSThreatRules::Budget(float Threat, float Recovery, int Camps) const
{
	return FMath::Clamp(FMath::RoundToInt((60 + Threat * 5) * (1 - Recovery) *
	                                      (Camps > 1    ? 1.f
	                                       : Camps == 1 ? .78f
	                                                    : .55f)),
	                    30, 560);
}
float URTSThreatRules::Interval(FRandomStream& Stream, int Tier, int Camps, float Recovery) const
{
	return SafeSeconds + Stream.FRandRange(20, 90) + (5 - Tier) * 10 + Recovery * 140 +
	       (Camps == 0   ? 150
	        : Camps == 1 ? 55
	                     : 0);
}
ARTSEnemyCamp::ARTSEnemyCamp()
{
	HP = CreateDefaultSubobject<URTSHealthComponent>(TEXT("Health"));
	HP->SetDefaultHealth(750);
	Team = CreateDefaultSubobject<URTSOwnershipComponent>(TEXT("Ownership"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(
	    TEXT("/Game/RTS/Materials/M_UnitState.M_UnitState"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	for (int i = 0; i < 6; i++)
	{
		auto* Block = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Block%d"), i));
		Block->SetupAttachment(RootComponent);
		Block->SetStaticMesh(Cube.Object);
		Block->SetMaterial(0, Mat.Object);
		Block->SetRelativeScale3D(i == 0   ? FVector(4.4, 4.4, 1.15)
		                          : i == 5 ? FVector(1.5, 1.5, 1.8)
		                                   : FVector(.75, .75, 2.3));
		Block->SetRelativeLocation(i == 0   ? FVector(0, 0, 57.5)
		                           : i == 5 ? FVector(0, 0, 205)
		                                    : FVector(i <= 2 ? -160 : 160, i % 2 ? -160 : 160, 200));
		Block->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Block->SetCanEverAffectNavigation(i == 0);
	}
}
void ARTSEnemyCamp::BeginPlay()
{
	Super::BeginPlay();
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (auto* Mesh : Meshes)
		Mesh->SetVectorParameterValueOnMaterials(TEXT("StateColor"), Mesh->GetName() == TEXT("Block0")
		                                                                 ? FVector(.15, .026, .035)
		                                                                 : FVector(.94, .038, .015));
	HP->OnDeath.AddUObject(this, &ARTSEnemyCamp::DestroyCamp);
}
void ARTSEnemyCamp::DestroyCamp()
{
	if (CommandPost)
		if (auto* Mode = GetWorld()->GetAuthGameMode<ARTSGameMode>())
			Mode->Victory->Conquered();
	for (auto W : Patrol)
		if (auto* U = W.Get(); U && !U->IsDead())
		{
			U->MoveToLocationCommand(GetActorLocation() + GetActorLocation().GetSafeNormal2D() * 1700);
			U->SetLifeSpan(8);
		}
	Destroy();
}

URTSThreatDirector::URTSThreatDirector()
{
	PrimaryComponentTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinderOptional<URTSThreatRules> Asset(TEXT("/Game/RTS/Data/DA_Threat.DA_Threat"));
	Rules = Asset.Get();
}
void URTSThreatDirector::Start(ARTSPlayerState* Team, ARTSFoundation* Base, const URTSUnitDefinition* Soldier)
{
	if (!GetOwner()->HasAuthority() || !Team || !Base || !Soldier)
		return;
	if (!Rules || !Rules->Valid())
		Rules = GetMutableDefault<URTSThreatRules>();
	Faction = Team;
	Home = Base;
	Template = Soldier;
	Colony = Base->FindComponentByClass<URTSOwnershipComponent>()->GetOwningPlayerState();
	if (!Colony.IsValid())
		return;
	if (auto* S = URTSGameInstance::Get(GetWorld()); S && !S->Rules.Hostility)
		return;
	Random.Initialize(Rules->Seed ? Rules->Seed : FMath::Rand());
	for (const FVector& Spot : Rules->Outposts)
	{
		auto* Camp = GetWorld()->SpawnActor<ARTSEnemyCamp>(Spot, FRotator::ZeroRotator);
		if (!Camp)
			continue;
		Camp->Team->AssignToPlayer(Team);
		Camp->Sector = Camps.Num();
		Camps.Add(Camp);
	}
	auto SpawnFort = [&](FVector Location, bool Main)
	{
		auto* Fort = GetWorld()->SpawnActor<ARTSEnemyCamp>(Location, FRotator::ZeroRotator);
		if (Fort)
		{
			Fort->Team->AssignToPlayer(Team);
			Fort->CommandPost = Main;
			Fort->Reserve = 580;
			Fort->HP->Configure(Main ? 1800 : 420);
			Fort->SetActorScale3D(Main ? FVector(1.55, 1.55, 1.85) : FVector(.48, .48, 1.55));
		}
		return Fort;
	};
	HQ = SpawnFort(Rules->Headquarters, true);
	if (HQ.IsValid())
		for (auto Offset : Rules->TowerOffsets)
			Towers.Add(SpawnFort(Rules->Headquarters + Offset, false));
	NextEvent = Rules->FirstAttack - Rules->RallySeconds;
	if (CastChecked<ARTSGameMode>(GetOwner())->WorldMap.IsValid())
		NextEvent += GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(Clock, this, &URTSThreatDirector::TickThreat, .5f, true);
}
void URTSThreatDirector::Stop()
{
	if (GetWorld())
		GetWorld()->GetTimerManager().ClearTimer(Clock);
}
void URTSThreatDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	Stop();
	Super::EndPlay(Reason);
}
ARTSUnit* URTSThreatDirector::Spawn(K Kind, FVector At, bool Elite)
{
	auto* Def = Template.Get();
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Feet;
	if (!Def || !Faction.IsValid() || !Nav || !Nav->ProjectPointToNavigation(At, Feet, FVector(175, 175, 300)))
		return nullptr;
	const float Height = Def->UnitClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	auto* U = GetWorld()->SpawnActor<ARTSUnit>(Def->UnitClass, Feet.Location + FVector(0, 0, Height + 2),
	                                           FRotator::ZeroRotator);
	if (!U)
		return nullptr;
	auto* D = DuplicateObject<URTSUnitDefinition>(Def, U);
	const auto& S = Rules->Enemies[int(Kind)];
	D->VisualConfig = S.VisualConfig;
	D->DisplayName = FText::FromString((Elite ? FString(TEXT("精英·")) : FString()) + S.Title);
	D->MaxHealth = Elite ? S.HP * 3 / 2 : S.HP;
	D->AttackDamage = Elite ? S.Damage * 5 / 4 : S.Damage;
	D->AttackRange = S.Reach;
	D->MoveSpeed = S.Speed;
	D->PopulationCost = 0;
	D->AttackInterval = Kind == K::Runner ? 1.f : Kind == K::Marksman ? 2.f : 1.5f;
	D->AttackWindup = Kind == K::Runner ? .32f : .55f;
	auto* Info = U->FindComponentByClass<URTSOwnershipComponent>();
	if (!Info || !U->ApplyUnitDefinition(D) || !U->GetController())
	{
		U->Destroy();
		return nullptr;
	}
	Info->AssignToPlayer(Faction.Get());
	auto* Brain = NewObject<URTSRaiderComponent>(U);
	Brain->Kind = Kind;
	Brain->Elite = Elite;
	Brain->RegisterComponent();
	Brain->Setup(S);
	return U;
}

void URTSThreatDirector::Survey(float Now)
{
	auto* P = Colony.Get();
	auto* R = P->GetResearch();
	Radar = R->Has(ERTSTech::Radar);
	Advanced = Radar && R->Has(ERTSTech::Relay);
	Targets.Reset();
	int Buildings = 0, Wealth = 0, Force = 0, Industry = 0, Crystal = 0, Tech = 0;
	for (int i = 1; i < int(ERTSTech::None); i++)
		Tech += R->Has(ERTSTech(i));
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		auto* Info = It->FindComponentByClass<URTSOwnershipComponent>();
		if (!Info || !Info->IsOwnedByPlayer(P) || It->IsHidden() || !It->CanBeDamaged())
			continue;
		auto* Health = It->FindComponentByClass<URTSHealthComponent>();
		if (!Health || Health->IsDead())
			continue;
		Targets.Add(*It);
		if (auto* U = Cast<ARTSUnit>(*It))
		{
			if (U->HasAbility(ERTSUnitAbility::Attack))
				Force += U->GetDefinition()->MaxHealth;
		}
		else if (auto* B = Cast<ARTSConstructionSite>(*It))
		{
			if (!B->IsBuilt())
				continue;
			++Buildings;
			Wealth += B->GetBuildCost() + B->Materials.Metal * 3 + B->Materials.Parts * 5;
			if (B->Process != ERTSProcess::None)
				Industry += B->IsUpgraded() ? 2 : 1;
			if (B->IsA<ARTSTower>())
				Force += 200;
		}
		else if (It->IsA<AExtractor>())
		{
			++Buildings;
			Wealth += 30;
			if (Cast<ARTSCrystalNode>(It->GetOwner()))
				++Crystal;
		}
	}
	int Pop = P->GetTotalPopulation();
	int Health = Home->FindComponentByClass<URTSHealthComponent>()->GetHealth();
	float Loss = .065f * FMath::Max(0, PreviousPopulation - Pop) +
	             .085f * FMath::Max(0, PreviousBuildings - Buildings) + .0007f * FMath::Max(0, PreviousHealth - Health);
	if (Loss > 0)
	{
		Recovery = FMath::Min(.45f, Recovery + Loss);
		LossUntil = Now + 90;
		if (Recovery >= .2f && Wave > 0)
			NextEvent = FMath::Max(NextEvent, Now + 75);
	}
	else if (Now > LossUntil)
		Recovery = FMath::FInterpConstantTo(Recovery, 0.f, 2.f, Recovery > 0 ? .002f : .00025f);
	PreviousHealth = Health;
	PreviousPopulation = Pop;
	PreviousBuildings = Buildings;
	auto Fraction = [](float N, float Max) { return FMath::Clamp(N / Max, 0.f, 1.f); };
	float Raw = 20 * Fraction(Now, 1800) + 15 * Fraction(Pop, 40) + 20 * Fraction(Wealth, 1500) +
	            15 * Fraction(Industry, 15) + 15 * Fraction(Force, 2400) + 10 * Fraction(Tech, 54) +
	            5 * Fraction(Crystal, 2);
	// 避免临时拆除建筑令威胁瞬间归零。
	Score = FMath::Max(Raw, Score - .1f);
	Scouted = false;
	for (auto Ref : Targets)
	{
		auto* U = Cast<ARTSUnit>(Ref.Get());
		if (!U || U->GetUnitType() != ERTSUnitType::Scout)
			continue;
		for (auto C : Camps)
			if (C.IsValid() &&
			    RTSWorld::Distance(GetWorld(), U->GetActorLocation(), C->GetActorLocation()) <= C->ControlRadius)
				C->Known = true;
		for (auto& G : Groups)
			for (auto Enemy : G.Members)
				if (Enemy.IsValid() &&
				    RTSWorld::Distance(GetWorld(), U->GetActorLocation(), Enemy->GetActorLocation()) < 1500)
				{
					G.Identified = true;
					Scouted = true;
				}
	}
}
static bool Alive17(const TWeakObjectPtr<ARTSUnit>& Ref)
{
	return Ref.IsValid() && !Ref->IsDead();
}
void URTSThreatDirector::WeakenRelic()
{
	auto* Relic = GetOwner<ARTSGameMode>()->GetRelic();
	if (!Relic)
		return;
	for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
	{
		auto* Guard = It->FindComponentByClass<URTSGuardComponent>();
		if (!Guard || It->IsDead() || !Relic->ContainsPoint(Guard->GetHome()))
			continue;
		auto* HP = It->GetHealthComponent();
		HP->Configure(FMath::Max(60, HP->GetMaxHealth() - 45));
	}
}
void URTSThreatDirector::Maintain(float Now)
{
	auto* Session = URTSGameInstance::Get(GetWorld());
	const float Scale = Session ? Session->Rules.Recovery() : 1.f;
	for (int i = Camps.Num() - 1; i >= 0; --i)
	{
		auto* Camp = Camps[i].Get();
		if (!Camp)
		{
			Camps.RemoveAt(i);
			WeakenRelic();
			if (HQ.IsValid())
			{
				HQ->HP->Configure(FMath::Max(900, HQ->HP->GetMaxHealth() - 350));
				HQ->Reserve = FMath::Max(0.f, HQ->Reserve - 160);
			}
			++Revision;
			continue;
		}
		Camp->Reserve = FMath::Min(560.f, Camp->Reserve + Scale * .5f * (.65f + .28f * Tier()));
		Camp->Patrol.RemoveAll([](auto W) { return !Alive17(W); });
		const auto Center = Camp->GetActorLocation();
		if (Camp->Patrol.Num() < 2 && Now >= Camp->NextGuard)
		{
			K Type = Camp->Patrol.IsEmpty() ? K::Infantry : Camp->Sector == 0 ? K::Marksman : K::Runner;
			int Cost = Rules->Enemies[int(Type)].Cost;
			if (Camp->Reserve >= Cost)
			{
				auto* Unit = Spawn(Type, Center + FVector(435, Camp->Patrol.Num() ? 215 : -215, 0));
				if (Unit)
				{
					Camp->Patrol.Add(Unit);
					Camp->Reserve -= Cost;
					Camp->NextGuard = Now + ((Session && Session->Running ? Session->Time() : Now) < 10 ? 2 : 70);
				}
				else
					Camp->NextGuard = Now + 4;
			}
		}
		for (int j = 0; j < Camp->Patrol.Num(); j++)
		{
			auto* U = Camp->Patrol[j].Get();
			auto* Brain = U->FindComponentByClass<URTSRaiderComponent>();
			FVector Post = Center + FVector(420, j ? 220 : -220, 0);
			Brain->Decide(Targets, nullptr, Post, 800,
			              RTSWorld::Distance(GetWorld(), U->GetActorLocation(), Center) > Camp->ControlRadius);
		}
	}
}
AActor* URTSThreatDirector::ChooseGoal(MissionType Mission, FVector From) const
{
	if (Mission == MissionType::Siege)
		return Home.Get();
	float Best = -FLT_MAX;
	AActor* Choice = nullptr;
	for (auto W : Targets)
	{
		auto* A = W.Get();
		if (!A || A->IsA<ARTSUnit>() || A->IsHidden())
			continue;
		auto* Site = Cast<ARTSConstructionSite>(A);
		if (Site && !Site->IsBuilt())
			continue;
		float Value = 35;
		if (A == Home.Get())
			Value = Mission == MissionType::Pincer ? 100 : 38;
		if (A->IsA<AExtractor>())
			Value = Mission == MissionType::Raid ? 100 : 65;
		if (Site)
		{
			if (Site->Process == ERTSProcess::Turbine || Site->Process == ERTSProcess::Generator)
				Value = Mission == MissionType::Sabotage ? 115 : 80;
			else if (Site->IsA<ARTSResearchLab>())
				Value = 75;
			else if (Site->Process != ERTSProcess::None)
				Value = 70;
			else if (Site->IsA<ARTSTower>())
				Value = 60;
		}
		const FVector Loc = RTSWorld::Near(GetWorld(), From, A->GetActorLocation());
		Value -= RTSWorld::Distance(GetWorld(), From, Loc) * .003f;
		for (auto Other : Targets)
		{
			auto* Guard = Cast<ARTSUnit>(Other.Get());
			if (Other.IsValid() && (Other->IsA<ARTSTower>() || (Guard && Guard->HasAbility(ERTSUnitAbility::Attack))) &&
			    RTSWorld::Distance(GetWorld(), Other->GetActorLocation(), Loc) < 820)
				Value -= 5;
		}
		if (Value <= Best)
			continue;
		auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
		    GetWorld(), From, Loc + (From - Loc).GetSafeNormal2D() * (A == Home.Get() ? 600 : 225));
		if (Path && Path->IsValid() && !Path->IsPartial())
		{
			Best = Value;
			Choice = A;
		}
	}
	return Choice ? Choice : Home.Get();
}
bool URTSThreatDirector::Muster(ARTSEnemyCamp* Camp, MissionType Mission, int Points, float Launch, int Lane)
{
	FRTSRaid G;
	G.Source = Camp;
	G.External = !Camp;
	G.Mission = Mission;
	G.Launch = Launch;
	G.Origin = Camp ? Camp->GetActorLocation() : Rules->Borders[Random.RandRange(0, Rules->Borders.Num() - 1)];
	G.Goal = ChooseGoal(Mission, G.Origin);
	if (!G.Goal.IsValid())
		return false;
	const FRTSRaidFormation Formation{
	    G.Origin, RTSWorld::Delta(GetWorld(), G.Origin, G.Goal->GetActorLocation()).GetSafeNormal2D()};
	G.Rally = Formation.Rally(Lane);
	if (Camp)
		Points = FMath::Min(Points, int(Camp->Reserve));
	TArray<K> Pattern;
	switch (Mission)
	{
	case MissionType::Siege:
		Pattern = {K::Captain, K::Bulwark, K::Infantry, K::Marksman, K::Infantry};
		break;
	case MissionType::Raid:
		Pattern = {K::Runner, K::Runner, K::Infantry, K::Marksman};
		break;
	case MissionType::Sabotage:
		Pattern = {K::Lancer, K::Volatile, K::Runner, K::Volatile};
		break;
	case MissionType::Pincer:
		Pattern = {K::Captain, K::Lancer, K::Bulwark, K::Marksman, K::Infantry};
		break;
	}
	// 各营地有专长，边境只派轻型突袭队。
	if (Camp && Camp->Sector == 1 && Mission != MissionType::Siege)
		Pattern.Add(K::Lancer);
	int Slot = 0;
	for (int n = 0; n < 12 && G.Members.Num() < 10; ++n)
	{
		K Type = K::Count;
		for (int j = 0; j < Pattern.Num(); j++)
		{
			K Candidate = Pattern[Slot++ % Pattern.Num()];
			auto& Spec = Rules->Enemies[int(Candidate)];
			if (Spec.Tier > Tier() || Spec.Cost > Points - G.Cost)
				continue;
			if (Candidate == K::Captain &&
			    (!G.Members.IsEmpty() || Points < Spec.Cost + Rules->Enemies[int(K::Infantry)].Cost))
				continue;
			Type = Candidate;
			break;
		}
		if (Type == K::Count)
			break;
		int Cost = Rules->Enemies[int(Type)].Cost;
		// 指挥官至少留出一名护卫的预算。
		int Escort = Type == K::Captain ? Rules->Enemies[int(K::Infantry)].Cost : 0;
		bool Elite = Tier() >= 4 && G.Members.IsEmpty() && Points >= Cost * 2 + Escort;
		if (auto* U = Spawn(Type, Formation.SpawnPoint(n), Elite))
		{
			G.Members.Add(U);
			G.Cost += Elite ? Cost * 2 : Cost;
		}
	}
	if (G.Members.IsEmpty())
		return false;
	G.Initial = G.Members.Num();
	if (Camp)
	{
		Camp->Reserve -= G.Cost;
		Camp->ReadyAt = Launch + 120;
	}
	UE_LOG(LogTemp, Display, TEXT("Threat muster mission=%d size=%d cost=%d launch=%.1f"), int(Mission), G.Initial,
	       G.Cost, Launch);
	ContactIndex = ReportIndex = 0;
	Groups.Add(MoveTemp(G));
	++Revision;
	return true;
}
void URTSThreatDirector::Dispatch(float Now)
{
	TArray<ARTSEnemyCamp*> Available;
	for (auto W : Camps)
		if (W.IsValid() && W->ReadyAt <= Now && W->Reserve >= 30)
			Available.Add(W.Get());
	int Points = Rules->Budget(Score, Recovery, Camps.Num());
	const auto* Session = URTSGameInstance::Get(GetWorld());
	if (Session)
		Points = FMath::RoundToInt(Points * Session->Rules.Budget());
	if (PreviousHealth < 240)
		Points = FMath::Min(Points, 120);
	float Launch = Now + Rules->RallySeconds;
	bool Started = false;
	const bool RandomWorld = CastChecked<ARTSGameMode>(GetOwner())->WorldMap.IsValid();
	if (RandomWorld && Camps.IsEmpty())
	{
		// 没有边界刷兵点。总部远征也要支付兵力并等待整备。
		if (HQ.IsValid() && HQ->ReadyAt <= Now && HQ->Reserve >= 40)
			Started = Muster(HQ.Get(), MissionType::Raid, FMath::Clamp(Points, 40, 155), Launch, 0);
	}
	else if (!RandomWorld && (Camps.IsEmpty() || (Wave > 0 && Random.FRand() < .13f)))
		Started = Muster(nullptr, MissionType::Raid, FMath::Clamp(Points, 40, 155), Launch, 0);
	else if (Available.Num())
	{
		if (Available.Num() > 1 && Random.RandRange(0, 1))
			Available.Swap(0, 1);
		if (Tier() >= 4 && Available.Num() >= 2 && Points >= 240 && (Wave == 0 || Random.FRand() < .45f))
		{
			Started = Muster(Available[0], MissionType::Pincer, Points / 2, Launch, 0);
			Started |= Muster(Available[1], MissionType::Sabotage, Points / 2, Launch, 1);
		}
		else
		{
			auto Mission = Wave == 0 ? MissionType::Siege : MissionType(Random.RandRange(0, Tier() >= 2 ? 2 : 1));
			Started = Muster(Available[0], Mission, Points, Launch, 0);
		}
	}
	if (Started)
		++Wave;
	NextEvent = Started ? Launch + Rules->Interval(Random, Tier(), Camps.Num(), Recovery) *
	                                   (Session ? Session->Rules.Spacing() : 1.f)
	                    : Now + 15;
}
void URTSThreatDirector::Command(FRTSRaid& G, float Now)
{
	G.Members.RemoveAll([](auto W) { return !Alive17(W); });
	if (G.Members.IsEmpty())
		return;
	if (G.Phase == Stage::Muster && Now >= G.Launch)
		G.Phase = Stage::March;
	const bool Broken = G.Members.Num() * 5 <= G.Initial * 2;
	if (G.Phase != Stage::Retreat &&
	    ((!G.External && !G.Source.IsValid()) || !G.Goal.IsValid() || Broken || Now - G.Launch > 105))
	{
		G.Phase = Stage::Retreat;
		G.End = Now + 32;
		++Revision;
	}
	bool ContactMade = false;
	for (int i = G.Members.Num() - 1; i >= 0; i--)
	{
		auto* U = G.Members[i].Get();
		auto* Brain = U->FindComponentByClass<URTSRaiderComponent>();
		FVector Here = U->GetActorLocation();
		if (G.Phase == Stage::Retreat)
		{
			if (RTSWorld::Distance(GetWorld(), Here, G.Origin) < 580 || Now > G.End)
			{
				if (G.Source.IsValid() && Now <= G.End)
					G.Source->Reserve =
					    FMath::Min(560.f, G.Source->Reserve + Rules->Enemies[int(Brain->Kind)].Cost * .5f);
				U->Destroy();
				G.Members.RemoveAt(i);
			}
			else
				Brain->Decide(Targets, nullptr,
				              G.Origin + RTSWorld::Delta(GetWorld(), G.Origin, Here).GetSafeNormal2D() * 400, 0, true);
			continue;
		}
		const FVector Dest = G.Goal->GetActorLocation();
		FVector Forward = RTSWorld::Delta(GetWorld(), G.Rally, Dest).GetSafeNormal2D();
		float Depth = Brain->Kind == K::Bulwark                                   ? 220
		              : (Brain->Kind == K::Captain || Brain->Kind == K::Marksman) ? -230
		                                                                          : 0;
		FVector Offset = FVector(-Forward.Y, Forward.X, 0) * ((i % 4 - 1.5) * 135) + Forward * (Depth - 120 * (i / 4));
		bool Waiting = G.Phase == Stage::Muster;
		bool Flank = G.Mission == MissionType::Pincer && G.Phase == Stage::March &&
		             RTSWorld::Distance(GetWorld(), Here, Dest) > 2100 && Now < G.Launch + 18;
		FVector Waypoint = Flank ? Dest + FVector(-Forward.Y, Forward.X, 0) * 1450 : Dest;
		Brain->Decide(Targets, Waiting || Flank || G.Counter ? nullptr : G.Goal.Get(),
		              (Waiting ? G.Rally : Waypoint) + Offset, Waiting ? 470 : 760);
		ContactMade |= U->GetUnitState() == ERTSUnitState::Attacking;
	}
	if (!G.Members.IsEmpty() && G.Phase != Stage::Retreat && G.Phase != Stage::Muster)
		G.Phase = ContactMade ? Stage::Fight : Stage::March;
}
void URTSThreatDirector::TickThreat()
{
	if (GetOwner<ARTSGameMode>()->GetBattleResult() == ERTSBattleResult::Victory)
		return;
	if (!Home.IsValid() || !Colony.IsValid() ||
	    GetOwner<ARTSGameMode>()->GetBattleResult() != ERTSBattleResult::InProgress)
	{
		Stop();
		return;
	}
	float Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextSurvey)
	{
		Survey(Now);
		NextSurvey = Now + 2;
	}
	Maintain(Now);
	Defend(Now);
	if (!Crisis && Groups.IsEmpty() && Now >= NextEvent)
		Dispatch(Now);
	for (auto& G : Groups)
		Command(G, Now);
	bool Ended = !Groups.IsEmpty();
	Groups.RemoveAll([](auto& G) { return G.Members.IsEmpty(); });
	if (Ended && Groups.IsEmpty())
	{
		if (Now > LossUntil)
			Recovery = FMath::Max(-.12f, Recovery - .04f);
		NextEvent = FMath::Max(NextEvent, Now + Rules->SafeSeconds);
	}
}
bool URTSThreatDirector::UnderAttack() const
{
	for (auto& G : Groups)
		for (auto W : G.Members)
			if (Alive17(W) && Home.IsValid() &&
			    RTSWorld::Distance(GetWorld(), W->GetActorLocation(), Home->GetActorLocation()) < 1150 &&
			    W->FindComponentByClass<URTSAttackComponent>()->GetTarget() == Home.Get())
				return true;
	return false;
}
const FRTSRaid* URTSThreatDirector::Report() const
{
	for (int i = 0; i < Groups.Num(); ++i)
	{
		const auto& G = Groups[(ReportIndex + i) % Groups.Num()];
		if (G.Phase != Stage::Retreat && !G.Members.IsEmpty() &&
		    (G.Phase != Stage::Muster || G.Identified || Radar || G.Launch - GetWorld()->GetTimeSeconds() <= 12))
			return &G;
	}
	return nullptr;
}
bool URTSThreatDirector::Warning() const
{
	return Report() != nullptr;
}
FVector URTSThreatDirector::Contact()
{
	if (Warning())
		ReportIndex = ContactIndex++ % Groups.Num();
	if (auto* G = Report())
	{
		if (Radar || G->Identified || G->Phase != Stage::Muster)
			for (auto W : G->Members)
				if (Alive17(W))
					return W->GetActorLocation();
		if (Home.IsValid())
			return Home->GetActorLocation() +
			       (RTSWorld::Delta(GetWorld(), Home->GetActorLocation(), G->Origin)).GetSafeNormal2D() * 1800;
	}
	for (int i = 0; i < Camps.Num(); ++i)
	{
		auto W = Camps[ContactIndex++ % Camps.Num()];
		if (W.IsValid() && W->Known)
			return W->GetActorLocation();
	}
	return Home.IsValid() ? Home->GetActorLocation() : FVector::ZeroVector;
}
FString URTSThreatDirector::Status() const
{
	static const TCHAR* Names[] = {TEXT("平静"), TEXT("警觉"), TEXT("敌对"), TEXT("高危"), TEXT("战争")};
	int Known = 0;
	for (auto W : Camps)
		if (W.IsValid() && W->Known)
			++Known;
	return FString::Printf(TEXT("威胁 · %s    已侦察营地 %d%s"), Names[Tier() - 1], Known,
	                       Recovery > .1f ? TEXT("    恢复期") : TEXT(""));
}
FString URTSThreatDirector::Intel() const
{
	auto* G = Report();
	if (!G || !Home.IsValid())
		return Status();
	FVector D = RTSWorld::Delta(GetWorld(), Home->GetActorLocation(), G->Origin);
	static const TCHAR* Compass[] = {TEXT("北"), TEXT("东北"), TEXT("东"), TEXT("东南"),
	                                 TEXT("南"), TEXT("西南"), TEXT("西"), TEXT("西北")};
	int Dir = (FMath::RoundToInt(D.Rotation().Yaw / 45) + 8) % 8;
	FString Text =
	    FString::Printf(TEXT("%s · %s · %s%s"), Compass[Dir], G->Phase == Stage::Muster ? TEXT("集结") : TEXT("来袭"),
	                    G->Initial < 4   ? TEXT("小队")
	                    : G->Initial < 8 ? TEXT("中队")
	                                     : TEXT("大队"),
	                    Groups.Num() > 1 ? TEXT(" · 多路") : TEXT(""));
	int Counts[int(K::Count)] = {};
	float Arrival = 999;
	for (auto W : G->Members)
		if (Alive17(W))
		{
			auto* Brain = W->FindComponentByClass<URTSRaiderComponent>();
			++Counts[int(Brain->Kind)];
			if (auto* A = G->Goal.Get())
				Arrival = FMath::Min(
				    Arrival, float(RTSWorld::Distance(GetWorld(), W->GetActorLocation(), A->GetActorLocation()) /
				                   W->GetDefinition()->MoveSpeed));
		}
	if (G->Identified || Advanced)
		for (int i = 0; i < int(K::Count); i++)
			if (Counts[i])
				Text += FString::Printf(TEXT("   %s×%d"), *Rules->Enemies[i].Title, Counts[i]);
	if (Radar && Arrival < 999)
		Text +=
		    FString::Printf(TEXT("   约 %d 秒"),
		                    FMath::CeilToInt32(Arrival + FMath::Max(0.f, G->Launch - GetWorld()->GetTimeSeconds())));
	if (Advanced)
	{
		auto* Site = Cast<ARTSConstructionSite>(G->Goal.Get());
		if (G->Counter)
			Text += TEXT("   目标 遗迹");
		else
			Text += TEXT("   目标 ") +
			        (Site ? Site->Label() : FString(G->Goal.Get() == Home.Get() ? TEXT("基地") : TEXT("矿场")));
	}
	return Text;
}
void URTSThreatDirector::Defend(float Now)
{
	auto* Post = HQ.Get();
	if (!Post)
		return;
	auto Center = Post->GetActorLocation();
	Towers.RemoveAll([](auto Ref) { return !Ref.IsValid(); });
	for (auto Weak : Towers)
	{
		auto* Gun = Weak.Get();
		if (Gun->NextShot > Now)
			continue;
		ARTSUnit* Nearest = nullptr;
		float Best = 940;
		for (auto W : Targets)
			if (auto* U = Cast<ARTSUnit>(W.Get()); U && !U->IsDead() && !U->IsHidden())
			{
				float D = RTSWorld::Distance(GetWorld(), U->GetActorLocation(), Gun->GetActorLocation());
				if (D < Best)
				{
					Nearest = U;
					Best = D;
				}
			}
		if (Nearest)
		{
			Gun->NextShot = Now + 2;
			Nearest->GetHealthComponent()->ApplyDamage(16, Gun);
		}
	}
	const auto* Session = URTSGameInstance::Get(GetWorld());
	Post->Reserve = FMath::Min(680.f, Post->Reserve + (Session ? Session->Rules.Recovery() : 1.f) * .5f *
	                                                      (.25f + .55f * Camps.Num()));
	Post->Patrol.RemoveAll([](auto W) { return !Alive17(W); });
	if (Now >= NextTransfer)
	{
		NextTransfer = Now + 90;
		for (auto W : Camps)
			if (auto* C = W.Get(); C && C->Reserve < 510 && Post->Reserve >= 100)
			{
				Post->Reserve -= 45;
				C->Reserve += 45;
			}
	}
	bool Alarm = Post->HP->GetHealth() < Post->HP->GetMaxHealth();
	int Num = Post->Patrol.Num();
	if (Num < 3 + Camps.Num() + (Alarm ? 1 : 0) && Now >= Post->NextGuard)
	{
		static constexpr K Types[] = {K::Captain, K::Marksman, K::Bulwark, K::Lancer, K::Infantry, K::Marksman};
		K Kind = Types[Num % 6];
		int Price = Rules->Enemies[int(Kind)].Cost * (Num == 0 ? 2 : 1);
		if (Post->Reserve >= Price)
		{
			FVector Slot = Center + FVector(550, 0, 0).RotateAngleAxis(Num * 60.f + 25.f, FVector::UpVector);
			if (auto* U = Spawn(Kind, Slot, Num == 0))
			{
				Post->Patrol.Add(U);
				Post->Reserve -= Price;
				Post->NextGuard = Now + ((Session && Session->Running ? Session->Time() : Now) < 15 ? 1
				                         : Alarm                                                    ? 18
				                                                                                    : 40);
			}
		}
	}
	for (int i = 0; i < Post->Patrol.Num(); i++)
	{
		auto* U = Post->Patrol[i].Get();
		FVector Slot = Center + FVector(550, 0, 0).RotateAngleAxis(i * 60.f + 25.f, FVector::UpVector);
		U->FindComponentByClass<URTSRaiderComponent>()->Decide(
		    Targets, nullptr, Slot, 980, RTSWorld::Distance(GetWorld(), U->GetActorLocation(), Center) > 1650);
	}
	auto* Point = GetOwner<ARTSGameMode>()->GetRelic();
	if (!Crisis && Point && Point->Controlled && Now >= NextCounter && Groups.IsEmpty() && Post->Reserve >= 100)
	{
		if (Reinforce(Point, 0, true))
		{
			NextCounter = Now + 210;
			Post->Reserve -= 100;
		}
	}
}
bool URTSThreatDirector::Reinforce(AActor* Goal, int Stage, bool Counter)
{
	if (!IsValid(Goal) || Groups.Num() >= 5)
		return false;
	int Points = FMath::Clamp(Rules->Budget(Score, Recovery, Camps.Num()) / 2 + 65 + Stage * 40, 60, 360);
	if (auto* S = URTSGameInstance::Get(GetWorld()))
	{
		if (!S->Rules.Hostility)
			return false;
		Points = FMath::RoundToInt(Points * S->Rules.Crisis());
	}
	if (Counter && !Crisis)
		Points = 100;
	auto* Camp = Camps.Num() ? Camps[Wave % Camps.Num()].Get() : nullptr;
	if (Camp && Camp->Reserve < Points * .6f)
		Camp = nullptr;
	float Time = GetWorld()->GetTimeSeconds();
	if (!Muster(Camp,
	            Counter     ? MissionType::Raid
	            : Stage % 2 ? MissionType::Sabotage
	                        : MissionType::Siege,
	            Points, Time + 12, Wave % 2))
		return false;
	auto& Group = Groups.Last();
	Group.Counter = Counter;
	Group.Finale = Crisis;
	Group.Goal = Goal;
	Group.Rally =
	    Group.Origin + RTSWorld::Delta(GetWorld(), Group.Origin, Goal->GetActorLocation()).GetSafeNormal2D() * 800;
	++Wave;
	return true;
}
void URTSThreatDirector::StandDown()
{
	Crisis = false;
	float Now = GetWorld()->GetTimeSeconds();
	for (auto& G : Groups)
		if (G.Finale)
		{
			G.Phase = Stage::Retreat;
			G.End = Now + 32;
		}
	NextEvent = FMath::Max(NextEvent, Now + Rules->SafeSeconds);
	++Revision;
}
