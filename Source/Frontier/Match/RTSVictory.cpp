#include "RTSVictory.h"
#include "Match/RTSSession.h"
#include "RTSGameMode.h"
#include "RTSRelic.h"
#include "RTSThreatDirector.h"
#include "RTSPlayerState.h"
#include "RTSPopulationGrowthComponent.h"
#include "Buildings/RTSIncomeComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSResearchLab.h"
#include "Combat/RTSHealthComponent.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
using Route = ERTSRoute;
using Tech = ERTSTech;
using Bill18 = FRTSBundle;
URTSVictoryRules::URTSVictoryRules()
{
	auto Add = [&](const TCHAR* Title, Tech Need, Bill18 Cost, int Time)
	{
		auto& M = Modules.AddDefaulted_GetRef();
		M.Name = Title;
		M.Tech = Need;
		M.Materials = Cost;
		M.Seconds = Time;
	};
	Add(TEXT("舰体框架"), Tech::Spaceport, Bill18(0, 40, 0, 0, 0, 15), 45);
	Add(TEXT("推进系统"), Tech::Propulsion, Bill18(0, 0, 0, 0, 0, 15, 0, 35), 40);
	Add(TEXT("导航计算机"), Tech::Navigation, Bill18(0, 0, 0, 0, 10, 0, 12), 30);
	Add(TEXT("生命维持"), Tech::LifeSupport, Bill18(0, 0, 10, 40), 30);
	Add(TEXT("能源核心"), Tech::Fusion, Bill18(0, 0, 0, 0, 15, 10, 10), 45);
	Add(TEXT("冬眠舱"), Tech::Cryonics, Bill18(0, 25, 12), 35);
}
bool URTSVictoryRules::Valid() const
{
	if (Modules.Num() != 6 || !LaunchCost.Valid() || LaunchFood < 0 || LaunchSeconds < 1 || ExperimentSeconds < 1 ||
	    SettlementSeconds < 1 || DecodeSeconds < 1 || Grace < 1 || Population < 1 || Housing < 1 || Technologies < 1)
		return false;
	for (const auto& M : Modules)
		if (M.Tech >= Tech::None || M.Name.IsEmpty() || !M.Materials.Valid() || M.Seconds < 1)
			return false;
	return true;
}
void ARTSMonument::Configure(const TCHAR* Title, Tech Need, FRTSBundle Cost, int Width, FLinearColor Color)
{
	NameText = Title;
	Unlock = Need;
	BuildCost = Cost.Ore;
	Materials = Cost;
	Size = FVector2D(Width, Width);
	BuildSeconds = 45;
	Health->SetDefaultHealth(950);
	Part(TEXT("Platform"), {0, 0, 25}, FVector(Width - 8, Width - 8, 50), {.05f, .12f, .18f});
	Part(TEXT("Hub"), {0, 0, 110}, FVector(Width * .48f, Width * .48f, 125), Color);
	for (int i = 0; i < 4; i++)
		Part(*FString::Printf(TEXT("Pylon%d"), i),
		     FVector((i % 2 ? 1 : -1) * Width * .35f, (i < 2 ? 1 : -1) * Width * .35f, 130), {28, 28, 170}, Color);
}
ARTSSpaceport::ARTSSpaceport()
{
	Configure(TEXT("航天发射场"), Tech::Spaceport, FRTSBundle(120, 30, 12, 0, 0, 8), 340, {.1f, .5f, .74f});
	Part(TEXT("LaunchTower"), {0, 0, 275}, {75, 75, 240}, {.85f, .93f, 1});
}
ARTSObservatory::ARTSObservatory()
{
	Configure(TEXT("遗迹研究站"), Tech::Archaeology, FRTSBundle(70, 12, 6, 0, 0, 0, 3), 200, {.17f, .9f, .66f});
	Watts = 15;
}
ARTSAscender::ARTSAscender()
{
	Configure(TEXT("飞升核心"), Tech::Ascender, FRTSBundle(140, 25, 15, 0, 20, 15, 15), 300, {.58f, .27f, .94f});
	Part(TEXT("Emitter"), {0, 0, 255}, {95, 95, 125}, {.8f, .45f, 1});
}
URTSVictory::URTSVictory()
{
	static ConstructorHelpers::FObjectFinderOptional<URTSVictoryRules> Asset(
	    TEXT("/Game/RTS/Data/DA_Victory.DA_Victory"));
	Rules = Asset.Get();
}
void URTSVictory::Start(ARTSPlayerState* P, URTSThreatDirector* Enemy, ARTSRelic* Point)
{
	if (!P || !Enemy || !GetOwner()->HasAuthority())
		return;
	if (!Rules || !Rules->Valid())
		Rules = GetMutableDefault<URTSVictoryRules>();
	Player = P;
	Director = Enemy;
	Relic = Point;
	Survey();
	GetWorld()->GetTimerManager().SetTimer(Clock, this, &URTSVictory::TickSecond, 1, true);
}
void URTSVictory::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorld()->GetTimerManager().ClearTimer(Clock);
	Super::EndPlay(Reason);
}
const TCHAR* URTSVictory::Name(Route Path)
{
	static const TCHAR* Names[] = {TEXT("军事征服"), TEXT("星际撤离"), TEXT("科技飞升"), TEXT("永久定居"),
	                               TEXT("战略目标")};
	return Names[int(Path)];
}
int URTSVictory::Duration(Route Path) const
{
	switch (Path)
	{
	case Route::Launch:
		return Rules->LaunchSeconds;
	case Route::Ascension:
		return Rules->ExperimentSeconds;
	case Route::Settlement:
		return Rules->SettlementSeconds;
	default:
		return 0;
	}
}
void URTSVictory::Notify(const FString& Text) const
{
	if (Player.IsValid())
		Player->OnBuildFeedback.Broadcast(FText::FromString(Text));
}
void URTSVictory::Captured()
{
	if (Director.IsValid())
		Director->NextCounter = GetWorld()->GetTimeSeconds() + 90;
	Notify(TEXT("已控制遗迹 · 科研 +2/s"));
}
bool URTSVictory::BuildingAllowed(const ARTSConstructionSite* Type, FVector At, FString& Reason) const
{
	if (!Type->IsA<ARTSMonument>())
		return true;
	for (TActorIterator<ARTSMonument> It(GetWorld()); It; ++It)
		if (It->IsA(Type->GetClass()) && It->BelongsTo(Player.Get()))
		{
			Reason = TEXT("该工程已存在");
			return false;
		}
	if (Type->IsA<ARTSObservatory>() &&
	    (!Relic.IsValid() || !Relic->Controlled || FVector::Dist2D(At, Relic->GetActorLocation()) > 1400))
	{
		Reason = TEXT("需控制遗迹并在其 14 米内建造");
		return false;
	}
	if (Type->IsA<ARTSAscender>() && Decoded < Rules->DecodeSeconds)
	{
		Reason = TEXT("需完成遗迹解析");
		return false;
	}
	return true;
}
void URTSVictory::Survey()
{
	auto* P = Player.Get();
	auto* R = P->GetResearch();
	Peak = FMath::Max(Peak, P->GetTotalPopulation());
	TechCount = 0;
	for (int i = 1; i < int(Tech::None); i++)
		TechCount += R->Has(Tech(i));
	bool Foundry = false, Pump = false, Parts = false, Alloy = false, Circuit = false;
	ARTSSpaceport* Current = nullptr;
	Station.Reset();
	Core.Reset();
	for (TActorIterator<ARTSConstructionSite> It(GetWorld()); It; ++It)
	{
		if (!It->IsBuilt() || !It->BelongsTo(P))
			continue;
		if (auto* A = Cast<ARTSSpaceport>(*It))
			Current = A;
		if (auto* A = Cast<ARTSObservatory>(*It))
			Station = A;
		if (auto* A = Cast<ARTSAscender>(*It))
			Core = A;
		auto* Line = It->GetProduction();
		if (!Line || Line->IsPaused() || !Line->Recipe() || !Line->IsIncomeActive() || !P->CanPay(Line->Inputs()))
			continue;
		if (It->IsA<ARTSWorkplace>() && !It->Automated && !CastChecked<ARTSWorkplace>(*It)->Staff())
			continue;
		auto Out = Line->Outputs();
		Foundry |= Out.Metal > 0;
		Pump |= Out.Water > 0;
		Parts |= Out.Parts > 0;
		Alloy |= Out.Alloy > 0;
		Circuit |= Out.Circuit > 0;
	}
	Industry = Foundry && Pump && Parts;
	Advanced = Alloy && Circuit;
	if (Port.IsStale() || Port.Get() != Current)
	{
		if (Job != INDEX_NONE || Modules.Num())
		{
			Job = INDEX_NONE;
			Remaining = 0;
			Modules.Remove(0);
			Notify(TEXT("发射场损毁 · 需重建舰体"));
		}
		Port = Current;
	}
	Held = Relic.IsValid() && Relic->Controlled;
	R->RelicBonus = Held ? 2 : 0;
	WaveCount = Director->WaveCount();
}
AActor* URTSVictory::Focus(Route Path) const
{
	if (Path == Route::Conquest && Director.IsValid())
		return Director->HQ.Get();
	if (Path == Route::Launch)
		return Port.Get();
	if (Path == Route::Ascension)
		return Relic.Get();
	return nullptr;
}
FString URTSVictory::Summary(Route Path) const
{
	if (Active == Path && Active != Route::None)
		return FString::Printf(TEXT("%s  %02d:%02d"), Name(Path), (Duration(Path) - Elapsed) / 60,
		                       (Duration(Path) - Elapsed) % 60);
	if (Path == Won && Won != Route::None)
		return FString(Name(Path)) + TEXT("  ✓");
	if (Path == Route::Launch)
		return FString::Printf(TEXT("舰船  %d / 6"), Modules.Num());
	if (Path == Route::Ascension)
		return FString::Printf(TEXT("解析  %.0f%%"), 100 * Decoded / Rules->DecodeSeconds);
	if (Path == Route::Settlement && Player.IsValid())
		return FString::Printf(TEXT("定居  %d / %d"), Player->GetTotalPopulation(), Rules->Population);
	return Name(Path);
}
TArray<FRTSGoalLine> URTSVictory::Goals(Route Path) const
{
	TArray<FRTSGoalLine> Lines;
	auto* P = Player.Get();
	if (!P || !Director.IsValid())
		return Lines;
	auto* R = P->GetResearch();
	auto Grid = P->Grid();
	auto Add = [&](FString Title, FString Detail, bool Done, int Module = INDEX_NONE)
	{ Lines.Add(FRTSGoalLine{Title, Detail, Done, Module}); };
	auto Need = [&](Tech T) { Add(R->Row(T).Title, TEXT("科技星图"), R->Has(T)); };
	auto Count = [&](const TCHAR* Title, int Value, int Goal)
	{ Add(Title, FString::Printf(TEXT("%d / %d"), Value, Goal), Value >= Goal); };
	if (Path == Route::Conquest)
	{
		int Camps = Director->CampCount();
		Add(TEXT("外围营地"), FString::Printf(TEXT("剩余 %d   ·   可选，每摧毁一座削弱指挥中心 350 生命"), Camps),
		    !Camps);
		int Towers = Director->Towers.FilterByPredicate([](auto W) { return W.IsValid(); }).Num();
		Add(TEXT("防御塔"), FString::Printf(TEXT("剩余 %d   ·   可选，射程 9.4 米"), Towers), !Towers);
		auto* HQ = Director->HQ.Get();
		Add(TEXT("敌方指挥中心"),
		    HQ ? FString::Printf(TEXT("生命 %d / %d   ·   摧毁即可获胜"), HQ->HP->GetHealth(), HQ->HP->GetMaxHealth())
		       : FString(TEXT("已摧毁")),
		    !HQ);
	}
	else if (Path == Route::Launch)
	{
		Add(TEXT("航天发射场"), TEXT("航天工程  ·  工人建造"), Port.IsValid());
		for (int i = 0; i < Rules->Modules.Num(); ++i)
		{
			const auto& M = Rules->Modules[i];
			FString Info = Modules.Contains(i) ? TEXT("已装配")
			               : Job == i          ? FString::Printf(TEXT("制造中   %d 秒"), Remaining)
			               : !R->Has(M.Tech)   ? TEXT("需研究  ") + R->Row(M.Tech).Title
			                                   : M.Materials.Describe();
			Add(M.Name, Info, Modules.Contains(i), i);
		}
		Add(TEXT("发射储备"),
		    Rules->LaunchCost.Describe() +
		        FString::Printf(TEXT("   食物 %d   额外电力 80   ·   星际航行"), Rules->LaunchFood),
		    Active == Path || (R->Has(Tech::Launch) && P->CanPay(Rules->LaunchCost) &&
		                       P->GetGrowth()->GetFood() >= Rules->LaunchFood && Grid.Supply >= Grid.Demand + 80));
	}
	else if (Path == Route::Ascension)
	{
		Add(TEXT("远古遗迹"), TEXT("驻军占领 20 秒   ·   科研 +2/s"), Held);
		Add(TEXT("遗迹研究站"), TEXT("遗迹勘探   ·   遗迹 14 米内"), Station.IsValid());
		Need(Tech::Decoding);
		Count(TEXT("遗迹解析"), int(Decoded), Rules->DecodeSeconds);
		Add(TEXT("飞升核心"), TEXT("完成解析并研究飞升工程"), Core.IsValid());
		Need(Tech::Upload);
		Count(TEXT("科研人员"), R->Staff(), 3);
		Add(TEXT("实验供应"), TEXT("额外电力 100   ·   每 30 秒消耗 2 晶矿"),
		    Grid.Supply >= Grid.Demand + (Active == Path ? 0 : 100) && P->CanPay(Bill18(0, 0, 0, 0, 2)));
	}
	else if (Path == Route::Settlement)
	{
		Need(Tech::Arcology);
		Count(TEXT("总人口"), P->GetTotalPopulation(), Rules->Population);
		Count(TEXT("住房容量"), P->GetPopulationCap(), Rules->Housing);
		Count(TEXT("十分钟口粮"), int(P->GetGrowth()->GetFood()), P->GetTotalPopulation() * 10);
		Count(TEXT("电力供给"), Grid.Supply, FMath::CeilToInt(Grid.Demand * 1.2f));
		Add(TEXT("基础工业"), TEXT("运行冶炼、取水与配件产线"), Industry);
		Add(TEXT("高级工业"), TEXT("运行合金和电路产线"), Advanced);
		Count(TEXT("已研究科技"), TechCount, Rules->Technologies);
	}
	return Lines;
}
void URTSVictory::UpdateLoad()
{
	if (Player.IsValid())
		Player->ProjectLoad = (Job >= 0 ? 25 : 0) + (Active == Route::Launch      ? 80
		                                             : Active == Route::Ascension ? 100 + (Fault > 0 ? 35 : 0)
		                                                                          : 0);
}
void URTSVictory::Act(Route Path, int Module)
{
	auto* P = Player.Get();
	if (!URTSGameInstance::Allowed(GetWorld(), int(Path)) || !P || !Director.IsValid() || Path >= Route::None ||
	    Won != Route::None || GetOwner<ARTSGameMode>()->GetBattleResult() != ERTSBattleResult::InProgress)
		return;
	Survey();
	auto* R = P->GetResearch();
	if (Module >= 0)
	{
		if (Path != Route::Launch || !Rules->Modules.IsValidIndex(Module) || Modules.Contains(Module))
			return;
		const auto& Plan = Rules->Modules[Module];
		if (!Port.IsValid())
			return Notify(TEXT("需要发射场"));
		if (Job >= 0)
			return Notify(TEXT("发射场正在制造"));
		if (!R->Has(Plan.Tech))
			return Notify(TEXT("需研究 ") + R->Row(Plan.Tech).Title);
		if (!P->Spend(Plan.Materials))
			return Notify(TEXT("缺少 ") + P->Missing(Plan.Materials).Describe());
		Job = Module;
		Remaining = FMath::CeilToInt(Plan.Seconds * (R->Has(Tech::Assembly) ? .7f : 1.f));
		UpdateLoad();
		return;
	}
	if (Path == Route::Conquest)
		return;
	if (Active == Path)
	{
		ResetCrisis(true);
		return;
	}
	if (Active != Route::None)
		return Notify(TEXT("已有终局计划正在执行"));
	auto Lines = Goals(Path);
	if (Lines.IsEmpty())
		return;
	for (const auto& Line : Lines)
		if (!Line.Done)
			return Notify(TEXT("尚缺 ") + Line.Name);
	if (Path == Route::Launch)
	{
		if (!P->Spend(Rules->LaunchCost))
			return;
		if (!P->GetGrowth()->Consume(Rules->LaunchFood))
		{
			P->Refund(Rules->LaunchCost);
			return;
		}
		Protected = Port.Get();
	}
	else if (Path == Route::Ascension)
		Protected = Core.Get();
	Tracked = Active = Path;
	Director->Crisis = true;
	Elapsed = Shortage = NextWave = Fault = 0;
	NextFault = 90;
	Problem.Reset();
	UpdateLoad();
	Notify(FString(Name(Path)) + TEXT(" · 已启动"));
}
void URTSVictory::ResetCrisis(bool Failed)
{
	if (Failed && Active == Route::Ascension)
		Decoded *= .8f;
	Active = Route::None;
	Elapsed = Shortage = Fault = 0;
	Problem.Reset();
	Protected.Reset();
	UpdateLoad();
	Director->StandDown();
	if (Failed)
		Notify(TEXT("计划中断 · 可重新准备"));
}
void URTSVictory::TickSecond()
{
	if (!Player.IsValid() || !Director.IsValid() ||
	    GetOwner<ARTSGameMode>()->GetBattleResult() != ERTSBattleResult::InProgress)
		return;
	Survey();
	auto* P = Player.Get();
	auto* R = P->GetResearch();
	bool Power = P->Grid().Factor() >= 1;
	if (Job >= 0 && Power && --Remaining <= 0)
	{
		Modules.Add(Job);
		Notify(Rules->Modules[Job].Name + TEXT(" · 完工"));
		Job = INDEX_NONE;
		UpdateLoad();
	}
	if (Held && Station.IsValid() && R->Has(Tech::Decoding) && R->Staff() > 0 && Power &&
	    Decoded < Rules->DecodeSeconds)
	{
		Decoded = FMath::Min(float(Rules->DecodeSeconds), Decoded + (R->Has(Tech::Resonance) ? 1.5f : 1.f));
		if (Decoded >= Rules->DecodeSeconds)
			Notify(TEXT("遗迹解析完成"));
	}
	if (Active == Route::None)
		return;
	if ((Active != Route::Settlement && !Protected.IsValid()) || (Active == Route::Ascension && !Station.IsValid()))
		return ResetCrisis(true);
	if (Active == Route::Ascension && Elapsed >= NextFault)
	{
		Fault = 12;
		NextFault += 90;
		Notify(TEXT("实验过载 · 额外电力 35"));
		UpdateLoad();
	}
	Problem.Reset();
	if (Active == Route::Settlement)
	{
		for (auto& Line : Goals(Active))
			if (!Line.Done)
			{
				Problem = Line.Name;
				break;
			}
	}
	else if (Active == Route::Ascension && (!Held || R->Staff() < 3))
		Problem = Held ? TEXT("科研人员不足") : TEXT("失去遗迹");
	else if (P->Grid().Factor() < 1)
		Problem = TEXT("供电不足");
	else if (Active == Route::Ascension && Elapsed % 30 == 0 && !P->Spend(Bill18(0, 0, 0, 0, 2)))
		Problem = TEXT("晶矿不足");
	if (Fault > 0 && --Fault == 0)
		UpdateLoad();
	if (!Problem.IsEmpty())
	{
		if (++Shortage == 1)
			Notify(Problem);
		if (Shortage >= Rules->Grace + (Active == Route::Settlement && R->Has(Tech::Resilience) ? 30 : 0))
			ResetCrisis(true);
		return;
	}
	Shortage = 0;
	if (Elapsed >= NextWave)
	{
		int Stage = Elapsed * 3 / Duration(Active);
		bool Counter = Active == Route::Ascension && Elapsed % 120 == 60;
		AActor* Goal = Counter ? static_cast<AActor*>(Relic.Get()) : Protected.Get();
		if (Active == Route::Settlement || (Active == Route::Launch && Elapsed % 120 == 60))
		{
			Goal = Director->ChooseGoal(Active == Route::Settlement && Elapsed % 120 == 0 ? ERTSObjective::Raid
			                                                                              : ERTSObjective::Sabotage,
			                            Director->Rules->Borders[0]);
		}
		if (Director->Reinforce(Goal, Stage, Counter))
		{
			NextWave = Elapsed + 60;
			if (Stage == 2 && Active == Route::Settlement)
				Director->Reinforce(Director->Home.Get(), Stage);
		}
		else
			NextWave = Elapsed + 5;
	}
	if (++Elapsed >= Duration(Active))
		Win(Active);
}
void URTSVictory::Conquered()
{
	if (Player.IsValid() && URTSGameInstance::Allowed(GetWorld(), 0))
		Win(Route::Conquest);
}
FString URTSVictory::Ending() const
{
	switch (Won)
	{
	case Route::Conquest:
		return TEXT("敌军指挥中心陷落，前线终于沉寂。");
	case Route::Launch:
		return TEXT("飞船越过大气层，驶向下一颗恒星。");
	case Route::Ascension:
		return TEXT("意识上传完成，遗迹中的信号有了回应。");
	case Route::Settlement:
		return TEXT("殖民地经受住围攻，成为永久家园。");
	default:
		return TEXT("我方基地已被摧毁");
	}
}
void URTSVictory::Win(Route Path)
{
	auto* Mode = GetOwner<ARTSGameMode>();
	if (Won != Route::None || Mode->GetBattleResult() != ERTSBattleResult::InProgress)
		return;
	Survey();
	Won = Tracked = Path;
	if (Active != Route::None)
		ResetCrisis(false);
	auto* Session = URTSGameInstance::Get(GetWorld());
	int Time = int(Session && Session->Running ? Session->Time() : GetWorld()->GetTimeSeconds());
	int Points = (Time <= 3600 ? 1 : 0) + (Peak >= 30 ? 1 : 0) + (TechCount >= 35 ? 1 : 0) +
	             (Director->CampCount() == 0 ? 1 : 0);
	Record = FString::Printf(TEXT("%s   %s   ·   人口峰值 %d   科技 %d   袭击 %d"), Name(Path),
	                         Points >= 3   ? TEXT("S")
	                         : Points == 2 ? TEXT("A")
	                         : Points == 1 ? TEXT("B")
	                                       : TEXT("C"),
	                         Peak, TechCount, WaveCount);
	Mode->FinishBattle(ERTSBattleResult::Victory);
}
