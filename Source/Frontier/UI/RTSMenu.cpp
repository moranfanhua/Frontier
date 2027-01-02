#include "Match/RTSSession.h"
#include "Match/RTSVictory.h"
#include "Player/RTSPlayerController.h"
#include "Engine/Texture2D.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateColorBrush.h"
#include "UObject/StrongObjectPtr.h"

namespace FrontierMenu
{
using Page = ERTSMenu;
using Widget = TSharedRef<SWidget>;
using Color = FLinearColor;
using Work = TFunction<void()>;
const Color Ink(.005f, .011f, .021f), Card(.012f, .027f, .044f), Soft(.033f, .067f, .09f), Muted(.38f, .54f, .64f),
    White(.87f, .94f, .98f), Mint(.09f, .82f, .7f), Amber(1.f, .61f, .19f);
const TCHAR* Types[] = {TEXT("随机"), TEXT("平原"), TEXT("峡谷"), TEXT("湖泊"),
                        TEXT("森林"), TEXT("盆地"), TEXT("群山")};
Widget Text(FString Value, int Size = 17, Color Tint = White)
{
	return SNew(STextBlock)
	    .Text(FText::FromString(Value))
	    .ColorAndOpacity(Tint)
	    .Font(FCoreStyle::GetDefaultFontStyle("Regular", Size));
}
Widget Box(Widget Content, float Width, float Height)
{
	return SNew(SBox).WidthOverride(Width).HeightOverride(Height).VAlign(VAlign_Center)[Content];
}
Widget Fill(Widget Content, Color Tint, FMargin Pad = FMargin(0))
{
	return SNew(SBorder)
	    .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
	    .BorderBackgroundColor(Tint)
	    .Padding(Pad)[Content];
}
Widget Button(FString Label, Work Fn, float Width = 160, float Height = 42, bool Main = false, bool Active = true)
{
	static const FButtonStyle Secondary = FButtonStyle()
	                                          .SetNormal(FSlateColorBrush(Soft))
	                                          .SetHovered(FSlateColorBrush(Color(.052f, .145f, .18f)))
	                                          .SetPressed(FSlateColorBrush(Card))
	                                          .SetDisabled(FSlateColorBrush(Card));
	static const FButtonStyle Primary = FButtonStyle()
	                                        .SetNormal(FSlateColorBrush(Mint))
	                                        .SetHovered(FSlateColorBrush(Color(.3f, .97f, .86f)))
	                                        .SetPressed(FSlateColorBrush(Muted));
	return SNew(SBox).WidthOverride(Width).HeightOverride(Height)[SNew(SButton)
	                                                                  .ButtonStyle(Main ? &Primary : &Secondary)
	                                                                  .IsEnabled(Active)
	                                                                  .HAlign(HAlign_Center)
	                                                                  .VAlign(VAlign_Center)
	                                                                  .ContentPadding(0)

	                                                                  .OnClicked_Lambda(
	                                                                      [Fn]()
	                                                                      {
		                                                                      Fn();
		                                                                      return FReply::Handled();
	                                                                      })[Text(Label, 16,
	                                                                              Main     ? Ink
	                                                                              : Active ? White
	                                                                                       : Muted)]];
}
void Row(TSharedRef<SVerticalBox> V, Widget Child, float Gap = 6)
{
	V->AddSlot().AutoHeight().Padding(0, 0, 0, Gap)[Child];
}
void Cell(TSharedRef<SHorizontalBox> H, Widget Child, float Gap = 8)
{
	H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Gap, 0)[Child];
}
class SSessionPanel : public SCompoundWidget
{
	URTSGameInstance* S = nullptr;
	TArray<TStrongObjectPtr<UTexture2D>> Images;
	TArray<TSharedPtr<FSlateBrush>> Brushes;
	FString Title;

public:
	SLATE_BEGIN_ARGS(SSessionPanel)
	{
	}
	SLATE_END_ARGS()
	bool SupportsKeyboardFocus() const override
	{
		return true;
	}
	FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override
	{
		auto K = Event.GetKey();
		if (S->Rebinding.IsValid())
		{
			if (K != EKeys::Escape)
			{
				bool Ok = S->Settings()->ChangeKey(S->Rebinding, K);
				if (Ok)
					if (auto* PC = S->GetWorld()->GetFirstPlayerController<ARTSPlayerController>())
						PC->BindSessionKeys();
				S->Notice = Ok ? TEXT("") : TEXT("此按键已占用");
			}
			S->Rebinding = FKey();
			S->Show(Page::Keys);
			return FReply::Handled();
		}
		if (K == EKeys::Escape)
		{
			S->Escape();
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}
	Widget Picture(int W, int H, const TArray<uint8>& RGBA, float Width, float Height)
	{
		if (!FApp::CanEverRender() || RGBA.Num() != W * H * 4)
			return Box(Fill(SNullWidget::NullWidget, Soft), Width, Height);
		auto* Tex = UTexture2D::CreateTransient(W, H, PF_R8G8B8A8, NAME_None,
		                                        TConstArrayView64<uint8>(RGBA.GetData(), RGBA.Num()));
		if (!Tex)
			return SNullWidget::NullWidget;
		Images.Emplace(Tex);
		Tex->Filter = TF_Nearest;
		Tex->UpdateResource();
		auto B = MakeShared<FSlateBrush>();
		B->SetResourceObject(Tex);
		B->ImageSize = FVector2f(Width, Height);
		B->DrawAs = ESlateBrushDrawType::Image;
		Brushes.Add(B);
		return Box(SNew(SImage).Image(&B.Get()), Width, Height);
	}
	Widget Preview()
	{
		using namespace RTSWorld;
		auto& R = S->Draft;
		auto* DA =
		    LoadObject<URTSWorldGeneration>(nullptr, TEXT("/Game/RTS/Data/DA_WorldGeneration.DA_WorldGeneration"));
		FLayout L;
		L.Generate(R.Seed, R.Type, DA);
		const FColor Palette[] = {FColor(25, 65, 91), FColor(133, 142, 114), FColor(93, 136, 110), FColor(69, 110, 88),
		                          FColor(30, 75, 70), FColor(96, 108, 120),  FColor(152, 160, 130)};
		TArray<uint8> Pixels;
		int Home = Index(HomeCenter + R.Offset());
		for (int Y = 0; Y < Cells; Y++)
			for (int X = 0; X < Cells; X++)
			{
				int Id = CellIndex(Cells - 1 - Y, X);
				FColor C = Palette[FMath::Min(6, int(L.Tiles[Id]))];
				auto Distance = (Center(Id) - Center(Home)).Size2D();
				if (Distance < 950)
					C = Id == Home ? FColor::White : FColor(255, 184, 54);
				Pixels.Add(C.R);
				Pixels.Add(C.G);
				Pixels.Add(C.B);
				Pixels.Add(255);
			}
		return Picture(Cells, Cells, Pixels, 466, 466);
	}
	Widget Options(FString Label, FString Value, TFunction<void(int)> Change, float Width = 460)
	{
		auto H = SNew(SHorizontalBox);
		Cell(H, Box(Text(Label, 16, Muted), Width - 282, 36));
		auto Cycle = [this, Change](int Step)
		{
			Change(Step);
			S->Notice.Reset();
			S->Show(S->Page);
		};
		Cell(H, Button(TEXT("‹"), [Cycle]() { Cycle(-1); }, 40, 34));
		Cell(H, SNew(SBox).WidthOverride(158).HAlign(HAlign_Center)[Text(Value, 16)]);
		Cell(H, Button(TEXT("›"), [Cycle]() { Cycle(1); }, 40, 34));
		return H;
	}
	Widget Switch(FString Name, bool& Bit)
	{
		return Options(Name, Bit ? TEXT("开启") : TEXT("关闭"), [&Bit](int) { Bit = !Bit; });
	}
	void Setup(TSharedRef<SVerticalBox> V)
	{
		auto& R = S->Draft;
		auto Body = SNew(SHorizontalBox);
		auto Left = SNew(SVerticalBox);
		auto Right = SNew(SVerticalBox);
		Row(Left, Preview(), 12);
		auto Seed = SNew(SHorizontalBox);
		Cell(Seed, Box(Text(TEXT("种子"), 15, Muted), 62, 38));
		Cell(Seed, Box(SNew(SEditableTextBox)
		                   .Text(FText::FromString(FString::FromInt(R.Seed)))
		                   .OnTextChanged_Lambda(
		                       [&R](const FText& Val)
		                       {
			                       const auto Number = Val.ToString();
			                       int64 Parsed = FCString::Atoi64(*Number);
			                       R.Seed = Number.IsNumeric() && Parsed > 0 && Parsed <= MAX_int32 ? int(Parsed) : 0;
		                       })
		                   .OnTextCommitted_Lambda(
		                       [this](const FText&, ETextCommit::Type How)
		                       {
			                       if (How == ETextCommit::OnEnter)
				                       S->Show(Page::Setup);
		                       }),
		               218, 38));
		Cell(Seed, Button(TEXT("预览"), [this]() { S->Show(Page::Setup); }, 76, 38));
		Cell(Seed, Button(
		               TEXT("随机"),
		               [this, &R]()
		               {
			               R.Seed = FMath::RandRange(1, 999999999);
			               S->Show(Page::Setup);
		               },
		               76, 38));
		Row(Left, Seed);
		auto Name = SNew(SHorizontalBox);
		Cell(Name, Box(Text(TEXT("殖民地"), 16, Muted), 178, 36));
		Cell(Name, Box(SNew(SEditableTextBox)
		                   .Text(FText::FromString(R.Colony))
		                   .OnTextChanged_Lambda([&R](const FText& Val) { R.Colony = Val.ToString().Left(32); }),
		               255, 36));
		Row(Right, Name);
		auto Choose = [this, Right](FString Label, int& Index, TArray<FString> Values)
		{
			Row(Right, Options(Label, Values[Index],
			                   [&Index, N = Values.Num()](int Step) { Index = (Index + Step + N) % N; }));
		};
		Row(Right, Options(TEXT("地形"), Types[int(R.Type)],
		                   [&R](int Step) { R.Type = ERTSMapType((int(R.Type) + 7 + Step) % 7); }));
		Choose(TEXT("出生位置"), R.Start, {TEXT("中心"), TEXT("东侧"), TEXT("西侧")});
		Choose(TEXT("难度"), R.Difficulty, {TEXT("休闲"), TEXT("标准"), TEXT("困难"), TEXT("极限")});
		Choose(TEXT("矿藏储量"), R.Resources, {TEXT("贫瘠"), TEXT("标准"), TEXT("丰富")});
		Choose(TEXT("敌方势力"), R.Hostility, {TEXT("和平"), TEXT("弱"), TEXT("标准"), TEXT("强")});
		Choose(TEXT("初始物资"), R.Initial, {TEXT("紧缺"), TEXT("标准"), TEXT("充裕")});
		Row(Right, Switch(TEXT("战争迷雾"), R.Fog));
		Row(Right, Switch(TEXT("遗迹"), R.Relic));
		Row(Right, Switch(TEXT("无尽模式"), R.Endless), 10);
		for (int i = 0; i < 4; i += 2)
		{
			auto H = SNew(SHorizontalBox);
			for (int j = i; j < i + 2; j++)
			{
				bool OK = !R.Endless && (j != 0 || R.Hostility) && (j != 2 || R.Relic);
				Cell(H, Button(
				            URTSVictory::Name(ERTSRoute(j)),
				            [this, &R, j]()
				            {
					            R.Routes ^= 1 << j;
					            S->Show(Page::Setup);
				            },
				            217, 38, R.Enabled(j), OK));
			}
			Row(Right, H);
		}
		Cell(Body, Left, 85);
		Cell(Body, Right);
		Row(V, Body, 12);
		auto Footer = SNew(SHorizontalBox);
		Cell(Footer, Button(TEXT("返回"), [this]() { S->Escape(); }), 670);
		Cell(Footer, Button(TEXT("开始游戏"), [this]() { S->Start(S->Draft); }, 178, 44, true));
		Row(V, Footer);
	}
	void Ask(FString Msg, Work Action)
	{
		S->Notice = Msg;
		S->Confirm = Action;
		S->Show(Page::Confirm);
	}
	void LoadSlot(FString Slot)
	{
		auto Load = [Instance = S, Slot]()
		{
			if (!Instance->Saves()->Load(Slot))
			{
				Instance->Notice = Instance->Saves()->Error;
				Instance->Show(Page::Load);
			}
		};
		if (S->Running)
			Ask(TEXT("读取后会放弃未保存的进度"), Load);
		else
			Load();
	}
	void Slots(TSharedRef<SVerticalBox> V)
	{
		bool Saving = S->Page == Page::Save;
		if (Saving)
		{
			auto H = SNew(SHorizontalBox);
			Title = S->Rules.Colony;
			Cell(H,
			     Box(SNew(SEditableTextBox)
			             .Text(FText::FromString(Title))
			             .OnTextChanged_Lambda([this](const FText& T) { Title = T.ToString().Left(48); }),
			         710, 42),
			     20);
			Cell(H, Button(TEXT("新建存档"), [this]() { S->SaveNow(TEXT("Manual"), Title); }, 240, 42, true));
			Row(V, H, 12);
		}
		auto List = SNew(SScrollBox);
		auto Items = S->Saves()->List();
		if (!Saving)
		{
			auto Filter = SNew(SHorizontalBox);
			const TCHAR* TypesOfSaves[] = {TEXT("全部"), TEXT("手动"), TEXT("自动"), TEXT("快速"), TEXT("退出")};
			for (int i = 0; i < 5; i++)
				Cell(Filter, Button(
				                 TypesOfSaves[i],
				                 [this, i]()
				                 {
					                 S->SlotFilter = i;
					                 S->Show(Page::Load);
				                 },
				                 120, 34, S->SlotFilter == i));
			Row(V, Filter, 10);
			Items.RemoveAll(
			    [this](const auto& Entry)
			    {
				    int Kind = Entry.Slot.StartsWith(TEXT("Manual")) ? 1
				               : Entry.Slot.StartsWith(TEXT("Auto")) ? 2
				               : Entry.Slot == TEXT("Quick")         ? 3
				                                                     : 4;
				    return S->SlotFilter && S->SlotFilter != Kind;
			    });
		}
		if (Items.IsEmpty())
			List->AddSlot()[Text(TEXT("暂无可用存档"), 17, Muted)];
		for (auto& H : Items)
		{
			auto Line = SNew(SHorizontalBox);
			auto Details = SNew(SVerticalBox);
			Cell(Line, Picture(160, 90, H.Image, 144, 81), 26);
			const bool Auto = H.Slot.StartsWith(TEXT("Auto"));
			FString Kind = Auto                      ? TEXT("自动")
			               : H.Slot == TEXT("Quick") ? TEXT("快速")
			               : H.Slot == TEXT("Exit")  ? TEXT("退出")
			                                         : TEXT("手动");
			const int Time = int(H.Seconds);
			Row(Details, Text(Kind + TEXT("   /   ") + H.Title.Left(18) + (H.Backup ? TEXT("  ·  备份") : TEXT("")), 17,
			                  H.Backup ? Amber : White));
			Row(Details, Text(FString::Printf(TEXT("%s    %d 人   ·   %02d:%02d:%02d    /    %s"),
			                                  Types[int(H.Rules.Type)], H.Population, Time / 3600, Time / 60 % 60,
			                                  Time % 60, *FDateTime(H.Stamp).ToString(TEXT("%Y-%m-%d  %H:%M UTC"))),
			                  14, Muted));
			Cell(Line, Box(Details, 488, 76), 12);
			auto Slot = H.Slot;
			if (!Saving)
				Cell(Line, Button(TEXT("载入"), [this, Slot]() { LoadSlot(Slot); }, 116, 40, true), 12);
			else
				Cell(Line,
				     Button(
				         TEXT("覆盖"),
				         [this, Slot]()
				         {
					         Ask(TEXT("覆盖这个手动存档？"),
					             [Instance = S, Slot, Name = Title]()
					             {
						             Instance->Page = Page::Save;
						             Instance->SaveNow(Slot, Name);
					             });
				         },
				         116, 40, false, Slot.StartsWith(TEXT("Manual"))),
				     12);
			Cell(Line, Button(
			               TEXT("删除"),
			               [this, Slot]()
			               {
				               Ask(TEXT("删除此存档和备份？"),
				                   [Instance = S, Slot, Back = S->Page]()
				                   {
					                   Instance->Notice = Instance->Saves()->Delete(Slot) ? TEXT("") : TEXT("删除失败");
					                   Instance->Show(Back);
				                   });
			               },
			               116, 40));
			List->AddSlot().Padding(0, 0, 0, 6)[Fill(Line, Card, FMargin(10, 8))];
		}
		Row(V, SNew(SBox).HeightOverride(Saving ? 434 : 446)[List], 18);
		Row(V, Button(TEXT("返回"), [this]() { S->Escape(); }));
	}

	void Preferences(TSharedRef<SVerticalBox> V)
	{
		auto* Pref = S->Settings();
		auto* EngineSettings = UGameUserSettings::GetGameUserSettings();
		auto H = SNew(SHorizontalBox);
		auto L = SNew(SVerticalBox);
		auto R = SNew(SVerticalBox);
		Row(L, Text(TEXT("游戏"), 20, Mint), 22);
		Row(L, Options(TEXT("自动存档"),
		               Pref->AutoMinutes ? FString::Printf(TEXT("%d 分钟"), Pref->AutoMinutes) : TEXT("关闭"),
		               [Pref, this](int Step)
		               {
			               TArray<int> Choices = {0, 3, 5, 10, 15};
			               Pref->AutoMinutes = Choices[(Choices.IndexOfByKey(Pref->AutoMinutes) + 5 + Step) % 5];
			               S->Saves()->Reschedule();
			               Pref->SaveConfig();
		               }));
		const TCHAR* Actions[] = {TEXT("保持速度"), TEXT("恢复常速"), TEXT("暂停")};
		Row(L, Options(TEXT("敌军来袭"), Actions[FMath::Clamp(Pref->WarningAction, 0, 2)],
		               [Pref](int Step)
		               {
			               Pref->WarningAction = (Pref->WarningAction + 3 + Step) % 3;
			               Pref->SaveConfig();
		               }));
		auto Toggle = [this, L, Pref](FString Label, bool& B)
		{
			Row(L, Options(Label, B ? TEXT("开启") : TEXT("关闭"),
			               [&B, Pref](int)
			               {
				               B = !B;
				               Pref->SaveConfig();
			               }));
		};
		Toggle(TEXT("研究完成暂停"), Pref->PauseResearch);
		Toggle(TEXT("危机开始暂停"), Pref->PauseCrisis);
		Toggle(TEXT("边缘滚动"), Pref->EdgeScroll);
		Row(L, Options(TEXT("镜头速度"), FString::Printf(TEXT("%d%%"), Pref->CameraSpeed),
		               [Pref](int Step)
		               {
			               Pref->CameraSpeed = FMath::Clamp(Pref->CameraSpeed + Step * 10, 30, 200);
			               Pref->SaveConfig();
		               }));
		Row(L, Button(TEXT("快捷键"), [this]() { S->Show(Page::Keys); }, 440));
		Row(R, Text(TEXT("画面"), 20, Mint), 22);
		if (EngineSettings)
		{
			auto* G = EngineSettings;
			auto Resolution = G->GetScreenResolution();
			Row(R, Options(TEXT("分辨率"), FString::Printf(TEXT("%d × %d"), Resolution.X, Resolution.Y),
			               [G, Resolution](int Step)
			               {
				               TArray<FIntPoint> Choices = {
				                   {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
				               G->SetScreenResolution(Choices[(Choices.IndexOfByKey(Resolution) + 5 + Step) % 5]);
			               }));
			const TCHAR* Modes[] = {TEXT("全屏"), TEXT("无边框"), TEXT("窗口")};
			Row(R, Options(TEXT("窗口模式"), Modes[int(G->GetFullscreenMode())], [G](int Step)
			               { G->SetFullscreenMode(EWindowMode::Type((int(G->GetFullscreenMode()) + 3 + Step) % 3)); }));
			Row(R, Options(TEXT("帧率上限"),
			               G->GetFrameRateLimit() > 0 ? FString::FromInt(int(G->GetFrameRateLimit())) : TEXT("不限"),
			               [G](int Step)
			               {
				               TArray<int> Choices = {0, 30, 60, 90, 120, 144};
				               G->SetFrameRateLimit(
				                   Choices[(Choices.IndexOfByKey(int(G->GetFrameRateLimit())) + 6 + Step) % 6]);
			               }));
			const TCHAR* Levels[] = {TEXT("自定义"), TEXT("低"), TEXT("中"), TEXT("高"), TEXT("极高"), TEXT("影视")};
			Row(R, Options(TEXT("画质"), Levels[FMath::Clamp(G->GetOverallScalabilityLevel() + 1, 0, 5)], [G](int Step)
			               { G->SetOverallScalabilityLevel((G->GetOverallScalabilityLevel() + 5 + Step) % 5); }));
			Row(R,
			    Button(
			        TEXT("应用画面设置"),
			        [G]()
			        {
				        G->ApplySettings(false);
				        G->ConfirmVideoMode();
				        G->SaveSettings();
			        },
			        440, 42, true),
			    28);
		}
		Row(R, Text(TEXT("音频"), 20, Muted), 12);
		Row(R, Button(TEXT("主音量    ·    音乐    ·    环境    ·    音效"), []() {}, 440, 42, false, false));
		Cell(H, L, 70);
		Cell(H, R);
		Row(V, H, 70);
		Row(V, Button(TEXT("返回"), [this]() { S->Escape(); }));
	}
	void Keys(TSharedRef<SVerticalBox> V)
	{
		auto Pairs = URTSSettingsSubsystem::Actions();
		for (int I = 0; I < Pairs.Num(); I += 2)
		{
			auto H = SNew(SHorizontalBox);
			for (int J = I; J < I + 2; J++)
			{
				auto K = Pairs[J].Key;
				Cell(H, Box(Text(Pairs[J].Value, 16, Muted), 210, 42));
				Cell(H,
				     Button(
				         S->Rebinding == K ? TEXT("按下新键") : S->Settings()->Key(K).GetDisplayName().ToString(),
				         [this, K]()
				         {
					         S->Notice.Reset();
					         S->Rebinding = K;
					         S->Show(Page::Keys);
				         },
				         200, 42, S->Rebinding == K),
				     78);
			}
			Row(V, H, 12);
		}
		Row(V, Button(TEXT("返回"), [this]() { S->Escape(); }));
	}
	void Construct(const FArguments&, URTSGameInstance* Instance)
	{
		S = Instance;
		auto V = SNew(SVerticalBox);
		auto P = S->Page;
		auto Head = SNew(SHorizontalBox);
		auto Choice = [V](FString Name, Work Do, bool Main = false, bool Enable = true)
		{ Row(V, Button(Name, Do, 290, 52, Main, Enable), 10); };
		bool Home = P == Page::Home;
		if (Home || P == Page::Pause)
		{
			Row(V, Text(Home ? TEXT("F R O N T I E R") : S->Rules.Colony.Left(14), Home ? 44 : 28), 10);
			Row(V, Box(Fill(SNew(SBox).HeightOverride(3), Mint), 56, 4), 36);
			if (Home)
			{
				auto SlotsFound = S->Saves()->List();
				if (SlotsFound.Num())
					Choice(TEXT("继续游戏"), [this, Slot = SlotsFound[0].Slot]() { LoadSlot(Slot); }, true);
				Choice(
				    TEXT("新的游戏"),
				    [this]()
				    {
					    S->Notice.Reset();
					    S->Draft = FRTSGameRules();
					    S->Draft.Seed = FMath::RandRange(1, 999999999);
					    S->Show(Page::Setup);
				    },
				    SlotsFound.IsEmpty());
			}
			else
			{
				Choice(TEXT("继续游戏"), [this]() { S->Close(); }, true);
				Choice(TEXT("保存游戏"), [this]() { S->Show(Page::Save); });
			}
			Choice(TEXT("载入游戏"), [this]() { S->Show(Page::Load); });
			Choice(TEXT("游戏设置"), [this]() { S->Show(Page::Settings); });
			if (!Home)
			{
				Choice(TEXT("重新开始"), [this]()
				       { Ask(TEXT("从当前种子重新开始？"), [Instance = S]() { Instance->Start(Instance->Rules); }); });
				Choice(TEXT("返回主菜单"),
				       [this]()
				       {
					       if (S->Saves()->Save(TEXT("Exit")))
						       S->Home();
					       else
						       Ask(TEXT("保存失败，放弃进度并返回？"), [Instance = S]() { Instance->Home(); });
				       });
			}
			Choice(TEXT("退出游戏"),
			       [this]()
			       {
				       if (S->Running && !S->Saves()->Save(TEXT("Exit")))
				       {
					       Ask(TEXT("保存失败，放弃进度并退出？"), [Instance = S]()
					           { UKismetSystemLibrary::QuitGame(Instance, nullptr, EQuitPreference::Quit, false); });
					       return;
				       }
				       UKismetSystemLibrary::QuitGame(S, nullptr, EQuitPreference::Quit, false);
			       });
			if (!S->Notice.IsEmpty())
				Row(V, Text(S->Notice, 15, Amber));
		}
		else if (P == Page::Confirm)
		{
			Row(V, Text(S->Notice, 20), 28);
			Choice(
			    TEXT("确认"),
			    [this]()
			    {
				    auto Fn = S->Confirm;
				    S->Confirm = nullptr;
				    S->Notice.Reset();
				    if (Fn)
					    Fn();
			    },
			    true);
			Choice(TEXT("取消"), [this]() { S->Escape(); });
		}
		else
		{
			FString Section = P == Page::Setup  ? TEXT("新的游戏")
			                  : P == Page::Load ? TEXT("载入游戏")
			                  : P == Page::Save ? TEXT("保存游戏")
			                  : P == Page::Keys ? TEXT("快捷键")
			                                    : TEXT("游戏设置");
			Cell(Head, Box(Text(Section, 26), 330, 48));
			Cell(Head, Text(S->Notice, 16, Amber));
			Row(V, Head, 16);
			if (P == Page::Setup)
				Setup(V);
			else if (P == Page::Save || P == Page::Load)
				Slots(V);
			else if (P == Page::Settings)
				Preferences(V);
			else
				Keys(V);
		}
		auto Body = SNew(SBox)
		                .WidthOverride(1280)
		                .HeightOverride(720)
		                .HAlign(Home ? HAlign_Left : HAlign_Center)
		                .VAlign(VAlign_Center)
		                .Padding(Home ? FMargin(164, 0, 0, 0) : FMargin(0))[V];
		ChildSlot[Fill(SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[Body], Ink)];
	}
};
} // namespace FrontierMenu
TSharedRef<SWidget> URTSGameInstance::MakePanel()
{
	return SNew(FrontierMenu::SSessionPanel, this);
}
