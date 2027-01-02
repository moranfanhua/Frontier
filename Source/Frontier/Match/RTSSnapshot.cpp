#include "RTSSession.h"
#include "RTSGameMode.h"
#include "RTSThreatDirector.h"
#include "RTSVictory.h"
#include "RTSRelic.h"
#include "RTSPlayerState.h"
#include "RTSPopulationGrowthComponent.h"
#include "RTSOwnershipComponent.h"
#include "World/RTSWorldMap.h"
#include "Player/RTSCameraPawn.h"
#include "Player/RTSPlacementComponent.h"
#include "Units/RTSUnit.h"
#include "Units/RTSUnitDefinition.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSResearchLab.h"
#include "Buildings/Extractor.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Buildings/RTSIncomeComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Combat/RTSGuardComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSRaiderComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationPath.h"
#include "EngineUtils.h"
#include "RTSBoundedReader.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"

// The directory is restored before references. No serialized class paths or live UObject pointers.
struct FRTSSnapshotCodec
{
	FArchive& A;
	ARTSGameMode* Game;
	UWorld* W;
	ARTSPlayerState* P;
	ARTSFoundation* Base;
	URTSThreatDirector* D;
	bool Read;
	uint32 Format;
	TArray<AActor*> Objects;
	TMap<AActor*, FGuid> IDs;
	TMap<FGuid, AActor*> Lookup;
	TArray<TFunction<void()>> Orders;
	FRTSSnapshotCodec(FArchive& Ar, ARTSGameMode* Mode, uint32 V)
	    : A(Ar), Game(Mode), W(Mode->GetWorld()), P(W->GetFirstPlayerController()->GetPlayerState<ARTSPlayerState>()),
	      Base(Mode->HomeBase.Get()), D(Mode->Director), Read(A.IsLoading()), Format(V)
	{
	}
	int Count(int N, int Limit = 10000)
	{
		A << N;
		if (N < 0 || N > Limit || A.IsError())
		{
			A.SetError();
			return 0;
		}
		return N;
	}
	template <class T> void Array(TArray<T>& Items, int Limit = 10000)
	{
		int N = Count(Items.Num(), Limit);
		if (Read)
			Items.SetNum(N);
		for (auto& V : Items)
			A << V;
	}
	template <class T> void Ref(TWeakObjectPtr<T>& V)
	{
		FGuid Id = IDs.FindRef(V.Get());
		A << Id;
		if (Read)
		{
			V = Cast<T>(Lookup.FindRef(Id));
			if (Id.IsValid() && !V.IsValid())
				A.SetError();
		}
	}
	template <class T> void Refs(TArray<TWeakObjectPtr<T>>& List)
	{
		int N = Count(List.Num());
		if (Read)
			List.SetNum(N);
		for (auto& V : List)
			Ref(V);
	}
	void Bill(FRTSBundle& B)
	{
		for (int i = 0; i < 8; i++)
			A << B.At(i);
	}
	template <class T> void Deadline(T& V)
	{
		T Left = V - W->GetTimeSeconds();
		A << Left;
		if (Read)
			V = Left + W->GetTimeSeconds();
	}
	template <class T> void Timer(T* Obj, FTimerHandle& H, void (T::*Method)(), bool Loop = true)
	{
		auto& M = W->GetTimerManager();
		float Left = M.GetTimerRemaining(H), Rate = M.GetTimerRate(H);
		bool Paused = M.IsTimerPaused(H);
		A << Left << Rate << Paused;
		if (Read)
		{
			M.ClearTimer(H);
			if (Left >= 0 && Rate > 0)
			{
				M.SetTimer(H, Obj, Method, Rate, Loop, FMath::Max(Left, .0001f));
				if (Paused)
					M.PauseTimer(H);
			}
		}
	}
	void Bind(AActor* Actor, FGuid Id)
	{
		if (!Id.IsValid() || Lookup.Contains(Id) || IDs.Contains(Actor))
		{
			A.SetError();
			return;
		}
		if (Read)
			Actor->Tags.AddUnique(FName(*(TEXT("SaveID_") + Id.ToString())));
		Lookup.Add(Id, Actor);
		IDs.Add(Actor, Id);
	}
	FGuid Stable(AActor* Obj)
	{
		FGuid Id;
		for (auto Tag : Obj->Tags)
			if (Tag.ToString().StartsWith(TEXT("SaveID_")) && FGuid::Parse(Tag.ToString().Mid(7), Id))
				return Id;
		Id = FGuid::NewGuid();
		Obj->Tags.Add(FName(*(TEXT("SaveID_") + Id.ToString())));
		return Id;
	}
	bool Directory()
	{
		auto* Placement = W->GetFirstPlayerController()->FindComponentByClass<URTSPlacementComponent>();
		if (!Placement || !Base || !P)
			return false;
		TArray<AActor*> Existing;
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			auto* Obj = *It;
			if (auto* Unit = Cast<ARTSUnit>(Obj))
			{
				if (Read)
				{
					Unit->Destroy();
					continue;
				}
				if (Unit->IsDead() || !Unit->GetDefinition())
					continue;
			}
			else if (auto* Site = Cast<ARTSConstructionSite>(Obj))
			{
				if (!Site->BelongsTo(P))
					continue;
			}
			else if (!Obj->IsA<AResourceNode>() && !Obj->IsA<AExtractor>() && !Obj->IsA<ARTSEnemyCamp>() &&
			         Obj != Base && Obj != Game->GetRelic())
				continue;
			if (Read)
				Existing.Add(Obj);
			else
				Objects.Add(Obj);
		}
		if (Read)
		{
			P->Civilians.Reset();
			P->PopulationUnits.Reset();
			P->PopulationReservations.Reset();
			P->Facilities.Reset();
			P->ConstructionFunds.Reset();
			P->Houses.Reset();
			P->Drives.Reset();
		}
		int N = Count(Objects.Num());
		if (Read)
			Objects.SetNumZeroed(N);
		for (auto& Obj : Objects)
		{
			FGuid Id;
			FTransform Pose;
			FString Class;
			int Kind = 0;
			ERTSUnitType Type = ERTSUnitType::None;
			if (!Read)
			{
				Id = Stable(Obj);
				Pose = Obj->GetActorTransform();
				Class = Obj->GetClass()->GetPathName();
				if (auto* U = Cast<ARTSUnit>(Obj))
				{
					Kind = 1;
					Type = U->GetUnitType();
				}
				else if (Obj->IsA<ARTSConstructionSite>())
					Kind = 2;
				else if (Obj->IsA<AExtractor>())
					Kind = 3;
			}
			A << Id << Pose << Class << Kind << Type;
			if (Kind == 1 && Format >= 2)
				Identity(Type);
			if (A.IsError() || !Pose.IsValid())
				return false;
			if (Read)
			{
				UClass* Spawn = nullptr;
				if (Kind == 0)
				{
					for (auto* It : Existing)
						if (It->GetClass()->GetPathName() == Class &&
						    It->GetActorLocation().Equals(Pose.GetLocation(), 1.))
						{
							Obj = It;
							break;
						}
					if (!Obj)
						return false;
					Existing.Remove(Obj);
				}
				else
				{
					if (Kind == 1)
					{
						auto* Def = URTSUnitCatalog::Find(Type);
						if (Def)
							Spawn = Def->UnitClass.Get();
					}
					else if (Kind == 2)
					{
						for (auto C : Placement->Catalog)
							if (C && C->GetPathName() == Class)
								Spawn = C.Get();
					}
					else if (Kind == 3)
					{
						for (TActorIterator<AResourceNode> It(W); It; ++It)
							if (It->ExtractorClass && It->ExtractorClass->GetPathName() == Class)
								Spawn = It->ExtractorClass.Get();
					}
					if (!Spawn || Spawn->GetPathName() != Class)
						return false;
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					Obj = W->SpawnActor<AActor>(Spawn, Pose, Params);
					if (!Obj)
						return false;
				}
			}
			Bind(Obj, Id);
			if (auto* U = Cast<ARTSUnit>(Obj))
				if (!UnitDefinition(U, Type))
					return false;
		}
		for (auto* Extra : Existing)
		{
			if (!Extra->IsA<ARTSEnemyCamp>())
				return false;
			Extra->Destroy();
		}
		return !A.IsError();
	}
	bool UnitDefinition(ARTSUnit* U, ERTSUnitType Type)
	{
		auto* Team = U->FindComponentByClass<URTSOwnershipComponent>();
		if (!Team)
			return false;
		float Life = U->GetLifeSpan();
		A << Life;
		if (Read && Life > 0)
			U->SetLifeSpan(Life);
		bool Friendly = Team->IsOwnedByPlayer(P), Hidden = U->IsHidden();
		auto* Guard = U->FindComponentByClass<URTSGuardComponent>();
		auto* Raider = U->FindComponentByClass<URTSRaiderComponent>();
		bool G = !!Guard, R = !!Raider;
		A << Friendly << Hidden << G << R;
		auto* Def = U->UnitDefinition.Get();
		if (Read)
		{
			// ApplyUnitDefinition compares the old type to rebuild specialist visuals.
			auto* Source = URTSUnitCatalog::Find(Type);
			if (!Source)
				return false;
			Def = DuplicateObject<URTSUnitDefinition>(Source, U);
			if (G || R)
				Def->VisualConfig.Reset();
		}
		A << Def->MaxHealth << Def->AttackDamage << Def->AttackRange << Def->AttackInterval << Def->AttackWindup
		  << Def->MoveSpeed << Def->PopulationCost;
		if (Read)
		{
			if (!U->ApplyUnitDefinition(Def))
				return false;
			Team->AssignToPlayer(Friendly ? P : D->Faction.Get());
			U->SetActorHiddenInGame(Hidden);
			U->SetActorEnableCollision(!Hidden);
			if (Friendly)
			{
				P->TrackUnit(U);
				if (Type != ERTSUnitType::Civilian)
					P->PopulationUnits.Add(FObjectKey(U), Def->PopulationCost);
			}
		}
		if (Format >= 2)
		{
			int Crew = Read ? 0 : P->GetServiceCost(U);
			A << Crew;
			if (Read && Friendly && Type != ERTSUnitType::Civilian)
				P->PopulationUnits.Add(FObjectKey(U), Crew);
			A << U->Stance;

			Deadline(U->NextSupport);
		}
		if (G)
		{
			if (Read)
			{
				Guard = NewObject<URTSGuardComponent>(U);
				Guard->RegisterComponent();
			}
			A << Guard->SightRadius << Guard->LeashRadius << Guard->Home << Guard->bReturning << Guard->LastHealth;
			Timer(Guard, Guard->ThinkTimer, &URTSGuardComponent::Think);
		}
		if (R)
		{
			if (Read)
				Raider = NewObject<URTSRaiderComponent>(U);
			A << Raider->Kind << Raider->Elite;
			if (!D->Rules->Enemies.IsValidIndex(int(Raider->Kind)))
				return false;
			if (Read)
			{
				const auto& Spec = D->Rules->Enemies[int(Raider->Kind)];
				Def->DisplayName = FText::FromString((Raider->Elite ? FString(TEXT("精英·")) : FString()) + Spec.Title);
				Raider->RegisterComponent();
				Raider->Setup(Spec);
				if (!Spec.VisualConfig.IsNull())
				{
					Def->VisualConfig = Spec.VisualConfig;
					U->RefreshVisual();
				}
			}
			A << Raider->Distance << Raider->Last << Raider->LastHP << Raider->Detonated;
			Deadline(Raider->NextOrder);
			Deadline(Raider->StepBack);
		}
		return true;
	}
	void Account()
	{
		Bill(P->Stock);
		A << P->PopulationCap << P->ProjectLoad << P->VisibleMaterials;
		Refs(P->Civilians);
		auto* Growth = P->GetGrowth();
		A << Growth->FoodCap << Growth->FoodTicks << Growth->Progress << Growth->HungerSeconds
		  << Growth->bWaitingForExit;
		Timer(Growth, Growth->Clock, &URTSPopulationGrowthComponent::AdvanceSecond);
		auto* R = P->GetResearch();
		A << R->Progress << R->RelicBonus;
		Array(R->Queue, 128);
		Refs(R->Labs);
		Timer(R, R->Clock, &URTSResearchComponent::Advance);
		Production(Base->Production);
	}
	void Identity(ERTSUnitType& Type)
	{
		FString Id;
		if (!Read)
			if (auto* Dfn = URTSUnitCatalog::Find(Type))
				Id = Dfn->StableId.ToString();
		A << Id;
		if (auto* Def = URTSUnitCatalog::Resolve(FName(*Id)))
			Type = Def->UnitType;
		else
			A.SetError();
	}
	void Production(URTSUnitProductionComponent* QueueOwner)
	{
		A << QueueOwner->bHasRallyPoint << QueueOwner->RallyPointLocation << QueueOwner->ProductionState;
		if (Read && QueueOwner->bHasRallyPoint)
			QueueOwner->RallyPointPlayer = P;
		auto& Queue = QueueOwner->TrainingQueue;
		int N = Count(Queue.Num(), 64);
		if (Read)
			Queue.SetNum(N);
		for (auto& Q : Queue)
		{
			auto Type = Read ? ERTSUnitType::None : Q.Definition->UnitType;
			A << Type;
			if (Format >= 2)
				Identity(Type);
			A << Q.OrderId << Q.Duration << Q.ReservedPopulation;
			Bill(Q.PaidCost);
			if (Read)
			{
				Q.Definition = URTSUnitCatalog::Find(Type);
				if (!Q.Definition)
				{
					A.SetError();
					return;
				}
				Q.Payer = P;
				Q.UnitClass = Q.Definition->UnitClass;
				P->PopulationReservations.Add(Q.OrderId,
				                              FRTSPopulationReservation{FObjectKey(QueueOwner->GetOwner()), {}});
			}
			auto* Record = P->PopulationReservations.Find(Q.OrderId);
			if (!Record)
			{
				A.SetError();
				return;
			}
			Refs(Record->People);
		}
		Timer(QueueOwner, QueueOwner->TrainingTimerHandle, &URTSUnitProductionComponent::FinishFrontOrder, false);
	}

	void SiteState(ARTSConstructionSite* S)
	{
		if (Format >= 2)
			if (auto* Q = S->FindComponentByClass<URTSUnitProductionComponent>())
				Production(Q);
		A << S->Elapsed << S->bPaid << S->bComplete << S->bUpgraded << S->Watts << S->Automated << S->Housing
		  << S->IncomeAmount;
		Deadline(S->NextClear);
		auto Key = FObjectKey(S);
		bool Held = P->ConstructionFunds.Contains(Key);
		FRTSBundle Cost = P->ConstructionFunds.FindRef(Key);
		A << Held;
		Bill(Cost);
		if (Read)
		{
			S->Ownership->AssignToPlayer(P);
			S->NodeMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
			S->NodeMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			S->NodeMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			if (Held)
				P->ConstructionFunds.Add(Key, Cost);
			if (S->bPaid)
			{
				S->Blocker->SetBoxExtent(S->HalfSize());
				S->Blocker->SetRelativeLocation({0, 0, S->HalfSize().Z});
				S->Blocker->SetCollisionProfileName(TEXT("BlockAll"));
				S->Blocker->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
				S->Blocker->SetCanEverAffectNavigation(true);
			}
			if (S->bComplete)
			{
				P->Facilities.Add(S);
				if (S->Housing > 0)
					P->Houses.Add(Key, S->Housing);
			}
			S->Paint();
		}
		Timer(S, S->WorkTimer, &ARTSConstructionSite::Work);
		if (auto* T = Cast<ARTSTower>(S))
			Timer(T, T->FireTimer, &ARTSTower::Fire);
		if (auto* G = Cast<ARTSGranary>(S))
			A << G->CapacityBonus;
		if (auto* L = Cast<ARTSWorkplace>(S))
		{
			Refs(L->People);
			TArray<TWeakObjectPtr<ARTSUnit>> Keys;
			L->Arrivals.GetKeys(Keys);
			Refs(Keys);
			for (auto U : Keys)
			{
				double End = L->Arrivals.FindRef(U);
				Deadline(End);
				if (Read && U.IsValid())
				{
					L->Arrivals.Add(U, End);
					U->OnCommandInterrupted.AddUObject(L, &ARTSWorkplace::CancelArrival, U.Get());
				}
			}
			Timer(L, L->Doors, &ARTSWorkplace::Admit);
		}
	}
	void Task(ARTSUnit* U)
	{
		auto* AI = Cast<AAIController>(U->GetController());
		bool Moving = AI && AI->GetMoveStatus() != EPathFollowingStatus::Idle;
		FVector Goal = Moving ? AI->GetImmediateMoveDestination() : FVector::ZeroVector;
		if (Moving && AI->GetPathFollowingComponent())
			Goal = AI->GetPathFollowingComponent()->GetCurrentTargetLocation();
		if (Moving && AI->GetPathFollowingComponent() && AI->GetPathFollowingComponent()->GetPath().IsValid())
			Goal = AI->GetPathFollowingComponent()->GetPath()->GetEndLocation();
		A << Moving << Goal;
		if (Format >= 2)
			Ref(U->SupportTarget);
		bool Busy = false;
		if (auto* B = U->FindComponentByClass<URTSBuilderComponent>())
		{
			TWeakObjectPtr<AResourceNode> Node = B->PendingBuildNode;
			Ref(Node);
			bool Working = U->IsConstructing();
			A << Working << B->BuildSeconds << B->BuildCost;
			Timer(B, B->ConstructionTimer, &URTSBuilderComponent::FinishConstruction, false);
			if (Read && Node.IsValid())
			{
				Busy = true;
				if (Working)
				{
					B->PendingBuildNode = Node;
					B->BuildRequester = P;
					Node->ReservedBy = B;
					Node->OnEndPlay.AddUniqueDynamic(B, &URTSBuilderComponent::OnBuildNodeEnded);
					U->SetConstructing(true);
					if (auto* S = Cast<ARTSConstructionSite>(Node.Get()))
					{
						S->Worker = B;
						S->Paint();
					}
				}
				else
					Orders.Add([B, Node, Owner = P]() { B->TryBuildExtractorCommand(Owner, Node.Get()); });
			}
		}
		if (auto* Attack = U->FindComponentByClass<URTSAttackComponent>())
		{
			Ref(Attack->Target);
			A << Attack->bChasing;
			if (Format >= 2)
				A << Attack->AutoOrder << Attack->Anchor;
			Deadline(Attack->NextTrack);
			Deadline(Attack->ChaseStart);
			Timer(Attack, Attack->PursuitTimer, &URTSAttackComponent::UpdateAttack);
			Timer(Attack, Attack->CooldownTimer, &URTSAttackComponent::CooldownEnded, false);
			Timer(Attack, Attack->WindupTimer, &URTSAttackComponent::Strike, false);
			if (Read && Attack->Target.IsValid())
			{
				Busy = true;
				U->SetAttacking(!Attack->bChasing);
			}
		}
		if (Read && Moving && AI && !U->IsHidden() &&
		    (!Busy || (U->FindComponentByClass<URTSAttackComponent>() &&
		               U->FindComponentByClass<URTSAttackComponent>()->bChasing)))
			Orders.Add([AI, Goal]() { AI->MoveToLocation(Goal, 10.f, false); });
	}
	void Body(AActor* Obj)
	{
		if (auto* HP = Obj->FindComponentByClass<URTSHealthComponent>())
			A << HP->MaxHealth << HP->Health;
		if (auto* Income = Obj->FindComponentByClass<URTSIncomeComponent>())
		{
			A << Income->BurnTime << Income->RecipeIndex << Income->Progress << Income->Cycles << Income->BaseAmount
			  << Income->OutputType;
			Timer(Income, Income->IncomeTimerHandle, &URTSIncomeComponent::GenerateIncome);
		}
		if (auto* Node = Cast<AResourceNode>(Obj))
		{
			A << Node->Deposit << Node->Extracted << Node->BuildCost << Node->BuildSeconds;
			Ref(Node->ActiveExtractor);
			if (Read && Node->ActiveExtractor.IsValid())
				Node->ActiveExtractor->SetOwner(Node);
			if (auto* Site = Cast<ARTSConstructionSite>(Obj))
				SiteState(Site);
		}
		if (auto* Mine = Cast<AExtractor>(Obj))
		{
			A << Mine->Electric << Mine->bProducesFood;
			if (Read)
			{
				Mine->Ownership->AssignToPlayer(P);
				if (Mine->Electric)
					P->Drives.Add(Mine);
			}
		}
		if (auto* Camp = Cast<ARTSEnemyCamp>(Obj))
		{
			A << Camp->Sector << Camp->Known << Camp->Reserve << Camp->ControlRadius;
			Refs(Camp->Patrol);
			Deadline(Camp->ReadyAt);
			Deadline(Camp->NextGuard);
			Deadline(Camp->NextShot);
		}
		if (auto* Unit = Cast<ARTSUnit>(Obj))
			Task(Unit);
		if (auto* Point = Cast<ARTSRelic>(Obj))
			A << Point->Controlled << Point->State << Point->Elapsed;
	}
	void Threat()
	{
		Ref(D->HQ);
		Refs(D->Towers);
		Refs(D->Camps);
		Refs(D->Targets);
		int Seed = D->Random.GetCurrentSeed();
		A << Seed;
		if (Read)
			D->Random.Initialize(Seed);
		A << D->Revision << D->Crisis << D->Score << D->Recovery << D->PreviousPopulation << D->PreviousBuildings
		  << D->PreviousHealth << D->Wave << D->Radar << D->Advanced << D->Scouted;
		Deadline(D->NextEvent);
		Deadline(D->NextSurvey);
		Deadline(D->NextTransfer);
		Deadline(D->NextCounter);
		Deadline(D->LossUntil);
		auto& Groups = D->Groups;
		int N = Count(Groups.Num(), 512);
		if (Read)
			Groups.SetNum(N);
		for (auto& G : Groups)
		{
			Ref(G.Source);
			Ref(G.Goal);
			Refs(G.Members);
			A << G.Mission << G.Phase << G.Origin << G.Rally << G.Initial << G.Cost << G.External << G.Identified
			  << G.Counter << G.Finale;
			Deadline(G.Launch);
			Deadline(G.End);
		}
		Timer(D, D->Clock, &URTSThreatDirector::TickThreat);
		auto* V = Game->Victory.Get();
		A << V->Tracked << V->Active << V->Won << V->Elapsed << V->Shortage << V->Peak << V->TechCount << V->WaveCount
		  << V->Job << V->Remaining << V->Record << V->Problem << V->Modules << V->Decoded << V->NextWave
		  << V->NextFault << V->Fault << V->Held << V->Industry << V->Advanced;
		Ref(V->Port);
		Ref(V->Station);
		Ref(V->Core);
		Ref(V->Protected);
		Timer(V, V->Clock, &URTSVictory::TickSecond);
	}
	bool Run()
	{
		auto* Map = Game->WorldMap.Get();
		auto* Camera = Cast<ARTSCameraPawn>(W->GetFirstPlayerController()->GetPawn());
		if (!Map || !Camera)
			return false;
		uint32 Fingerprint = FCrc::MemCrc32(Map->Layout.Tiles.GetData(), Map->Layout.Tiles.Num());
		uint32 Stored = Fingerprint;
		A << Stored;
		if (Fingerprint != Stored || !Directory())
			return false;
		Array(Map->Sight, RTSWorld::Cells * RTSWorld::Cells);
		if (Map->Sight.Num() != RTSWorld::Cells * RTSWorld::Cells)
			return false;
		auto Pose = Camera->GetActorTransform();
		A << Pose << Camera->DesiredArmLength;
		Account();
		for (auto* Obj : Objects)
		{
			if (A.IsError())
				return false;
			Body(Obj);
		}
		Threat();
		if (A.IsError())
			return false;
		if (Read)
		{
			if (!A.AtEnd())
				return false;
			Camera->SetActorTransform(Pose);
			Camera->SpringArm->TargetArmLength = Camera->DesiredArmLength;
			P->RefreshPopulation();
			// 暂停存档可能在恢复后一直不触发下一次调查，立即同步新世界的显示层。
			auto* PC = W->GetFirstPlayerController();
			Map->Survey(PC);
			Map->UploadFog();
			Map->UpdateImages(PC, true);
			for (auto& Order : Orders)
				Order();
		}
		return true;
	}
};
bool SerializeColony(ARTSGameMode* Game, TArray<uint8>& Data, bool Load, uint32 Format)
{
	if (Load)
	{
		FRTSBoundedReader Stream(Data);
		return FRTSSnapshotCodec(Stream, Game, Format).Run();
	}
	FMemoryWriter Stream(Data, true);
	return FRTSSnapshotCodec(Stream, Game, Format).Run();
}
