#include "RTSSession.h"
#include "RTSGameMode.h"
#include "RTSVictory.h"
#include "RTSThreatDirector.h"
#include "Player/RTSPlayerController.h"
#include "World/RTSWorldMap.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/SWidget.h"

bool FRTSGameRules::Valid() const
{
	return !Colony.TrimStartAndEnd().IsEmpty() && Colony.Len() <= 32 && Seed > 0 && Start >= 0 && Start <= 2 &&
	       Difficulty >= 0 && Difficulty <= 3 && Hostility >= 0 && Hostility <= 3 && Initial >= 0 && Initial <= 2 &&
	       Resources >= 0 && Resources <= 2 && Type <= ERTSMapType::Mountains && (Endless || Mask());
}
float FRTSGameRules::Budget() const
{
	constexpr float D[] = {.6f, 1, 1.3f, 1.6f}, H[] = {0, .75f, 1, 1.25f};
	return D[Difficulty] * H[Hostility];
}
float FRTSGameRules::Recovery() const
{
	constexpr float D[] = {.7f, 1, 1.25f, 1.5f};
	return D[Difficulty];
}
float FRTSGameRules::Spacing() const
{
	constexpr float D[] = {1.5f, 1, .85f, .7f};
	return D[Difficulty];
}
float FRTSGameRules::Crisis() const
{
	constexpr float D[] = {.7f, 1, 1.35f, 1.7f};
	return D[Difficulty];
}
int FRTSGameRules::FirstAttack() const
{
	constexpr int D[] = {480, 300, 240, 180};
	return D[Difficulty];
}
URTSGameInstance* URTSGameInstance::Get(const UWorld* W)
{
	return W ? Cast<URTSGameInstance>(W->GetGameInstance()) : nullptr;
}
bool URTSGameInstance::Allowed(const UWorld* W, int Route)
{
	auto* S = Get(W);
	return !S || S->Rules.Enabled(Route);
}
void URTSGameInstance::Start(FRTSGameRules NewRules, bool Load)
{
	if (!NewRules.Valid())
	{
		Notice = TEXT("请检查名称、种子和胜利条件");
		Show(ERTSMenu::Setup);
		return;
	}
	Detach();
	if (!Load)
	{
		Saves()->Reset();
	}
	Rules = NewRules;
	Configured = true;
	Running = false;
	Speed = 1;
	Tactical = false;
	Notice.Reset();
	UGameplayStatics::OpenLevel(this, TEXT("/Game/RTS/Maps/RTSWorld"), true);
}
void URTSGameInstance::Ready(ARTSGameMode* Game)
{
	auto* Map = Game->WorldMap.Get();
	Rules.Seed = Map->ActiveSeed;
	Rules.Type = Map->Layout.Type;

	Started = GetWorld()->GetTimeSeconds();
	for (int i = 0; i < 4; i++)
		if (Rules.Enabled(i))
		{
			Game->Victory->Tracked = ERTSRoute(i);
			break;
		}
	const bool Loading = Saves()->Loading();
	if (Loading && !Saves()->Restore(Game))
	{
		Notice = TEXT("无法恢复此存档");
		Home();
		return;
	}
	Running = true;
	Saves()->RequestPreview();
	Warned = Game->Director->Warning();
	InCrisis = Game->Director->Crisis;
	Researched = Game->Victory->TechCount;
	ApplyPause();
}
double URTSGameInstance::Time() const
{
	return FMath::Max(0., GetWorld()->GetTimeSeconds() - Started);
}
void URTSGameInstance::Detach()
{
	if (Panel && GetGameViewportClient())
		GetGameViewportClient()->RemoveViewportWidgetContent(Panel.ToSharedRef());
	Panel.Reset();
	Open = false;
	Rebinding = FKey();
	Confirm = nullptr;
}
void URTSGameInstance::Show(ERTSMenu Next)
{
	auto* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !GetGameViewportClient())
		return;
	if (Panel)
		GetGameViewportClient()->RemoveViewportWidgetContent(Panel.ToSharedRef());
	if (Running && !Open)
		Saves()->RequestPreview();
	if (Next == ERTSMenu::Load && Page != Next)
		SlotFilter = 0;
	Open = true;
	Page = Next;
	if (Running)
		ApplyPause();
	Panel = MakePanel();
	PC->SetShowMouseCursor(true);
	GetGameViewportClient()->AddViewportWidgetContent(Panel.ToSharedRef(), 150);
	PC->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Panel));
}
void URTSGameInstance::Close()
{
	Detach();
	Notice.Reset();
	if (auto* PC = GetWorld()->GetFirstPlayerController())
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	ApplyPause();
}
void URTSGameInstance::Home()
{
	Detach();
	Running = false;
	Configured = false;
	Tactical = false;
	Speed = 1;
	Rules = FRTSGameRules();
	Saves()->Reset();
	UGameplayStatics::OpenLevel(this, TEXT("/Game/RTS/Maps/RTSMenu"), true);
}
void URTSGameInstance::Escape()
{
	Notice.Reset();
	Rebinding = FKey();
	if (!Open)
	{
		Show(ERTSMenu::Pause);
		return;
	}
	if (Page == ERTSMenu::Pause)
		Close();
	else if (Page == ERTSMenu::Keys)
		Show(ERTSMenu::Settings);
	else
		Show(Running ? ERTSMenu::Pause : ERTSMenu::Home);
}
void URTSGameInstance::ApplyPause()
{
	UGameplayStatics::SetGlobalTimeDilation(this, Speed);
	const bool Stop = Open || Tactical;
	// 战术暂停仍需更新视角和建造光标。菜单打开时只处理 UI。
	const bool Planning = Tactical && !Open;
	if (auto* PC = GetWorld()->GetFirstPlayerController<ARTSPlayerController>())
		PC->bShouldPerformFullTickWhenPaused = Planning;
	GetWorld()->bIsCameraMoveableWhenPaused = Planning;
	if (UGameplayStatics::IsGamePaused(this) != Stop)
		UGameplayStatics::SetGamePaused(this, Stop);
}
void URTSGameInstance::Rate(int Value)
{
	if (!Running || Open)
		return;
	Tactical = Value == 0;
	if (!Tactical)
		Speed = FMath::Clamp(Value, 1, 3);
	ApplyPause();
}
void URTSGameInstance::CheckEvents()
{
	auto* G = GetWorld()->GetAuthGameMode<ARTSGameMode>();
	if (!G)
		return;
	auto* Pref = Settings();
	const bool Warning = G->Director->Warning() || G->IsBaseUnderAttack();
	const int Tech = G->Victory->TechCount;
	if (Warning && !Warned && Pref->WarningAction)
		Rate(Pref->WarningAction == 1 ? 1 : 0);
	if ((Pref->PauseResearch && Tech > Researched) || (Pref->PauseCrisis && G->Director->Crisis && !InCrisis))
		Rate(0);
	Researched = Tech;
	Warned = Warning;
	InCrisis = G->Director->Crisis;
}
void URTSGameInstance::SaveNow(FString Kind, FString Name)
{
	if (Kind == TEXT("Quick") && FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
	{
		Saves()->RequestPreview();
		auto* Client = GetGameViewportClient();
		if (Client)
		{
			auto Handle = MakeShared<FDelegateHandle>();
			*Handle = Client->OnDrawn().AddWeakLambda(
			    this,
			    [this, Handle, Client]()
			    {
				    Client->OnDrawn().Remove(*Handle);
				    if (!Running)
					    return;
				    bool OK = Saves()->Save(TEXT("Quick"));
				    if (auto* PC = GetWorld()->GetFirstPlayerController<ARTSPlayerController>())
					    PC->ShowFeedback(FText::FromString(OK ? FString(TEXT("已保存")) : Saves()->Error));
			    });
			return;
		}
	}
	bool OK = Saves()->Save(Kind, Name);
	auto Msg = OK ? FString(TEXT("已保存")) : Saves()->Error;
	if (Open)
	{
		Notice = Msg;
		Show(Page);
	}
	else if (auto* PC = GetWorld()->GetFirstPlayerController<ARTSPlayerController>())
		PC->ShowFeedback(FText::FromString(Msg));
}
void URTSGameInstance::QuickLoad()
{
	if (Saves()->Load(TEXT("Quick")))
		return;
	if (auto* PC = GetWorld()->GetFirstPlayerController<ARTSPlayerController>())
		PC->ShowFeedback(FText::FromString(TEXT("无可用快速存档")));
}
TArray<TPair<FKey, FString>> URTSSettingsSubsystem::Actions()
{
	return {{EKeys::SpaceBar, TEXT("战术暂停")},
	        {EKeys::F5, TEXT("快速保存")},
	        {EKeys::F9, TEXT("快速读取")},
	        {EKeys::K, TEXT("科技")},
	        {EKeys::B, TEXT("建造")},
	        {EKeys::U, TEXT("升级")},
	        {EKeys::J, TEXT("撤回研究员")},
	        {EKeys::P, TEXT("种植机")},
	        {EKeys::R, TEXT("退役")},
	        {EKeys::Delete, TEXT("拆除")},
	        {EKeys::One, TEXT("建造 1")},
	        {EKeys::Two, TEXT("建造 2")},
	        {EKeys::Three, TEXT("建造 3")},
	        {EKeys::Four, TEXT("建造 4")},
	        {EKeys::Five, TEXT("建造 5")},
	        {EKeys::Six, TEXT("建造 6")}};
}
FKey URTSSettingsSubsystem::Key(FKey Default) const
{
	auto* Value = Keys.Find(Default.GetFName());
	return Value ? FKey(*Value) : Default;
}
bool URTSSettingsSubsystem::ChangeKey(FKey Default, FKey Next)
{
	if (!Next.IsValid() || Next.IsMouseButton() || Next.IsGamepadKey() || Next.IsModifierKey() ||
	    Next == EKeys::Escape || Next == EKeys::W || Next == EKeys::A || Next == EKeys::S || Next == EKeys::D)
		return false;
	for (auto Pair : Actions())
		if (Pair.Key != Default && Key(Pair.Key) == Next)
			return false;
	Keys.Add(Default.GetFName(), Next.GetFName());
	SaveConfig();
	return true;
}
