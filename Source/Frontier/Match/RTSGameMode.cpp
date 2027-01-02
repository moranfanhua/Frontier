#include "RTSGameMode.h"
#include "Match/RTSSession.h"
#include "World/RTSWorldMap.h"
#include "RTSVictory.h"
#include "RTSThreatDirector.h"
#include "RTSPopulationGrowthComponent.h"
#include "RTSRelic.h"
#include "Buildings/ResourceNode.h"
#include "Player/RTSPlayerController.h"
#include "RTSPlayerState.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSGuardComponent.h"
#include "Buildings/RTSFoundation.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Kismet/GameplayStatics.h"
#include "Components/CapsuleComponent.h"

#include "GameFramework/PlayerController.h"
#include "RTSOwnershipComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

ARTSGameMode::ARTSGameMode()
{
	// 默认使用自定义玩家状态类
	Victory = CreateDefaultSubobject<URTSVictory>(TEXT("Victory"));
	Director = CreateDefaultSubobject<URTSThreatDirector>(TEXT("ThreatDirector"));
	PlayerStateClass = ARTSPlayerState::StaticClass();
	RelicClass = ARTSRelic::StaticClass();
	GuardPosts.AddDefaulted();
	auto& Elite = GuardPosts.AddDefaulted_GetRef();
	Elite.Location = FVector(4280.f, -3240.f, 0.f);
	Elite.MaxHealth = 180;
	Elite.Damage = 24;
	FRTSGuardPost Flank = Elite;
	Flank.Location = FVector(4720.f, -3560.f, 0.f);

	GuardPosts.Add(Flank);
}

ARTSRelic* ARTSGameMode::GetRelic() const
{
	return Relic.Get();
}

void ARTSGameMode::FinishBattle(ERTSBattleResult Result)
{
	if (BattleResult != ERTSBattleResult::InProgress || Result == ERTSBattleResult::InProgress ||
	    GetWorld()->bIsTearingDown)
		return;
	// 在通知界面和暂停之前锁定结果，同帧的另一个终局事件不能覆盖它。
	BattleResult = Result;
	if (Result == ERTSBattleResult::Defeat)
		Director->Stop();
	if (Relic.IsValid())
		Relic->StopCapture();
	if (auto* PC = GetWorld()->GetFirstPlayerController<ARTSPlayerController>())
	{
		if (auto* Account = PC->GetPlayerState<ARTSPlayerState>(); Account && Result == ERTSBattleResult::Defeat)
			Account->GetGrowth()->Stop();
		PC->LockBattlefield(Result);
		SetPause(PC);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS Battle ended: %s"), *UEnum::GetValueAsString(Result));
}

void ARTSGameMode::OnRelicCaptured()
{
	if (Relic.IsValid() && Relic->GetCaptureState() == ERTSRelicState::Captured)
	{
		Victory->Captured();
	}
}

void ARTSGameMode::ContinueGame()
{
	if (BattleResult != ERTSBattleResult::Victory || !HomeBase.IsValid())
		return;
	BattleResult = ERTSBattleResult::InProgress;
	if (Relic.IsValid())
		Relic->StartCapture(GetWorld()->GetFirstPlayerController()->GetPlayerState<ARTSPlayerState>());
	ClearPause();
}
void ARTSGameMode::SetupRelic()
{
	auto* PC = GetWorld()->GetFirstPlayerController<ARTSPlayerController>();
	auto* Player = PC ? PC->GetPlayerState<ARTSPlayerState>() : nullptr;
	if (!Player || !Player->HasValidIdentity())
		return;
	// 支持关卡中直接摆放的遗迹。灰盒关卡未摆放时才按默认配置生成。
	for (TActorIterator<ARTSRelic> It(GetWorld()); It; ++It)
	{
		Relic = *It;
		break;
	}
	if (!Relic.IsValid() && RelicClass)
	{
		Relic = GetWorld()->SpawnActor<ARTSRelic>(RelicClass, RelicLocation, FRotator::ZeroRotator);
	}
	if (!Relic.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("RTS Relic missing"));
		return;
	}
	PC->TrackRelic(Relic.Get());
	Relic->OnCaptured.AddUObject(this, &ARTSGameMode::OnRelicCaptured);
	Relic->StartCapture(Player);
	UE_LOG(LogTemp, Display, TEXT("RTS Relic ready %s"), *Relic->GetActorLocation().ToString());
}

void ARTSGameMode::OnBaseDestroyed(AActor* Destroyed)
{
	// 只订阅开局时属于本地玩家的基地。关卡切换走 EndPlay，不会触发此回调。
	FinishBattle(ERTSBattleResult::Defeat);
}

bool ARTSGameMode::IsBaseUnderAttack() const
{
	return Director && Director->UnderAttack();
}
void ARTSGameMode::StartPlay()
{
	Super::StartPlay();
	UWorld* World = GetWorld();
	auto* Session = URTSGameInstance::Get(World);
	if (World->GetMapName().EndsWith(TEXT("RTSMenu")) && Session)
	{
		Session->Show(ERTSMenu::Home);
		return;
	}
	if (GetNetMode() != NM_Standalone || !TActorIterator<ARTSFoundation>(World))
		return;
	TActorIterator<ARTSWorldMap> Map(World);
	if (Map)
	{
		WorldMap = *Map;
		StartupTime = World->GetTimeSeconds();
		if (auto* PC = World->GetFirstPlayerController<ARTSPlayerController>())
			PC->SetWorldLoading(true);
		if (!Map->Layout.Connected())
			return RecoverWorld(TEXT("layout"));
		const auto& Plan = Map->Layout;
		RelicLocation = Plan.Relic;
		const FVector Facing = (-Plan.Relic).GetSafeNormal2D();
		for (int32 I = 0; I < GuardPosts.Num(); ++I)
			GuardPosts[I].Location =
			    Plan.Relic +
			    Facing.RotateAngleAxis(I == 0 ? 0 : (I % 2 ? 64 : -64), FVector::UpVector) * (I == 0 ? 820. : 310.);
		Director->Rules = DuplicateObject<URTSThreatRules>(
		    Director->Rules ? Director->Rules.Get() : GetMutableDefault<URTSThreatRules>(), Director);
		Director->Rules->Outposts = Plan.Camps;
		Director->Rules->Headquarters = Plan.Headquarters;
		// 终局危机和遗迹反攻在营地无兵时从总部增援。
		Director->Rules->Borders = {Plan.Headquarters};
		Director->Rules->Seed = Map->ActiveSeed;
		if (Session && Session->Configured)
		{
			auto& R = Session->Rules;
			if (R.Seed != Map->ActiveSeed && Session->Saves()->Loading())
			{
				Session->Home();
				return;
			}
			R.Seed = Map->ActiveSeed;
			Director->Rules->FirstAttack = R.FirstAttack();
			if (!R.Relic || !R.Hostility)
				GuardPosts.Reset();
			if (R.Start)
			{
				const auto Delta = R.Offset();
				for (TActorIterator<ARTSFoundation> It(World); It; ++It)
					It->AddActorWorldOffset(Delta);
				for (TActorIterator<ARTSUnit> It(World); It; ++It)
					It->AddActorWorldOffset(Delta);
				if (auto* PC = World->GetFirstPlayerController(); PC && PC->GetPawn())
					PC->GetPawn()->AddActorWorldOffset(Delta);
			}
		}
		for (const auto& At : Plan.Crystals)
			World->SpawnActor<ARTSCrystalNode>(At, FRotator::ZeroRotator);
		for (TActorIterator<AResourceNode> It(World); It; ++It)
		{
			if (!It->ActorHasTag(TEXT("WorldOre")))
				continue;
			auto* OreClass = It->GetClass();
			FActorSpawnParameters Params;
			Params.Template = *It;
			It->SetActorLocation(Plan.Ore[0]);
			for (int32 I = 1; I < Plan.Ore.Num(); ++I)
				World->SpawnActor<AResourceNode>(OreClass, Plan.Ore[I], FRotator::ZeroRotator, Params);
			break;
		}
	}
	if (Session && Session->Configured)
		for (TActorIterator<AResourceNode> It(World); It; ++It)
		{
			const int Limit = It->RemainingOre();
			if (Limit > 0)
				It->Deposit = Limit * (1 + Session->Rules.Resources) / 2;
		}
	StartColony();
}

bool ARTSGameMode::NavigationReady() const
{
	auto* World = GetWorld();
	if (!FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) ||
	    UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))
		return false;
	TActorIterator<ARTSFoundation> Base(World);
	if (!Base)
		return false;
	const auto Exit = Base->GetUnitSpawnLocation();
	auto Reachable = [World, Exit](FVector Goal)
	{
		auto* Route = UNavigationSystemV1::FindPathToLocationSynchronously(World, Exit, Goal);
		return Route && Route->IsValid() && !Route->IsPartial();
	};
	const auto& Plan = WorldMap->Layout;
	if (!Reachable(Plan.Relic) || !Reachable(Plan.Headquarters))
		return false;
	for (auto Camp : Plan.Camps)
		if (!Reachable(Camp))
			return false;
	return true;
}
void ARTSGameMode::RecoverWorld(const TCHAR* Reason)
{
	auto* World = GetWorld();
	if (!WorldMap.IsValid())
		return;
	auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
	const int32 Attempt = FMath::Max(0, UGameplayStatics::GetIntOption(OptionsString, TEXT("WorldAttempt"), 0));
	const int32 Seed = WorldMap->ActiveSeed;
	UE_LOG(LogTemp, Warning, TEXT("World startup failed %s seed=%d attempt=%d"), Reason, Seed, Attempt);
	const bool Exhausted = Attempt >= FMath::Clamp(WorldMap->Generation->RetryLimit, 0, 5);
	if (PC)
		PC->SetWorldLoading(true, Exhausted);
	if (Exhausted)
	{
		if (PC)
			SetPause(PC);
		return;
	}
	const auto Options =
	    FString::Printf(TEXT("WorldAttempt=%d?RecoverySeed=%d"), Attempt + 1, Seed == MAX_int32 ? 1 : Seed + 1);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)), true, Options);
}
void ARTSGameMode::StartColony()
{
	auto* World = GetWorld();
	if (WorldMap.IsValid())
	{
		if (!NavigationReady())
		{
			if (World->GetTimeSeconds() - StartupTime >= WorldMap->Generation->NavigationTimeout)
				return RecoverWorld(TEXT("navigation"));
			FTimerHandle Retry;
			World->GetTimerManager().SetTimer(Retry, this, &ARTSGameMode::StartColony, .1f, false);
			return;
		}
		if (auto* Controller = World->GetFirstPlayerController<ARTSPlayerController>())
			Controller->SetWorldLoading(false);
	}
	auto* Session = URTSGameInstance::Get(World);
	const bool UseRelic = !Session || Session->Rules.Relic;
	if (UseRelic)
		SetupRelic();
	if (!TActorIterator<ARTSCrystalNode>(World))
	{
		for (const auto& Spot : CrystalLocations)
			World->SpawnActor<ARTSCrystalNode>(Spot, FRotator::ZeroRotator);
	}
	auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
	for (TActorIterator<ARTSFoundation> It(World); It; ++It)
	{
		if (PC && PC->CanControlActor(*It))
		{
			HomeBase = *It;
			auto* Player = PC->GetPlayerState<ARTSPlayerState>();
			for (int32 Index = 0; Index < InitialCivilians; ++Index)
			{
				if (!It->AddCivilian(Player))
				{
					UE_LOG(LogTemp, Warning, TEXT("RTS Civilians: spawned %d/%d, check housing, worker and exit"),
					       Index, InitialCivilians);
					if (WorldMap.IsValid())
						return RecoverWorld(TEXT("population"));
					break;
				}
			}
			Player->GetGrowth()->Start(*It);
			It->OnDestroyed.AddUniqueDynamic(this, &ARTSGameMode::OnBaseDestroyed);
			break;
		}
	}
	if (WorldMap.IsValid() && (!HomeBase.IsValid() || (UseRelic && !Relic.IsValid())))
		return RecoverWorld(TEXT("base or relic"));
	const URTSUnitDefinition* Soldier = nullptr;
	for (TActorIterator<ARTSFoundation> It(World); It; ++It)
	{
		Soldier = It->FindTrainableUnit(ERTSUnitType::Soldier);
		if (Soldier)
			break;
	}
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Soldier || !Soldier->IsConfigured() || !Nav || !Soldier->Abilities.Contains(ERTSUnitAbility::Attack))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Guard spawn: check soldier definition and navigation"));
		return RecoverWorld(TEXT("soldier"));
	}

	// 独立 PvE 身份，无玩家控制器，也不占用玩家人口。
	auto* Enemy = World->SpawnActor<ARTSPlayerState>();
	if (!Enemy)
		return RecoverWorld(TEXT("enemy"));
	Enemy->InitializePlayerIdentity(MAX_int32, MAX_int32);
	int SpawnedGuards = 0;
	for (const auto& Post : GuardPosts)
	{
		FNavLocation Feet;
		if (!Nav->ProjectPointToNavigation(Post.Location, Feet, FVector(150, 150, 150)))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Guard spawn: no navigation at %s"), *Post.Location.ToString());
			continue;
		}
		const float Height = Soldier->UnitClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		auto* Unit = World->SpawnActor<ARTSUnit>(Soldier->UnitClass, Feet.Location + FVector(0, 0, Height + 2.f),
		                                         FRotator::ZeroRotator);
		if (!Unit)
			continue;
		auto* OwnerInfo = Unit->FindComponentByClass<URTSOwnershipComponent>();
		// 复制运行时配置，避免改写共享的士兵数据资产。
		auto* Stats = DuplicateObject<URTSUnitDefinition>(Soldier, Unit);
		Stats->VisualConfig.Reset();
		Stats->MaxHealth = Post.MaxHealth;
		Stats->AttackRange = 180.f;
		Stats->AttackDamage = Post.Damage;
		if (!OwnerInfo || !Unit->ApplyUnitDefinition(Stats))
		{
			Unit->Destroy();
			continue;
		}
		OwnerInfo->AssignToPlayer(Enemy);
		auto* Guard = NewObject<URTSGuardComponent>(Unit);
		Guard->SightRadius = Post.SightRadius;
		Guard->LeashRadius = FMath::Max(Post.SightRadius, Post.LeashRadius);
		Guard->RegisterComponent();
		++SpawnedGuards;
		Unit->RefreshAppearance();
		UE_LOG(LogTemp, Display, TEXT("RTS Guard spawn: %s HP=%d Damage=%d %s"), *Unit->GetName(), Stats->MaxHealth,
		       Stats->AttackDamage, *Unit->GetActorLocation().ToString());
	}
	if (WorldMap.IsValid())
	{
		if (SpawnedGuards != GuardPosts.Num())
			return RecoverWorld(TEXT("guard"));
		HomeBase->StartBaseIncome();
		UE_LOG(LogTemp, Display, TEXT("World startup ready seed=%d"), WorldMap->ActiveSeed);
	}
	Director->Start(Enemy, HomeBase.Get(), Soldier);
	Victory->Start(PC ? PC->GetPlayerState<ARTSPlayerState>() : nullptr, Director, Relic.Get());
	if (Session && WorldMap.IsValid())
		Session->Ready(this);
}

void ARTSGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	UE_LOG(LogTemp, Display, TEXT("RTS Player joined: %s"), *GetNameSafe(NewPlayer));

	// 为新玩家分配身份
	AssignPlayerIdentity(NewPlayer);
}

void ARTSGameMode::AssignPlayerIdentity(APlayerController* NewPlayer)
{
	// 检查玩家控制器
	if (!IsValid(NewPlayer))
	{
		return;
	}

	// 获取该玩家对应的 PlayerState
	ARTSPlayerState* RTSPlayerState = NewPlayer->GetPlayerState<ARTSPlayerState>();

	if (!IsValid(RTSPlayerState))
	{
		UE_LOG(LogTemp, Error, TEXT("RTS PlayerState missing in GameMode!"));

		return;
	}

	// 观战玩家暂时不参与阵营分配
	if (RTSPlayerState->IsOnlyASpectator())
	{
		return;
	}

	// 已分配身份的玩家无需重复初始化
	if (RTSPlayerState->HasValidIdentity())
	{
		return;
	}

	// 分配玩家席位
	const int32 AssignedSlot = NextPlayerSlot;

	// 当前采用每名玩家独立阵营的规则
	const int32 AssignedTeam = AssignedSlot;

	// 初始化玩家身份
	RTSPlayerState->InitializePlayerIdentity(AssignedSlot, AssignedTeam);

	// 分配成功后更新下一个席位
	if (RTSPlayerState->HasValidIdentity())
	{
		++NextPlayerSlot;
		// 分配初始单位和建筑的归属
		AssignInitialOwnership(RTSPlayerState);
	}
}

void ARTSGameMode::AssignInitialOwnership(ARTSPlayerState* PlayerState)
{
	if (!IsValid(PlayerState) || !PlayerState->HasValidIdentity())
	{
		return;
	}

	// 获取当前玩家的席位
	const int32 PlayerSlot = PlayerState->GetPlayerSlot();

	// 统计成功分配的对象数量
	int32 AssignedCount = 0;

	// 遍历当前世界中的 Actor
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;

		if (!IsValid(Actor))
		{
			continue;
		}

		// 查找归属组件
		URTSOwnershipComponent* Ownership = Actor->FindComponentByClass<URTSOwnershipComponent>();

		// 没有归属组件则跳过
		if (!Ownership)
		{
			continue;
		}

		// 检查初始玩家席位
		if (Ownership->GetInitialPlayerSlot() != PlayerSlot)
		{
			continue;
		}

		// 已有有效归属则跳过
		if (Ownership->HasValidPlayer())
		{
			continue;
		}

		// 判断当前对象是否为需要占用人口的单位
		ARTSUnit* Unit = Cast<ARTSUnit>(Actor);

		// 开局单位也需要遵守人口上限
		if (Unit && (!Unit->GetDefinition() || !PlayerState->HasPopulationSpace(Unit->GetDefinition()->PopulationCost)))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Initial Population: No space for %s"), *Actor->GetName());

			continue;
		}

		// 为该对象分配玩家
		Ownership->AssignToPlayer(PlayerState);

		// 确认归属分配成功
		if (Ownership->IsOwnedByPlayer(PlayerState))
		{
			++AssignedCount;

			// 只有 RTS 单位需要登记人口
			if (Unit)
			{
				if (!PlayerState->RegisterPopulationUnit(Unit))
				{
					UE_LOG(LogTemp, Warning,
					       TEXT("RTS Initial Population: "
					            "Registration failed for %s"),
					       *Unit->GetName());
				}
			}
		}
	}

	UE_LOG(LogTemp, Display, TEXT("RTS Initial Ownership: Slot=%d, Assigned=%d"), PlayerSlot, AssignedCount);
}
