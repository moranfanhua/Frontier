#include "RTSBattleHUD.h"
#include "World/RTSSpace.h"
#include "World/RTSWorldPreview.h"
#include "Buildings/Extractor.h"
#include "RTSMatchUI.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSThreatDirector.h"
#include "Match/RTSVictory.h"
#include "Player/RTSPlacementComponent.h"
#include "Buildings/RTSResearchLab.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSBuilderComponent.h"
#include "EngineUtils.h"
#include "Widgets/SLeafWidget.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSResearchComponent.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Match/RTSRelic.h"
#include "Player/RTSPlayerController.h"
#include "Player/RTSSelectionComponent.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSHealthComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/ResourceNode.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Buildings/RTSIncomeComponent.h"

namespace BattleStyle
{
using V = FVector2f;
using C = FLinearColor;
const C Ink(.005f, .012f, .023f, .95f), Tile(.021f, .043f, .065f), Edge(.11f, .19f, .25f), White(.87f, .95f, 1),
    Grey(.45f, .6f, .7f), Mint(.1f, .87f, .68f), Gold(1, .63f, .14f), Blue(.19f, .65f, 1), Violet(.69f, .46f, 1),
    Red(1, .29f, .18f);

} // namespace BattleStyle

class SRTSBattleHUD final : public SLeafWidget
{
	using V = FVector2f;
	using C = FLinearColor;

	enum class Action : uint8
	{
		Block,
		Minimap,
		Stats,
		Objectives,
		RouteTab,
		Track,
		Module,
		LocateGoal,
		BeginGoal,
		LedgerTab,
		LedgerPage,
		LedgerFocus,
		LedgerPause,
		LedgerSwitch,
		LedgerClose,
		Notice,
		Focus,
		Build,
		Train,
		Research,
		Plan,
		Order,
		Cancel,
		Upgrade,
		Recipe,
		Pause,
		Withdraw,
		Inspect,
		Rotate,
		Back
	};
	enum Alert
	{
		Assault,
		Incoming,
		Hunger,
		Deficit,
		Full,
		Blocked,
		Idle,
		Contest,
		Power,
		Storage,
		Shortage,
		Depleted,
		Message
	};
	enum Destination
	{
		Home,
		Worker,
		Mine,
		Relic
	};
	struct Region
	{
		V Pos, Size;
		Action Kind;
		int Index;
		FGuid Order;
		FString Tip;
		TWeakObjectPtr<AActor> Target = {};
		bool Contains(V p) const
		{
			return p.X >= Pos.X && p.Y >= Pos.Y && p.X < Pos.X + Size.X && p.Y < Pos.Y + Size.Y;
		}
	};
	mutable TArray<Region> Regions;
	TWeakObjectPtr<ARTSPlayerController> Owner;
	TWeakObjectPtr<ARTSFoundation> Base;
	TArray<TWeakObjectPtr<ARTSUnit>> Workers;
	TArray<TWeakObjectPtr<AResourceNode>> Mines;
	double Outputs[FRTSBundle::Count] = {}, Inputs[FRTSBundle::Count] = {};
	int Tab = 0, Page = 0, RouteTab = 0;
	TArray<TWeakObjectPtr<AActor>> Lines;
	TWeakObjectPtr<ARTSConstructionSite> Stalled;
	TWeakObjectPtr<AExtractor> Exhausted;
	int ThreatRevision = -1;
	int NextWorker = 0, NextMine = 0;
	int Counts[5] = {};
	double BaseRate = 0, MineRate = 0, FarmRate = 0, NextSample = -1;
	TSet<int> Muted;
	uint32 LastMessage = 0;
	V Cursor = V(-1, -1);

	static float Scale(const FGeometry& G)
	{
		return FMath::Min(G.GetLocalSize().X / 1920.f, G.GetLocalSize().Y / 900.f);
	}
	void Sample(ARTSPlayerController* PC, ARTSPlayerState* P)
	{
		auto* W = PC->GetWorld();
		if (W->GetTimeSeconds() < NextSample)
			return;
		NextSample = W->GetTimeSeconds() + .25;
		BaseRate = MineRate = FarmRate = 0;
		Workers.Reset();
		Stalled.Reset();
		Exhausted.Reset();
		Lines.Reset();
		for (int i = 0; i < FRTSBundle::Count; ++i)
			Outputs[i] = Inputs[i] = 0;
		Mines.Reset();
		Base.Reset();
		for (auto& n : Counts)
			n = 0;
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			auto* Actor = *It;
			if (auto* U = Cast<ARTSUnit>(Actor))
			{
				if (!PC->CanControlActor(U))
					continue;
				switch (U->GetUnitType())
				{
				case ERTSUnitType::Worker:
					++Counts[0];
					Workers.Add(U);
					break;
				case ERTSUnitType::Scout:
					++Counts[1];
					break;
				case ERTSUnitType::Soldier:
					++Counts[2];
					break;
				case ERTSUnitType::Heavy:
					++Counts[3];
					break;
				case ERTSUnitType::Sniper:
					++Counts[4];
					break;
				default:
					break;
				}
				continue;
			}
			if (auto* F = Cast<ARTSFoundation>(Actor); F && PC->CanControlActor(F))
				Base = F;
			if (auto* Node = Cast<AResourceNode>(Actor);
			    Node && !Node->IsA<ARTSConstructionSite>() && RTSWorld::Pick(Node))
				Mines.Add(Node);
			auto* Income = Actor->FindComponentByClass<URTSIncomeComponent>();
			if (!Income || URTSResearchComponent::For(Actor) != P->GetResearch())
				continue;
			auto* Building = Cast<ARTSConstructionSite>(Actor);
			if ((Building && Building->IsBuilt() &&
			     (Building->Watts || Building->Process == ERTSProcess::Generator || Income->IsTurbine() ||
			      Income->Recipe())) ||
			    Actor->IsA<AExtractor>())
				Lines.Add(Actor);
			if (auto* Mine = Cast<AExtractor>(Actor); Mine && !Exhausted.IsValid())
			{
				auto* Node = Cast<AResourceNode>(Mine->GetOwner());
				if (Node && Node->RemainingOre() == 0)
					Exhausted = Mine;
			}
			if (!Income->IsIncomeActive())
				continue;
			if (auto* Site = Cast<ARTSConstructionSite>(Actor))
			{
				if (!Income->Blocked().IsEmpty() && !Stalled.IsValid())
					Stalled = Site;
				const auto costs = Income->Inputs();
				const auto* Recipe = Income->Recipe();
				double cycles = Income->EffectiveCycles();
				for (int i = 0; i < FRTSBundle::Count; ++i)
				{
					Inputs[i] += costs.At(i) * cycles;
					if (Recipe)
						Outputs[i] += Income->Outputs().At(i) * cycles;
				}
				if (Recipe || Income->IsTurbine())
					continue;
			}
			if (Income->Kind() == ERTSIncomeType::Food)
				FarmRate += Income->PerMinute();
			else if (Actor->IsA<ARTSFoundation>())
				BaseRate += Income->PerMinute();
			else if (Income->IsCrystal())
				Outputs[int(ERTSMaterial::Crystal)] += Income->PerMinute();
			else
				MineRate += Income->PerMinute();
		}
	}
	TArray<int> Alerts(ARTSPlayerController* PC, ARTSPlayerState* P) const
	{
		TArray<int> A;
		auto* Mode = PC->GetWorld()->GetAuthGameMode<ARTSGameMode>();
		auto* G = P->GetGrowth();
		if (Mode && Mode->Director && Mode->Director->Warning())
			A.Add(Incoming);
		if (Mode && Mode->IsBaseUnderAttack())
			A.Add(Assault);
		if (G->GetHungerSeconds() > 0)
			A.Add(Hunger);
		else if (FarmRate < P->GetTotalPopulation())
			A.Add(Deficit);
		if (P->GetAvailablePopulation() == 0)
			A.Add(Full);
		if (G->IsWaitingForExit() ||
		    (Base.IsValid() && Base->GetProductionState() == ERTSProductionState::WaitingForSpace))
			A.Add(Blocked);
		if (P->GetResearch()->Current() == ERTSTech::None)
			A.Add(Idle);
		if (P->Grid().Factor() < 1)
			A.Add(Power);
		if (Exhausted.IsValid())
			A.Add(Depleted);
		if (Stalled.IsValid())
			A.Add(Shortage);
		const auto limits = P->Capacity();
		for (int i = 0; i < FRTSBundle::Count; ++i)
			if (P->Inventory().At(i) >= limits.At(i))
			{
				A.Add(Storage);
				break;
			}
		if (PC->GetRelic() && PC->GetRelic()->GetCaptureState() == ERTSRelicState::Contested)
			A.Add(Contest);
		if (!PC->Feedback.IsEmpty() && PC->GetWorld()->GetTimeSeconds() < PC->FeedbackUntil)
			A.Add(Message);
		return A;
	}
	void Focus(ARTSPlayerController* PC, int dest)
	{
		AActor* Target = nullptr;
		if (dest == Home)
			Target = Base.Get();
		if (dest == Relic)
			Target = PC->GetRelic();
		if (dest == Worker && !Workers.IsEmpty())
			Target = Workers[NextWorker++ % Workers.Num()].Get();
		if (dest == Mine && !Mines.IsEmpty())
			Target = Mines[NextMine++ % Mines.Num()].Get();
		APawn* Pawn = PC->GetPawn();
		if (!Target || !Pawn)
		{
			PC->ShowFeedback(FText::FromString(TEXT("没有可定位的目标")));
			return;
		}
		auto Location = Target->GetActorLocation();
		Location.Z = Pawn->GetActorLocation().Z;
		Pawn->SetActorLocation(RTSWorld::Canonical(PC->GetWorld(), Location));
		if (dest == Worker || dest == Home)
			PC->SelectionComponent->SelectActor(Target, false);
	}
	void Activate(Region hit, bool right)
	{
		auto* PC = Owner.Get();
		if (!PC || PC->IsBattlefieldLocked() || PC->IsResearchOpen())
			return;
		auto* Build = PC->Placement.Get();
		auto* Selection = PC->SelectionComponent.Get();
		if (right && PC->bEconomyOpen)
		{
			PC->bEconomyOpen = false;
			return;
		}
		if (hit.Kind == Action::Minimap && !right && PC->GetPawn())
		{
			const V UV = (Cursor - hit.Pos) / hit.Size;
			PC->GetPawn()->SetActorLocation(FVector((.5 - UV.Y) * RTSWorld::Side, (UV.X - .5) * RTSWorld::Side,
			                                        PC->GetPawn()->GetActorLocation().Z));
			return;
		}
		if (!right && (hit.Kind == Action::Objectives || (PC->bEconomyOpen && Tab == 3 && hit.Kind != Action::Stats)))
		{
			auto* GM = PC->GetWorld()->GetAuthGameMode<ARTSGameMode>();
			if (!GM || !GM->Victory)
				return;
			auto* Goals = GM->Victory.Get();
			auto Route = ERTSRoute(RouteTab);
			switch (hit.Kind)
			{
			case Action::Objectives:
				PC->CancelPlacement();
				PC->bEconomyOpen = true;
				Tab = 3;
				RouteTab = int(Goals->Tracked);
				break;
			case Action::RouteTab:
				RouteTab = hit.Index;
				break;
			case Action::Track:
				Goals->Tracked = Route;
				break;
			case Action::Module:
				Goals->Act(Route, hit.Index);
				break;
			case Action::BeginGoal:
				Goals->Act(Route);
				break;
			case Action::LedgerClose:
				PC->bEconomyOpen = false;
				break;
			case Action::LocateGoal:
				if (auto* Target = Goals->Focus(Route); Target && PC->GetPawn())
				{
					FVector Loc = Target->GetActorLocation();
					Loc.Z = PC->GetPawn()->GetActorLocation().Z;
					PC->GetPawn()->SetActorLocation(Loc);
					PC->bEconomyOpen = false;
				}
				break;
			default:
				break;
			}
			return;
		}
		if (hit.Kind == Action::Stats && !right)
		{
			bool Open = !PC->bEconomyOpen;
			PC->CancelPlacement();
			PC->bEconomyOpen = Open;
			Tab = hit.Index == 7 ? 2 : 0;
			Page = 0;
			return;
		}
		if (PC->bEconomyOpen)
		{
			if (hit.Kind == Action::LedgerClose)
				PC->bEconomyOpen = false;
			if (hit.Kind == Action::LedgerTab)
			{
				Tab = hit.Index;
				Page = 0;
			}
			if (hit.Kind == Action::LedgerPage)
				Page = FMath::Max(0, Page + hit.Index);
			auto* Actor = hit.Target.Get();
			if (!Actor || !PC->CanControlActor(Actor))
				return;
			if (hit.Kind == Action::LedgerFocus)
			{
				PC->bEconomyOpen = false;
				Selection->SelectActor(Actor, false);
				if (APawn* Camera = PC->GetPawn())
				{
					auto Loc = Actor->GetActorLocation();
					Loc.Z = Camera->GetActorLocation().Z;
					Camera->SetActorLocation(RTSWorld::Canonical(PC->GetWorld(), Loc));
				}
			}
			if (auto* Prod = Actor->FindComponentByClass<URTSIncomeComponent>())
			{
				if (hit.Kind == Action::LedgerPause)
					Prod->TogglePaused();
				if (hit.Kind == Action::LedgerSwitch)
					Prod->NextRecipe();
				NextSample = -1;
			}
			return;
		}
		if (right)
		{
			if (hit.Kind == Action::Notice)
				Muted.Add(hit.Index);
			else
				PC->CancelPlacement();
			return;
		}
		if (hit.Kind == Action::Notice)
		{
			switch (hit.Index)
			{
			case Incoming:
			{
				auto* Mode = PC->GetWorld()->GetAuthGameMode<ARTSGameMode>();
				APawn* Pawn = PC->GetPawn();
				if (Mode && Mode->Director && Pawn)
				{
					auto Loc = Mode->Director->Contact();
					Loc.Z = Pawn->GetActorLocation().Z;
					PC->CancelPlacement();
					Pawn->SetActorLocation(RTSWorld::Canonical(PC->GetWorld(), Loc));
				}
				return;
			}
			case Idle:
				hit.Kind = Action::Research;
				break;
			case Depleted:
			case Shortage:
				if (AActor* Site = hit.Index == Depleted ? static_cast<AActor*>(Exhausted.Get()) : Stalled.Get())
				{
					PC->CancelPlacement();
					Selection->SelectActor(Site, false);
					if (APawn* Pawn = PC->GetPawn())
					{
						auto loc = Site->GetActorLocation();
						loc.Z = Pawn->GetActorLocation().Z;
						Pawn->SetActorLocation(RTSWorld::Canonical(PC->GetWorld(), loc));
					}
				}
				return;
			case Storage:
			case Power:
			case Hunger:
			case Deficit:
			case Full:
				hit.Kind = Action::Build;
				break;
			case Blocked:
			case Assault:
			case Contest:
				hit.Kind = Action::Focus;
				hit.Index = hit.Index == Contest ? Relic : Home;
				break;
			default:
				Muted.Add(hit.Index);
				return;
			}
		}
		switch (hit.Kind)
		{
		case Action::Build:
		{
			PC->CloseFoundationWindow();
			if (!Build->IsActive() && !Build->BuilderFor(FVector::ZeroVector))
			{
				for (auto Ref : Workers)
					if (PC->CanControlActor(Ref.Get()) && !Ref->IsConstructing())
					{
						Selection->SelectActor(Ref.Get(), false);
						break;
					}
			}
			PC->OpenBuildMenu();
			break;
		}
		case Action::Train:
			Build->Cancel();
			if (PC->IsFoundationWindowOpen())
				PC->CloseFoundationWindow();
			else if (PC->CanControlActor(Base.Get()))
			{
				Selection->SelectActor(Base.Get(), false);
				PC->OpenFoundationWindow();
			}
			else
				PC->ShowFeedback(FText::FromString(TEXT("没有可用基地")));
			break;
		case Action::Research:
			PC->CloseFoundationWindow();
			PC->ToggleResearch();
			break;
		case Action::Focus:
			PC->CancelPlacement();
			Focus(PC, hit.Index);
			break;
		case Action::Plan:
			Build->Choose(hit.Index);
			break;
		case Action::Order:
			if (PC->IsFoundationWindowOpen())
				PC->OnTrainUnit(static_cast<ERTSUnitType>(hit.Index));
			break;
		case Action::Cancel:
			PC->OnCancelTraining(hit.Order);
			break;
		case Action::Upgrade:
			PC->UpgradeSelected();
			break;
		case Action::Recipe:
			if (auto* Site = Cast<ARTSConstructionSite>(Selection->GetNonUnit());
			    Site && Site->IsBuilt() && PC->CanControlActor(Site))
				Site->GetProduction()->NextRecipe();
			break;
		case Action::Pause:
			if (auto* Site = Cast<ARTSConstructionSite>(Selection->GetNonUnit());
			    Site && Site->IsBuilt() && PC->CanControlActor(Site))
				Site->GetProduction()->TogglePaused();
			break;
		case Action::Withdraw:
			PC->WithdrawResearcher();
			break;
		case Action::Rotate:
			Build->Rotate();
			break;
		case Action::Back:
			PC->CancelPlacement();
			break;
		default:
			break;
		}
	}

public:
	SLATE_BEGIN_ARGS(SRTSBattleHUD)
	{
	}
	SLATE_END_ARGS()
	void Construct(const FArguments&, ARTSPlayerController* PC)
	{
		Owner = PC;
		ForceVolatile(true);
	}
	virtual void Tick(const FGeometry& G, const double Now, const float Delta) override
	{
		SLeafWidget::Tick(G, Now, Delta);
		auto* PC = Owner.Get();
		if (!PC)
			return;
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		if (!P)
			return;
		Sample(PC, P);
		if (auto* Mode = PC->GetWorld()->GetAuthGameMode<ARTSGameMode>();
		    Mode && Mode->Director && ThreatRevision != Mode->Director->Revision)
		{
			ThreatRevision = Mode->Director->Revision;
			Muted.Remove(Incoming);
		}
		if (LastMessage != PC->FeedbackRevision)
		{
			Muted.Remove(Message);
			LastMessage = PC->FeedbackRevision;
		}
		if (Muted.Num())
		{
			auto Active = Alerts(PC, P);
			for (auto It = Muted.CreateIterator(); It; ++It)
				if (!Active.Contains(*It))
					It.RemoveCurrent();
		}
	}
	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
	{
		Cursor = V(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / Scale(G);
		return FReply::Unhandled();
	}
	virtual void OnMouseLeave(const FPointerEvent& E) override
	{
		Cursor = V(-1, -1);
		SLeafWidget::OnMouseLeave(E);
	}
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
	{
		if (!Owner.IsValid() || Owner->IsResearchOpen())
			return FReply::Unhandled();
		if (E.GetEffectingButton() != EKeys::LeftMouseButton && E.GetEffectingButton() != EKeys::RightMouseButton)
			return FReply::Unhandled();
		Cursor = V(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / Scale(G);
		for (int i = Regions.Num() - 1; i >= 0; --i)
			if (Regions[i].Contains(Cursor))
			{
				Activate(Regions[i], E.GetEffectingButton() == EKeys::RightMouseButton);
				return FReply::Handled();
			}
		if (Owner->IsFoundationWindowOpen())
		{
			Owner->CloseFoundationWindow();
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& G, const FPointerEvent& E) override
	{
		return OnMouseButtonDown(G, E);
	}
	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D::ZeroVector;
	}
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
	                      int32 L, const FWidgetStyle&, bool) const override
	{
		using namespace BattleStyle;
		Regions.Reset();
		auto* PC = Owner.Get();
		if (!PC || PC->IsResearchOpen() || PC->IsBattlefieldLocked())
			return L;
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		if (!P || !P->GetGrowth() || !P->GetResearch() || Scale(G) <= 0)
			return L;
		auto* R = P->GetResearch();
		auto* Growth = P->GetGrowth();
		auto* Place = PC->Placement.Get();
		auto* Selected = PC->SelectionComponent.Get();
		auto* Mode = PC->GetWorld()->GetAuthGameMode<ARTSGameMode>();
		auto* Threat = Mode ? Mode->Director.Get() : nullptr;
		auto* Victory = Mode ? Mode->Victory.Get() : nullptr;
		auto* Goal = PC->GetRelic();
		auto* F = Cast<ARTSFoundation>(Selected->GetNonUnit());
		bool Training = PC->IsFoundationWindowOpen() && F;
		const float Z = Scale(G), H = G.GetLocalSize().Y / Z, W = G.GetLocalSize().X / Z;
		const double Food = FarmRate - P->GetTotalPopulation();
		auto Num = [](int n) { return FString::FromInt(n); };
		auto grid = P->Grid();
		const auto& Stock = P->Inventory();
		const FString Values[] = {Num(P->GetResources()),
		                          Num(FMath::FloorToInt(Growth->GetFood())),
		                          Num(P->GetTotalPopulation()),
		                          FString::Printf(TEXT("%.1f /s"), R->Rate()),
		                          Num(Stock.Metal),
		                          Num(Stock.Parts),
		                          Num(Stock.Water),
		                          FString::Printf(TEXT("%+d"), grid.Supply - grid.Demand),
		                          Num(Stock.Crystal),
		                          Num(Stock.Alloy),
		                          Num(Stock.Circuit),
		                          Num(Stock.Fuel)};
		const double Changes[] = {BaseRate + MineRate + Outputs[0] - Inputs[0],
		                          Food,
		                          0,
		                          0,
		                          Outputs[1] - Inputs[1],
		                          Outputs[2] - Inputs[2],
		                          Outputs[3] - Inputs[3],
		                          0,
		                          Outputs[4] - Inputs[4],
		                          Outputs[5] - Inputs[5],
		                          Outputs[6] - Inputs[6],
		                          Outputs[7] - Inputs[7]};
		FString Deltas[12];
		for (int i = 0; i < 12; ++i)
			if (FMath::Abs(Changes[i]) > .01)
				Deltas[i] = FString::Printf(TEXT("%+.0f"), Changes[i]);
		auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		auto Box = [&](float x, float y, float w, float h, C c, int layer = 1)
		{
			FSlateDrawElement::MakeBox(Out, L + layer,
			                           G.ToPaintGeometry(V(w, h) * Z, FSlateLayoutTransform(V(x, y) * Z)),
			                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, c);
		};
		auto Panel = [&](float x, float y, float w, float h)
		{
			Box(x, y + 4, w, h, C(0, 0, 0, .22f), 0);
			Box(x, y, w, h, Ink);
			Box(x, y, w, 1, Edge, 2);
		};
		auto Font = [Z](int n, bool bold)
		{ return FCoreStyle::GetDefaultFontStyle(bold ? "Bold" : "Regular", FMath::RoundToInt(n * Z)); };
		auto Label = [&](float x, float y, const FString& s, int n, C c, bool bold = true, int layer = 6)
		{
			auto f = Font(n, bold);
			V d(Measure->Measure(FStringView(s), f));
			FSlateDrawElement::MakeText(Out, L + layer,
			                            G.ToPaintGeometry(d, FSlateLayoutTransform(V(x, y) * Z - V(0, d.Y * .5f))), s,
			                            f, ESlateDrawEffect::None, c);
			return x + d.X / Z;
		};
		auto Line = [&](TArray<V> p, C c, float w = 2)
		{
			for (auto& a : p)
				a *= Z;
			FSlateDrawElement::MakeLines(Out, L + 5, G.ToPaintGeometry(), MoveTemp(p), ESlateDrawEffect::None, c, true,
			                             w * Z);
		};
		auto Icon = [&](int id, float x, float y, C c, float k = 1.f)
		{
			auto Path = [&](TArray<V> p)
			{
				for (auto& a : p)
					a = V(x, y) + a * k;
				Line(MoveTemp(p), c, 2.2 * k);
			};
			switch (id)
			{
			case 0:
				Path({{0, -12}, {11, -6}, {11, 6}, {0, 12}, {-11, 6}, {-11, -6}, {0, -12}});
				Path({{-11, -6}, {0, 0}, {11, -6}});
				Path({{0, 0}, {0, 12}});
				break;
			case 1:
				Path({{-8, 7}, {-10, 0}, {-8, -5}, {-3, -9}, {11, -11}, {9, 2}, {6, 7}, {1, 9}, {-8, 7}});
				Path({{-12, 12}, {5, -5}});
				break;
			case 2:
				Path({{-10, 10}, {-10, 6}, {-7, 3}, {-1, 2}, {5, 3}, {8, 6}, {8, 10}, {-10, 10}});
				Path({{-5, -8}, {-3, -11}, {1, -11}, {3, -8}, {3, -5}, {1, -2}, {-3, -2}, {-5, -5}, {-5, -8}});
				break;
			case 3:
				Path({{-6, -11}, {6, -11}});
				Path({{-3, -11}, {-3, -3}, {-10, 8}, {-9, 10}, {9, 10}, {10, 8}, {3, -3}, {3, -11}});
				Path({{-6, 3}, {6, 3}});
				break;
			case 4:
				Path({{0, -13}, {10, 0}, {0, 13}, {-10, 0}, {0, -13}});
				Path({{0, -5}, {0, 5}});
				break;
			case 5:
				Path({{-10, 0}, {-9, -5}, {-4, -9}, {4, -9}, {9, -5}, {10, 0}});
				Path({{-13, 1}, {13, 1}});
				Path({{-8, 4}, {-5, 9}, {5, 9}, {8, 4}});
				Path({{0, -12}, {0, -4}});
				break;
			case 7:
				Path({{-11, 8}, {1, -4}, {5, 0}, {-7, 12}, {-11, 8}});
				Path({{-3, -8}, {3, -11}, {8, -6}, {12, -2}, {8, 2}, {-3, -8}});
				break;
			case 10:
				Path({{-12, 0}, {0, -11}, {12, 0}});
				Path({{-9, -2}, {-9, 10}, {9, 10}, {9, -2}});
				Path({{-3, 10}, {-3, 2}, {3, 2}, {3, 10}});
				break;
			case 12:
				Path({{-11, 6}, {-5, -6}, {6, -6}, {11, 6}, {-11, 6}});
				Path({{-6, 5}, {0, -6}});
				break;
			case 13:
				Path({{-11, -6}, {0, -12}, {11, -6}, {11, 6}, {0, 12}, {-11, 6}, {-11, -6}});
				Path({{-3, -3}, {3, -3}, {3, 3}, {-3, 3}, {-3, -3}});
				break;
			case 14:
				Path({{0, -12}, {8, 1}, {8, 6}, {4, 10}, {-4, 10}, {-8, 6}, {-8, 1}, {0, -12}});
				break;
			case 16:
				Path({{0, -12}, {9, -4}, {6, 7}, {0, 12}, {-6, 7}, {-9, -4}, {0, -12}, {0, 12}});
				break;
			case 17:
				Path({{-12, 5}, {-7, -4}, {4, -9}, {11, -4}, {6, 6}, {-6, 10}, {-12, 5}, {1, 1}, {6, 6}});
				break;
			case 18:
				Path({{-8, -8}, {8, -8}, {8, 8}, {-8, 8}, {-8, -8}});
				for (float j : {-4.f, 4.f})
				{
					Path({{j, -12}, {j, -8}});
					Path({{j, 8}, {j, 12}});
					Path({{-12, j}, {-8, j}});
					Path({{8, j}, {12, j}});
				}
				break;
			case 19:
				Path({{0, -12}, {10, 0}, {9, 7}, {4, 11}, {-4, 11}, {-9, 6}, {-9, -6}, {-5, -1}, {0, -12}});
				Path({{-3, 9}, {0, 2}, {4, 9}});
				break;
			case 15:
				Path({{3, -12}, {-8, 2}, {0, 2}, {-3, 12}, {9, -3}, {1, -3}, {3, -12}});
				break;
			case 11:
				Path({{0, -12}, {10, -8}, {9, 3}, {5, 8}, {0, 11}, {-5, 8}, {-9, 3}, {-10, -8}, {0, -12}});
				Path({{-5, 0}, {5, 0}});
				Path({{0, -5}, {0, 5}});
				break;
			}
		};
		int Visible = 4 + int(grid.Demand != 0 || grid.Supply != P->EconomyRules()->BaseSupply);
		for (int m = 1; m < FRTSBundle::Count; ++m)
			Visible += int(P->Discovered(m));
		const float SlotWidth = FMath::Min(152.f, (W - 308.f) / Visible);
		auto Stat = [&](int i, float left, float y)
		{
			const C colors[] = {Gold, Mint, Blue, Violet, Grey, Violet, Blue, Gold, Violet, Blue, Mint, Gold};
			constexpr float IconRadius = 12.f, TextOffset = 23.f, Gap = 10.f;
			int size = 16;
			float MainWidth = Measure->Measure(FStringView(Values[i]), Font(size, true)).X / Z;
			const float DeltaWidth =
			    !Deltas[i].IsEmpty() ? Gap + Measure->Measure(FStringView(Deltas[i]), Font(12, false)).X / Z : 0.f;
			while (size > 10 && IconRadius + TextOffset + MainWidth + DeltaWidth > SlotWidth - 8)
			{
				MainWidth = Measure->Measure(FStringView(Values[i]), Font(--size, true)).X / Z;
			}
			const float GroupWidth = IconRadius + TextOffset + MainWidth + DeltaWidth;
			const float x = left + (SlotWidth - GroupWidth) * .5f + IconRadius;
			Icon(i < 4 ? i : i + 8, x, y, colors[i]);
			const float End = Label(x + TextOffset, y, Values[i], size, i == 7 && grid.Factor() < 1 ? Red : White);
			if (!Deltas[i].IsEmpty())
				Label(End + Gap, y + 1, Deltas[i], 12, Changes[i] < 0 ? Red : Mint, false);
		};

		auto Hit = [&](float x, float y, float w, float h, Action kind, int idx = 0, FString tip = {}, FGuid order = {})
		{
			Region target{V(x, y), V(w, h), kind, idx, order, MoveTemp(tip)};
			Regions.Add(target);
			return target.Contains(Cursor);
		};
		auto Bar = [&](float x, float y, float w, float fraction, C c)
		{
			Box(x, y, w, 4, Edge, 3);
			Box(x, y, w * FMath::Clamp(fraction, 0.f, 1.f), 4, c, 4);
		};
		auto Button =
		    [&](float x, float y, float width, FString title, Action kind, int idx = 0, FString tip = {}, C col = White)
		{
			bool over = Hit(x, y, width, 42, kind, idx, tip);
			Box(x, y, width, 42, over ? Edge : Tile, 2);
			Label(x + 14, y + 21, title, 13, over ? Mint : col, false);
		};
		Panel(0, 0, W, 58);
		Hit(0, 0, W, 58, Action::Block);
		Box(0, 57, W, 1, Edge, 2);
		int columnIndex = 0;
		for (int i = 0; i < 12; ++i)
		{
			if (i >= 8 && !P->Discovered(i - 4))
				continue;
			if (i >= 4 && i <= 6 && !P->Discovered(i - 3))
				continue;
			if (i == 7 && grid.Demand == 0 && grid.Supply == P->EconomyRules()->BaseSupply)
				continue;
			float x = columnIndex++ * SlotWidth;
			Stat(i, x, 29);
			Box(x + SlotWidth, 17, 1, 24, Edge, 2);
			if (Hit(x, 0, SlotWidth, 58, Action::Stats, i))
				Box(x, 56, SlotWidth, 2, Mint, 3);
		}
		if (PC->bEconomyOpen && Tab == 3 && Victory)
		{
			const float X = (W - 1080) * .5f, Y = (H - 706) * .5f;
			Box(0, 58, W, H - 58, C(.002f, .008f, .016f, .58f), 0);
			Hit(0, 58, W, H - 58, Action::LedgerClose);
			Panel(X, Y, 1080, 706);
			Hit(X, Y, 1080, 706, Action::Block);
			Label(X + 36, Y + 44, TEXT("战略目标"), 21, White);
			Button(X + 1005, Y + 22, 42, TEXT("×"), Action::LedgerClose);
			const C Colors[] = {Red, Blue, Violet, Mint};
			using Route = ERTSRoute;
			auto Path = Route(RouteTab);
			C Accent = Colors[RouteTab];
			for (int i = 0; i < 4; i++)
			{
				float tx = X + 32 + i * 254;
				bool over = Hit(tx, Y + 92, 244, 60, Action::RouteTab, i);
				Box(tx, Y + 92, 244, 60, over || RouteTab == i ? Tile : Ink, 2);
				Icon(i == 0 ? 4 : i == 1 ? 0 : i == 2 ? 3 : 1, tx + 40, Y + 122, Colors[i]);
				Label(tx + 78, Y + 122, URTSVictory::Name(Route(i)), 16, RouteTab == i ? White : Grey);
				Box(tx, Y + 152, 244, 2, RouteTab == i ? Colors[i] : Edge, 3);
				if (Victory->Tracked == Route(i))
					Box(tx + 216, Y + 118, 7, 7, Colors[i], 3);
			}
			auto Tasks = Victory->Goals(Path);
			int Done = 0;
			for (int i = 0; i < Tasks.Num(); i++)
			{
				const auto& Row = Tasks[i];
				Done += Row.Done;
				float top = Y + 196 + 54 * i;
				if (i % 2 == 0)
					Box(X + 32, top - 24, 692, 48, Tile, 2);
				if (i + 1 < Tasks.Num())
					Box(X + 54, top, 2, 54, Edge, 3);
				Box(X + 49, top - 6, 12, 12, Row.Done ? Mint : Grey, 4);
				if (!Row.Done)
					Box(X + 51, top - 4, 8, 8, Ink, 5);
				Label(X + 80, top, Row.Name, 14, Row.Done ? Mint : White);
				Label(X + 230, top, Row.Detail, 13, Grey, false);
				if (Row.Module >= 0 && !Row.Done && Victory->Job < 0 && Victory->Won == Route::None)
				{
					auto& Plan = Victory->Rules->Modules[Row.Module];
					bool Ready = Victory->Focus(Path) && R->Has(Plan.Tech) && P->CanPay(Plan.Materials);
					Button(X + 630, top - 21, 78, TEXT("制造"), Action::Module, Row.Module, {}, Ready ? Mint : Grey);
				}
			}
			Box(X + 752, Y + 182, 1, 407, Edge, 3);
			Label(X + 786, Y + 210, Victory->Summary(Path), 18, Accent);
			bool Running = Victory->Active == Path;
			float Fraction =
			    Running ? float(Victory->Elapsed) / Victory->Duration(Path) : float(Done) / FMath::Max(1, Tasks.Num());
			Bar(X + 786, Y + 250, 253, Fraction, Accent);
			if (Path != Route::Conquest)
			{
				Label(X + 786, Y + 292, FString::Printf(TEXT("坚守   %d 秒"), Victory->Duration(Path)), 14, Grey,
				      false);
				if (Running && !Victory->Problem.IsEmpty())
					Label(X + 786, Y + 341, Victory->Problem + FString::Printf(TEXT("  %ds"), Victory->Shortage), 14,
					      Red);
				if (Path == Route::Ascension && R->Staff() == 0)
					Label(X + 786, Y + 382, TEXT("解析需要在岗研究员"), 13, Gold);
				if (Path == Route::Launch && Victory->Job >= 0)
					Label(X + 786, Y + 382, grid.Factor() < 1 ? TEXT("制造暂停 · 供电不足") : TEXT("装配中 · 电力 25"),
					      13, Gold);
			}
			if (Victory->Focus(Path))
				Button(X + 786, Y + 428, 252,
				       Path == Route::Conquest    ? TEXT("定位指挥中心")
				       : Path == Route::Ascension ? TEXT("定位遗迹")
				                                  : TEXT("定位发射场"),
				       Action::LocateGoal);
			Button(X + 786, Y + 484, 252, Victory->Tracked == Path ? TEXT("正在追踪") : TEXT("追踪目标"), Action::Track,
			       0, {}, Victory->Tracked == Path ? Mint : White);
			if (Path != Route::Conquest && Victory->Won == Route::None)
				Button(X + 786, Y + 540, 252, Running ? TEXT("中止计划") : TEXT("启动计划"), Action::BeginGoal, 0, {},
				       Running               ? Red
				       : Done == Tasks.Num() ? Accent
				                             : Grey);
			Box(X + 32, Y + 618, 1016, 1, Edge, 2);
			if (PC->GetWorld()->GetTimeSeconds() < PC->FeedbackUntil)
				Label(X + 40, Y + 658, PC->Feedback.ToString(), 14, Gold);
			else if (!Victory->Record.IsEmpty())
				Label(X + 40, Y + 658, Victory->Record, 14, Mint);
			else if (Victory->Active != Route::None)
				Label(X + 40, Y + 658, Victory->Summary(Victory->Active), 14, Gold);
			return L + 10;
		}
		if (PC->bEconomyOpen)
		{
			const float x = (W - 1080) * .5f, y = (H - 694) * .5f;
			Box(0, 58, W, H - 58, C(.002f, .008f, .016f, .58f), 0);
			Hit(0, 58, W, H - 58, Action::LedgerClose);
			Panel(x, y, 1080, 694);
			Hit(x, y, 1080, 694, Action::Block);
			Label(x + 32, y + 43, TEXT("经济概览"), 20, White);
			const TCHAR* Tabs[] = {TEXT("资源"), TEXT("生产"), TEXT("电力")};
			for (int i = 0; i < 3; ++i)
			{
				float tx = x + 269 + i * 111;
				Button(tx, y + 22, 102, Tabs[i], Action::LedgerTab, i, {}, Tab == i ? Mint : Grey);
				if (Tab == i)
					Box(tx, y + 63, 102, 2, Mint, 3);
			}
			Button(x + 1004, y + 22, 46, TEXT("×"), Action::LedgerClose);
			Box(x + 28, y + 84, 1024, 1, Edge);
			auto Field = [&](float X, float Y, const FString& S, C Col) { Label(x + X, y + Y, S, 14, Col, false); };
			auto Amount = [&](double D) { return FString::Printf(TEXT("%.1f"), D); };
			if (Tab == 0)
			{
				Field(40, 119, TEXT("材料"), Grey);
				Field(236, 119, TEXT("库存 / 容量"), Grey);
				Field(490, 119, TEXT("预留"), Grey);
				Field(616, 119, TEXT("产出 / 分"), Grey);
				Field(779, 119, TEXT("消耗 / 分"), Grey);
				Field(945, 119, TEXT("净值"), Grey);
				const auto Cap = P->Capacity(), Held = P->Reserved();
				for (int i = 0; i <= FRTSBundle::Count; ++i)
				{
					const bool IsFood = i == FRTSBundle::Count;
					const int m = IsFood ? 0 : i;
					const double OutRate = IsFood ? FarmRate : Outputs[m] + (m ? 0 : BaseRate + MineRate);
					const double Use = IsFood ? double(P->GetTotalPopulation()) : Inputs[m], Net = OutRate - Use;
					float Y = 169 + 54 * i;
					if (i % 2 == 0)
						Box(x + 28, y + Y - 25, 1024, 50, Tile, 2);
					Icon(IsFood   ? 1
					     : !i     ? 0
					     : i <= 3 ? 11 + i
					              : 12 + i,
					     x + 55, y + Y,
					     IsFood ? Mint
					     : !i   ? Gold
					            : Blue,
					     .85f);
					Field(84, Y, IsFood ? TEXT("食物") : FRTSBundle::Name(m), White);
					Field(236, Y,
					      IsFood ? Amount(Growth->GetFood()) + TEXT(" / ") + Num(Growth->GetFoodCap())
					             : Num(Stock.At(m)) + TEXT(" / ") + Num(Cap.At(m)),
					      White);
					Bar(x + 236, y + Y + 17, 150,
					    IsFood ? float(Growth->GetFood()) / FMath::Max(1, Growth->GetFoodCap())
					           : float(Stock.At(m)) / FMath::Max(1, Cap.At(m)),
					    Blue);
					Field(490, Y, IsFood ? FString(TEXT("—")) : Num(Held.At(m)), Grey);
					Field(616, Y, Amount(OutRate), White);
					Field(779, Y, Amount(Use), Grey);
					Field(945, Y, FString::Printf(TEXT("%+.1f"), Net), Net < -.01 ? Red : Net > .01 ? Mint : Grey);
				}
			}
			else
			{
				Field(40, 116, TEXT("供电  ") + Num(grid.Supply), Mint);
				Field(232, 116, TEXT("负载  ") + Num(grid.Demand), White);
				Field(426, 116, FString::Printf(TEXT("效率  %.0f%%"), 100 * grid.Factor()),
				      grid.Factor() < 1 ? Gold : Mint);
				Bar(x + 623, y + 115, 414, grid.Factor(), Mint);
				TArray<AActor*> Rows;
				for (auto Ref : Lines)
					if (auto* Actor = Ref.Get())
					{
						auto* Prod = Actor->FindComponentByClass<URTSIncomeComponent>();
						auto* Site = Cast<ARTSConstructionSite>(Actor);
						if (!Prod)
							continue;
						const auto* Mine = Cast<AExtractor>(Actor);
						const bool Powered =
						    Site ? (Site->Watts || Site->Process == ERTSProcess::Generator || Prod->IsTurbine())
						         : Mine && Mine->Electric;
						if (Tab == 1 ? (Prod->IsPaused() || Prod->IsIncomeActive()) : Powered)
							Rows.Add(Actor);
					}
				const int Last = FMath::Max(0, (Rows.Num() - 1) / 8);
				const int At = FMath::Min(Last, Page);
				if (Rows.IsEmpty())
					Field(445, 366, TEXT("暂无设施"), Grey);
				for (int r = 0; r < 8 && Rows.IsValidIndex(At * 8 + r); ++r)
				{
					auto* Actor = Rows[At * 8 + r];
					auto* Site = Cast<ARTSConstructionSite>(Actor);
					auto* Mine = Cast<AExtractor>(Actor);
					auto* Prod = Actor->FindComponentByClass<URTSIncomeComponent>();
					float Y = 177 + r * 59;
					const bool Active = Prod->IsIncomeActive() || Prod->IsPaused();
					FString name = Site ? Site->Label() : Prod->IsCrystal() ? TEXT("晶矿采集机") : TEXT("采矿机");
					auto* Rec = Prod->Recipe();
					FString state = Active ? Prod->Blocked() : FString();
					int power = Site ? -Site->Watts : Mine && Mine->Electric && state != TEXT("矿脉枯竭") ? -8 : 0;
					if (Site && Site->Process == ERTSProcess::Generator)
						power = P->EconomyRules()->GeneratorSupply;
					if (Prod->HasFuel())
						power = 100;
					if (Prod->IsPaused())
						power = 0;
					if (Hit(x + 28, y + Y - 26, 1024, 52, Action::LedgerFocus))
						Box(x + 28, y + Y - 26, 1024, 52, Edge, 2);
					else if (r % 2 == 0)
						Box(x + 28, y + Y - 26, 1024, 52, Tile, 2);
					Regions.Last().Target = Actor;
					Field(44, Y, name, White);
					if (Tab == 2)
						Field(246, Y, FString::Printf(TEXT("%+d"), power), power > 0 ? Mint : Gold);
					else if (Rec && Prod->CanSwitch())
					{
						Button(x + 220, y + Y - 21, 146, Rec->Title, Action::LedgerSwitch, 0, {}, Mint);
						Regions.Last().Target = Actor;
					}
					else
						Field(233, Y,
						      Rec                                    ? Rec->Title
						      : Prod->IsTurbine()                    ? TEXT("燃料发电")
						      : Prod->Kind() == ERTSIncomeType::Food ? TEXT("食物")
						      : Prod->IsCrystal()                    ? TEXT("晶矿")
						                                             : TEXT("矿石"),
						      Grey);
					Field(411, Y, state.IsEmpty() ? TEXT("运行中") : state, state.IsEmpty() ? Mint : Gold);
					if (Active)
					{
						Bar(x + 696, y + Y, 175, Prod->GetProgress(), Mint);
						Button(x + 943, y + Y - 21, 90, Prod->IsPaused() ? TEXT("恢复") : TEXT("暂停"),
						       Action::LedgerPause);
						Regions.Last().Target = Actor;
					}
				}
				if (Last > 0)
				{
					Button(x + 750, y + 630, 86, TEXT("上一页"), Action::LedgerPage, -1);
					Field(859, 651, Num(At + 1) + TEXT(" / ") + Num(Last + 1), Grey);
					if (At < Last)
						Button(x + 945, y + 630, 86, TEXT("下一页"), Action::LedgerPage, 1);
				}
			}
			return L + 10;
		}
		if (Threat)
		{
			const float left = W - 302;
			const int Level = Threat->Tier();
			const C tint = Level <= 1 ? Grey : Level <= 3 ? Gold : Red;
			for (int i = 0; i < 5; ++i)
			{
				float height = 8 + i * 4;
				Box(left + 10 + i * 12, 42 - height, 8, height, i < Level ? tint : Edge, 3);
			}
			if (Hit(left, 0, 84, 58, Action::Notice, Incoming, Threat->Status()))
				Box(left, 56, 84, 2, tint, 3);
			Box(W - 218, 17, 1, 24, Edge, 2);
		}
		if (Victory && Victory->Rules)
		{
			auto Route = Victory->Active != ERTSRoute::None ? Victory->Active : Victory->Tracked;
			float x = W - 194;
			Icon(4, x, 29, Gold);
			Label(x + 24, 29, Victory->Active != ERTSRoute::None ? Victory->Summary(Route) : FString(TEXT("战略目标")),
			      14, White);
			if (Goal && Goal->GetFraction() > 0 && !Goal->Controlled)
				Bar(x - 12, 54, 186, Goal->GetFraction(), Gold);
			Hit(x - 20, 0, 214, 58, Action::Objectives, 0, Victory->Summary(Route));
		}
		static const FSlateRoundedBoxBrush Disc(C::White, 32.f);
		auto Circle = [&](float x, float y, float r, C c, int layer)
		{
			FSlateDrawElement::MakeBox(
			    Out, L + layer, G.ToPaintGeometry(V(2 * r, 2 * r) * Z, FSlateLayoutTransform(V(x - r, y - r) * Z)),
			    &Disc, ESlateDrawEffect::None, c);
		};

		int Slot = 0;
		for (int id : Alerts(PC, P))
		{
			if (Muted.Contains(id))
				continue;
			FString tip;
			C color = Gold;
			int icon = 4;
			switch (id)
			{
			case Power:
				icon = 15;
				color = Red;
				tip = FString::Printf(TEXT("供电不足  %.0f%%"), P->Grid().Factor() * 100);
				break;
			case Storage:
				icon = 0;
				tip = TEXT("仓储已满");
				break;
			case Depleted:
				icon = 16;
				tip = TEXT("矿脉枯竭");
				color = Gold;
				break;
			case Shortage:
				icon = 13;
				tip = Stalled.IsValid() ? Stalled->Label() + TEXT(" · ") + Stalled->GetProduction()->Blocked()
				                        : FString();
				break;
			case Incoming:
				icon = 4;
				color = Red;
				tip = Threat ? Threat->Intel() : FString();
				break;
			case Assault:
				icon = 10;
				color = Red;
				tip = TEXT("基地遭到攻击");
				break;
			case Hunger:
			{
				icon = 1;
				color = Red;
				int t = Growth->GetHungerSeconds();
				tip = FString::Printf(TEXT("缺粮 · %d 秒后减员"), t < 120 ? 120 - t : 30 - (t - 120) % 30);
				break;
			}
			case Deficit:
				icon = 1;
				tip = FString::Printf(TEXT("食物赤字  %.1f /分"), Food);
				break;
			case Full:
				icon = 2;
				tip = TEXT("人口已达上限");
				break;
			case Blocked:
				icon = 10;
				tip = TEXT("基地出口受阻");
				break;
			case Idle:
				icon = 3;
				color = Violet;
				tip = TEXT("研究队列为空");
				break;
			case Contest:
				color = Red;
				tip = TEXT("遗迹争夺中");
				break;
			case Message:
				color = Blue;
				icon = 11;
				tip = PC->Feedback.ToString();
				break;
			}
			float x = 49 + Slot++ * 62;
			bool over = Hit(x - 26, 75, 52, 52, Action::Notice, id, tip);
			Circle(x, 104, 26, C(0, 0, 0, .22f), 0);
			Circle(x, 101, 26, color, 1);
			Circle(x, 101, over ? 23 : 24, over ? Tile : Ink, 2);
			Icon(icon, x, 101, color);
		}
		const int nav[] = {10, 5, 0, 4};
		const TCHAR* dest[] = {TEXT("基地"), TEXT("工人"), TEXT("矿点"), TEXT("遗迹")};
		for (int i = 0; i < 4; ++i)
		{
			float y = H * .44f - 96 + i * 64;
			Panel(W - 80, y - 28, 56, 56);
			bool over = Hit(W - 80, y - 28, 56, 56, Action::Focus, i, dest[i]);
			Icon(nav[i], W - 52, y, over ? Mint : White);
		}
		if (auto* Surface = RTSWorld::Map(PC->GetWorld());
		    Surface && PC->GetPawn() && !Place->IsActive() && !Training && !Surface->Sight.IsEmpty())
		{
			constexpr float Left = 34, Top = 152, Step = 3, Width = Step * RTSWorld::Cells;
			Panel(Left - 10, Top - 10, Width + 20, Width + 50);
			Box(Left, Top, Width, Width, C(.009f, .026f, .039f), 2);
			Hit(Left, Top, Width, Width, Action::Minimap);
			const C Palette[] = {C(.04f, .23f, .37f), C(.44f, .34f, .17f), C(.18f, .34f, .19f), C(.12f, .25f, .13f),
			                     C(.05f, .16f, .12f), C(.28f, .29f, .32f), C(.36f, .28f, .16f)};
			for (int32 I = 0; I < Surface->Sight.Num(); ++I)
			{
				if (!Surface->Sight[I])
					continue;
				C Color = Palette[Surface->Layout.Tiles[I]];
				if (Surface->Sight[I] == 1)
					Color = C(Color.R * .48f, Color.G * .48f, Color.B * .48f);
				Box(Left + I / RTSWorld::Cells * Step, Top + Width - (I % RTSWorld::Cells + 1) * Step, Step, Step,
				    Color, 3);
			}
			auto Pin = [&](FVector Point)
			{
				Point = RTSWorld::Wrap(Point);
				return V(Left + Width * (.5 + Point.Y / RTSWorld::Side), Top + Width * (.5 - Point.X / RTSWorld::Side));
			};
			for (auto Ref : Surface->Objects)
			{
				auto* Actor = Ref.Get();
				if (!Actor || Actor->IsHidden() || Surface->Concealed(Actor))
					continue;
				const V Dot = Pin(Actor->GetActorLocation());
				const bool Unit = Actor->IsA<ARTSUnit>();
				const float DotRadius = Unit ? 2 : 3;
				const C Color = PC->CanControlActor(Actor)      ? Mint
				                : Actor == Goal                 ? Gold
				                : Actor->IsA<ARTSCrystalNode>() ? Violet
				                : Actor->IsA<AResourceNode>()   ? Blue
				                                                : Red;
				Box(Dot.X - DotRadius, Dot.Y - DotRadius, 2 * DotRadius, 2 * DotRadius, Color, 4);
			}
			// 视口框在边界两侧分段绘制，避免越过地图边框。
			const V At = Pin(PC->GetPawn()->GetActorLocation());
			auto EdgeSegment = [&](float X, float Y, float DX, float DY)
			{
				for (int32 I = -1; I <= 1; ++I)
					for (int32 J = -1; J <= 1; ++J)
					{
						const float A = X + Width * I, B = Y + Width * J;
						const float X0 = FMath::Max(A, Left), Y0 = FMath::Max(B, Top);
						const float X1 = FMath::Min(A + DX, Left + Width), Y1 = FMath::Min(B + DY, Top + Width);
						if (X1 > X0 && Y1 > Y0)
							Box(X0, Y0, X1 - X0, Y1 - Y0, White, 5);
					}
			};
			for (float Sign : {-1.f, 1.f})
			{
				EdgeSegment(At.X - 10, At.Y + Sign * 7, 21, 1);
				EdgeSegment(At.X + Sign * 10, At.Y - 7, 1, 15);
			}
			Label(Left, Top + Width + 19, FString::Printf(TEXT("种子  %d"), Surface->ActiveSeed), 14, Grey, false);
			const TCHAR* Types[] = {TEXT("随机"), TEXT("平原"), TEXT("峡谷"), TEXT("湖泊"),
			                        TEXT("森林"), TEXT("盆地"), TEXT("群山")};
			Label(Left + Width - 40, Top + Width + 19, Types[static_cast<int>(Surface->Layout.Type)], 14, Mint);
		}
		const int tabs[] = {7, 11, 3};
		const TCHAR* title[] = {TEXT("建造"), TEXT("训练"), TEXT("科技")};
		const Action commands[] = {Action::Build, Action::Train, Action::Research};
		for (int i = 0; i < 3; ++i)
		{
			float x = 24 + i * 128;
			bool active = Hit(x, H - 82, 120, 58, commands[i]) || (i == 0 && Place->IsActive()) || (i == 1 && Training);
			Panel(x, H - 82, 120, 58);
			if (active)
				Box(x, H - 82, 120, 3, Mint, 3);
			Icon(tabs[i], x + 30, H - 53, active ? Mint : Grey);
			Label(x + 57, H - 53, title[i], 15, White, false);
		}
		// 建造和训练只展示原始目录中的项目，操作仍由控制器和组件校验。
		if (Place->IsActive())
		{
			int count = 0;
			for (int i = 0; i < Place->Catalog.Num(); ++i)
			{
				if (!Place->Catalog[i])
					continue;
				auto* Type = Place->Catalog[i].GetDefaultObject();
				if (!Type || !R->Has(Type->Unlock))
					continue;
				float x = 24 + 160 * (count % 3), y = H - 174 - 86 * (count / 3);
				++count;
				Panel(x, y, 152, 78);
				float time = Type->GetBuildSeconds() * (R->Has(ERTSTech::Construction) ? .75f : 1.f);
				int price = Type->Price(R);
				auto bill = Type->Quote(R);
				FString summary = bill.Describe() + FString::Printf(TEXT("   ·   %gs"), time);
				if (Type->Watts)
					summary += TEXT("   电力 -") + Num(Type->Watts);
				if (Type->Process == ERTSProcess::Generator)
					summary += TEXT("   电力 +") + Num(P->EconomyRules()->GeneratorSupply);
				if (Type->Process == ERTSProcess::Warehouse)
					summary += TEXT("   扩容 ") + P->EconomyRules()->Expansion.Describe();
				if (Type->Process == ERTSProcess::Depot)
					summary += TEXT("   仓库容量 ×3");
				if (Type->Process == ERTSProcess::Turbine)
					summary += TEXT("   电力 +100   燃料 -2 / 10s");
				if (Type->Process == ERTSProcess::Workshop)
					summary += TEXT("   岗位 1");
				bool over = Hit(x, y, 152, 78, Action::Plan, i, summary);
				if (over || Place->Choice == i)
					Box(x, y, 152, 3, Mint, 3);
				if (i < 6)
					Label(x + 13, y + 23, Num(i + 1), 12, Grey);
				Label(x + 38, y + 23, Type->Label(), 14, White, false);
				const auto lack = P->Missing(bill);
				if (bill.Parts)
				{
					float xx = x + 12;
					for (int m : {0, 1, 2, 5})
					{
						if (!bill.At(m))
							continue;
						Icon(!m       ? 0
						     : m == 5 ? 17
						              : m + 11,
						     xx, y + 55,
						     m == 0   ? Gold
						     : m == 1 ? Grey
						     : m == 2 ? Violet
						              : Blue,
						     .55f);
						Label(xx + 10, y + 55, Num(bill.At(m)), 11, lack.At(m) > 0 ? Red : White);
						xx += m == 0 ? 41.f : 34.f;
					}
				}
				else
				{
					Icon(0, x + 22, y + 55, Gold, .68f);
					Label(x + 39, y + 55, Num(price), 13, lack.Ore ? Red : Gold);
					if (bill.Metal)
					{
						Icon(12, x + 93, y + 55, Grey, .7f);
						Label(x + 111, y + 55, Num(bill.Metal), 13, lack.Metal ? Red : Grey);
					}
					else
						Label(x + 84, y + 55, FString::Printf(TEXT("%gs"), time), 12, Grey, false);
				}
			}
			if (Place->Choice != INDEX_NONE)
			{
				Button(408, H - 74, 86, TEXT("旋转"), Action::Rotate);
				Button(502, H - 74, 86, TEXT("取消"), Action::Back);
			}
			if (!Place->GetStatus().IsEmpty())
			{
				FString s = Place->GetStatus().ToString();
				Panel(24, H - 218 - 86 * ((count - 1) / 3), 472, 38);
				Label(40, H - 199 - 86 * ((count - 1) / 3), s, 13, Gold, false);
			}
		}
		if (Training)
		{
			auto Queue = F->GetQueueSnapshot();
			// 保持兵种卡和关闭按钮不动，避免连续点击时误触取消。
			const float y = H - 241;
			const float queueTop = y - Queue.Num() * 45 - 8;
			if (!Queue.IsEmpty())
			{
				Panel(24, queueTop, 516, Queue.Num() * 45);
				Hit(24, queueTop, 516, Queue.Num() * 45, Action::Block);
			}
			auto Definitions = F->GetTrainableDefinitions();
			float trainingWidth = FMath::Max(516, 18 + Definitions.Num() * 166);
			Panel(24, y, trainingWidth, H - 94 - y);
			Hit(24, y, trainingWidth, H - 94 - y, Action::Block);
			Label(42, y + 27, FString::Printf(TEXT("训练   %d / %d"), Queue.Num(), F->GetQueueCapacity()), 15, White);
			Label(205, y + 27, TEXT("可用平民  ") + Num(P->AvailableCivilians()), 13, Grey, false);
			Button(468, y + 6, 62, TEXT("关闭"), Action::Back);
			int column = 0;
			for (auto* D : Definitions)
			{
				float x = 36 + 166 * column++;
				int price = D->TrainingCost;
				auto bill = F->TrainingBill(D);
				FString description =
				    bill.Describe() +
				    FString::Printf(TEXT("   %gs   "), D->TrainingTime * (R->Has(ERTSTech::Drill) ? .75f : 1.f)) +
				    D->RoleDescription.ToString();
				if (!description.IsEmpty())
					description += TEXT("   ·   ");
				description += FString::Printf(TEXT("生命 %d   移速 %.0f"), D->MaxHealth, D->MoveSpeed);
				bool over = Hit(x, y + 57, 160, 76, Action::Order, int(D->UnitType), description);
				Box(x, y + 57, 160, 76, over ? Edge : Tile, 2);
				Label(x + 12, y + 78, D->DisplayName.ToString(), 14, White);
				Icon(2, x + 111, y + 78, Blue, .65f);
				Label(x + 127, y + 78, Num(D->PopulationCost), 12, Blue);
				Icon(0, x + 19, y + 109, Gold, .65f);
				Label(x + 36, y + 109, Num(price), 13, P->Missing(bill).Ore ? Red : Gold);
				if (bill.Parts)
				{
					Icon(13, x + 77, y + 109, Violet, .6f);
					Label(x + 89, y + 109, Num(bill.Parts), 12, P->Missing(bill).Parts ? Red : Grey);
					Icon(bill.Alloy ? 17 : 18, x + 118, y + 109, Blue, .6f);
					Label(x + 130, y + 109, Num(bill.Alloy + bill.Circuit), 12,
					      (P->Missing(bill).Alloy || P->Missing(bill).Circuit) ? Red : Grey);
				}
				else if (bill.Metal)
				{
					Icon(12, x + 98, y + 109, Grey, .7f);
					Label(x + 118, y + 109, Num(bill.Metal), 12, P->Missing(bill).Metal ? Red : Grey);
				}
				else
					Label(x + 91, y + 109,
					      FString::Printf(TEXT("%gs"), D->TrainingTime * (R->Has(ERTSTech::Drill) ? .75f : 1.f)), 12,
					      Grey, false);
			}
			for (int i = 0; i < Queue.Num(); ++i)
			{
				float row = queueTop + 2 + i * 45;
				auto& Q = Queue[i];
				Label(44, row + 20, Num(i + 1), 12, Grey);
				Label(77, row + 20, Q.UnitName.ToString(), 13, White, false);
				float progress = 0, secs = Q.Duration;
				if (!i)
				{
					F->TryGetFrontProgress(progress, secs);
					Bar(180, row + 18, 142, progress, Mint);
				}
				Label(336, row + 20,
				      Q.bWaitingForSpace ? FString(TEXT("出口受阻")) : FString::Printf(TEXT("%.1fs"), secs), 12,
				      Q.bWaitingForSpace ? Red : Grey);
				bool over = Hit(448, row + 2, 80, 36, Action::Cancel, i, {}, Q.OrderId);
				Box(448, row + 2, 80, 36, over ? Edge : Tile, 2);
				Label(469, row + 20, TEXT("取消"), 13, over ? Red : White, false);
			}
		}
		// 右下角只显示选择摘要和设施管理操作，单位行为由战场目标决定。
		const auto& Units = Selected->GetUnits();
		if (!Units.IsEmpty())
		{
			int health = 0, maximum = 0, count = 0;
			TMap<FString, int> groups;
			ARTSUnit* single = nullptr;
			for (auto Ref : Units)
			{
				auto* U = Ref.Get();
				if (!PC->CanControlActor(U))
					continue;
				auto* Hp = U->GetHealthComponent();
				if (!Hp)
					continue;
				health += Hp->GetHealth();
				maximum += Hp->GetMaxHealth();
				++count;
				single = U;
				FString name = U->GetDefinition() ? U->GetDefinition()->DisplayName.ToString() : FString();
				if (name.IsEmpty())
					name = TEXT("平民");
				++groups.FindOrAdd(name);
			}
			if (count)
			{
				FString detail;
				for (auto& pair : groups)
					detail += FString::Printf(TEXT("%s × %d    "), *pair.Key, pair.Value);
				const FString name = groups.Num() == 1 ? groups.CreateConstIterator().Key() : FString(TEXT("编队"));
				const float width = count == 1 ? 256 : 342, x = W - 24 - width, y = H - 82;
				Panel(x, y, width, 58);
				Hit(x, y, width, 58, Action::Inspect, 0, count > 1 ? detail : FString());
				Box(x + 8, y + 8, 42, 42, Tile, 2);
				Icon(count == 1 && single->GetUnitType() == ERTSUnitType::Worker ? 5 : 2, x + 29, y + 29, Mint);
				Label(x + 65, y + 22, count == 1 ? name : name + TEXT(" × ") + Num(count), 14, White);
				Label(x + width - (count == 1 ? 99 : 135), y + 22, Num(health) + TEXT(" / ") + Num(maximum), 12, Grey);
				Bar(x + 65, y + 43, width - 81, maximum ? float(health) / maximum : 0, Mint);
				if (count == 1)
				{
					auto* Builder = single->FindComponentByClass<URTSBuilderComponent>();
					float fraction = 0, seconds = 0;
					if (Builder && Builder->TryGetBuildProgress(fraction, seconds))
					{
						Panel(x, y - 56, width, 50);
						Label(x + 16, y - 35, FString::Printf(TEXT("施工   %.1fs"), seconds), 13, Gold);
						Bar(x + 16, y - 16, width - 32, fraction, Gold);
					}
				}
			}
		}
		else if (auto* Other = Selected->GetNonUnit())
		{
			const float x = W - 398, y = H - 114;
			Panel(x, y, 374, 90);
			Hit(x, y, 374, 90, Action::Inspect);
			FString name = F ? TEXT("基地") : TEXT("采矿设施"), detail;
			float fraction = -1;
			if (auto* node = Cast<AResourceNode>(Other->GetOwner()))
			{
				if (auto* Mine = Cast<AExtractor>(Other))
				{
					name = node->IsA<ARTSCrystalNode>() ? TEXT("晶矿采集机") : TEXT("采矿机");
					if (Mine->Electric)
						name += TEXT(" · 电驱");
					else if (R->Has(ERTSTech::Electric) && node->RemainingOre() != 0)
						Button(x + 232, y + 39, 120, TEXT("电驱升级"), Action::Upgrade, 0,
						       FRTSBundle(20, 3, 2).Describe());
				}
				detail = node->RemainingOre() < 0 ? FString(TEXT("无限矿脉"))
				                                  : TEXT("剩余储量  ") + Num(node->RemainingOre());
			}
			if (F)
			{
				float left = 0;
				detail = FString::Printf(TEXT("训练  %d / %d"), F->GetTrainingCount(), F->GetQueueCapacity());
				if (F->TryGetFrontProgress(fraction, left))
					detail += FString::Printf(TEXT("    %.1fs"), left);
				if (F->GetProductionState() == ERTSProductionState::WaitingForSpace)
					detail = TEXT("出口受阻");
				Button(x + 271, y + 39, 90, Training ? TEXT("收起") : TEXT("训练"), Action::Train);
			}
			if (auto* Site = Cast<ARTSConstructionSite>(Other))
			{
				name = Site->Label();
				if (!Site->IsBuilt())
				{
					fraction = Site->Fraction();
					detail = FString::Printf(TEXT("%s  %.0f%%"), Site->IsReserved() ? TEXT("施工中") : TEXT("等待工人"),
					                         fraction * 100);
				}
				else
				{
					if (Site->Process == ERTSProcess::Generator)
						detail = TEXT("电力 +") + Num(P->EconomyRules()->GeneratorSupply);
					if (Site->Process == ERTSProcess::Warehouse)
						detail = TEXT("仓储扩容 ×1");
					auto* LineProd = Site->GetProduction();
					if (auto* row = LineProd->Recipe())
					{
						FString recipe = row->Input.Describe();
						if (!recipe.IsEmpty())
							recipe += TEXT(" → ");
						recipe += LineProd->Outputs().Describe() + FString::Printf(TEXT("  / %gs"), row->Seconds);
						Panel(x, y - 98, 374, 90);
						Hit(x, y - 98, 374, 90, Action::Block);
						Label(x + 12, y - 77, recipe, 13, White, false);
						if (!LineProd->CanSwitch())
							Label(x + 16, y - 31, row->Title, 13, Grey);
						else
							Button(x + 12, y - 52, 134, row->Title, Action::Recipe, 0, TEXT("切换配方 · 重置进度"),
							       Mint);
						Button(x + 156, y - 52, 78, LineProd->IsPaused() ? TEXT("恢复") : TEXT("暂停"), Action::Pause);
						auto reason = LineProd->Blocked();
						if (Measure->Measure(FStringView(reason), Font(12, false)).X / Z > 120)
						{
							Hit(x + 240, y - 52, 125, 42, Action::Block, 0, reason);
							reason = TEXT("缺少原料");
						}
						Label(x + 243, y - 32, reason, 12, Gold, false);
						detail = FString::Printf(TEXT("电力 -%d   %.0f%%"), Site->Watts, LineProd->GetProgress() * 100);
						fraction = LineProd->GetProgress();
					}
					if (Site->Process == ERTSProcess::Depot)
						detail = TEXT("仓储扩容 ×3");
					if (LineProd->IsTurbine())
					{
						detail = LineProd->Blocked().IsEmpty() ? FString(TEXT("电力 +100   燃料 -2 / 10s"))
						                                       : LineProd->Blocked();
						fraction = LineProd->GetProgress();
						Button(x + 250, y + 39, 90, LineProd->IsPaused() ? TEXT("恢复") : TEXT("暂停"), Action::Pause);
					}
					if (auto* Lab = Cast<ARTSWorkplace>(Site); Lab && !Site->Automated)
					{
						detail =
						    FString::Printf(TEXT("岗位 %d/%d   途中 %d"), Lab->Staff(), Lab->Seats(), Lab->Incoming());
						Button(x + 190, y + 39, 74, TEXT("撤回"), Action::Withdraw);
					}
					if (auto* Farm = Cast<ARTSPlanter>(Site))
					{
						auto* Prod = Farm->GetProduction();
						detail = FString::Printf(TEXT("食物  +%d /轮"), Prod->Yield());
						if (!Prod->Blocked().IsEmpty())
							detail = Prod->Blocked();
						else if (Farm->IsA<ARTSGreenhouse>())
							detail += TEXT("   水 -") + Num(Prod->Inputs().Water);
						fraction = Prod->GetProgress();
						Button(x + 190, y + 39, 74, Prod->IsPaused() ? TEXT("恢复") : TEXT("暂停"), Action::Pause);
					}
					if (Site->GetHousing())
						detail = TEXT("居住容量  +") + Num(Site->GetHousing());
					if (Site->CanUpgrade(R))
						Button(x + 270, y + 39, 94,
						       Site->IsUpgraded() ? FString(TEXT("无人化")) : TEXT("升级 ") + Num(Site->UpgradeCost(R)),
						       Action::Upgrade, 0, Site->UpgradeBill(R).Describe(),
						       P->CanPay(Site->UpgradeBill(R)) ? White : Red);
				}
			}
			Label(x + 16, y + 21, name, 15, White);
			if (auto* Hp = Other->FindComponentByClass<URTSHealthComponent>())
				Label(x + 195, y + 21, Num(Hp->GetHealth()) + TEXT(" / ") + Num(Hp->GetMaxHealth()), 13, Grey);
			Label(x + 16, y + 57, detail, 13, Grey, false);
			if (fraction >= 0)
				Bar(x + 16, y + 78, 159, fraction, Mint);
		}
		// 详情层绘制在通知和菜单之上，不额外占用战场的命中区域。
		const Region* Hot = nullptr;
		for (int i = Regions.Num() - 1; i >= 0; --i)
			if (Regions[i].Contains(Cursor))
			{
				Hot = &Regions[i];
				break;
			}
		if (Hot && Hot->Kind == Action::Stats)
		{
			int id = Hot->Index;
			TArray<TPair<FString, FString>> rows;
			auto Row = [&](FString key, FString value) { rows.Emplace(MoveTemp(key), MoveTemp(value)); };
			if (id == 0)
			{
				Row(TEXT("矿石"), Num(Stock.Ore) + TEXT(" / ") + Num(P->Capacity().Ore));
				Row(TEXT("加工 /分"), FString::Printf(TEXT("%.1f"), Inputs[0] > 0 ? -Inputs[0] : 0.));
				Row(TEXT("基地 /分"), FString::Printf(TEXT("+%.1f"), BaseRate));
				Row(TEXT("矿场 /分"), FString::Printf(TEXT("+%.1f"), MineRate));
				Row(TEXT("预留"), Num(P->GetReservedResources()));
				Row(TEXT("可用"), Num(P->GetSpendable()));
			}
			if ((id >= 4 && id <= 6) || id >= 8)
			{
				int m = id >= 8 ? id - 4 : id - 3;
				Row(FRTSBundle::Name(m), Num(Stock.At(m)) + TEXT(" / ") + Num(P->Capacity().At(m)));
				Row(TEXT("生产 /分"), FString::Printf(TEXT("+%.1f"), Outputs[m]));
				Row(TEXT("消耗 /分"), FString::Printf(TEXT("%.1f"), Inputs[m] > 0 ? -Inputs[m] : 0.));
				Row(TEXT("预留"), Num(P->Reserved().At(m)));
				Row(TEXT("可用"), Num(Stock.At(m) - P->Reserved().At(m)));
			}
			if (id == 7)
			{
				Row(TEXT("供电"), Num(grid.Supply));
				Row(TEXT("负载"), Num(grid.Demand));
				Row(TEXT("效率"), FString::Printf(TEXT("%.0f%%"), 100 * grid.Factor()));
			}
			if (id == 1)
			{
				Row(TEXT("食物"), FString::Printf(TEXT("%.1f / %d"), Growth->GetFood(), Growth->GetFoodCap()));
				Row(TEXT("生产 /分"), FString::Printf(TEXT("+%.1f"), FarmRate));
				Row(TEXT("口粮 /分"), TEXT("-") + Num(P->GetTotalPopulation()));
			}
			if (id == 2)
			{
				Row(TEXT("人口"), Values[2] + TEXT(" / ") + Num(P->GetPopulationCap()));
				Row(TEXT("平民"), Num(P->GetCivilianPopulation()));
				Row(TEXT("工人"), Num(Counts[0]));
				Row(TEXT("侦察兵"), Num(Counts[1]));
				Row(TEXT("士兵"), Num(Counts[2]));
				if (Counts[3])
					Row(TEXT("重装兵"), Num(Counts[3]));
				if (Counts[4])
					Row(TEXT("狙击手"), Num(Counts[4]));
				Row(TEXT("训练预留"), Num(P->GetReservedPopulation()));
				double rate = Growth->GetRate();
				Row(TEXT("增长"), FString::Printf(TEXT("%.0f%%"), 100 * Growth->GetProgress()));
				if (rate > 0)
					Row(TEXT("预计"), Num(FMath::CeilToInt((1 - Growth->GetProgress()) / rate)) + TEXT(" 秒"));
			}
			if (id == 3)
			{
				auto tech = R->Current();
				Row(TEXT("科技"), tech == ERTSTech::None ? FString(TEXT("待选")) : R->Row(tech).Title);
				Row(TEXT("研究员"), Num(R->Staff()));
				if (tech != ERTSTech::None)
					Row(TEXT("进度"), FString::Printf(TEXT("%.1f / %d"), R->Points(tech), R->Row(tech).Cost));
			}
			float x = Hot->Pos.X;
			Box(x, 66, 252, rows.Num() * 38 + 18, C(.005f, .012f, .023f, 1), 7);
			for (int i = 0; i < rows.Num(); ++i)
			{
				float y = 94 + 38 * i;
				Label(x + 16, y, rows[i].Key, 13, i ? Grey : Mint, false, 8);
				Label(x + 118, y, rows[i].Value, 13, White, true, 8);
			}
		}
		else if (Hot && !Hot->Tip.IsEmpty())
		{
			float width = Measure->Measure(FStringView(Hot->Tip), Font(13, false)).X / Z + 32;
			float x = FMath::Clamp(Hot->Pos.X, 12.f, W - width - 12);
			float y = Hot->Pos.Y < 130 ? Hot->Pos.Y + Hot->Size.Y + 10 : Hot->Pos.Y - 54;
			Box(x, y, width, 44, Ink, 7);
			Label(x + 16, y + 22, Hot->Tip, 13, White, false, 8);
		}
		if (!PC->Feedback.IsEmpty() && PC->GetWorld()->GetTimeSeconds() < PC->FeedbackUntil && !Muted.Contains(Message))
		{
			auto s = PC->Feedback.ToString();
			float width = Measure->Measure(FStringView(s), Font(13, false)).X / Z + 36;
			Box((W - width) / 2, 74, width, 42, Ink, 3);
			Label((W - width) / 2 + 18, 95, s, 13, White, false);
		}
		return L + 10;
	}
};
TSharedRef<SWidget> MakeRTSBattleHUD(ARTSPlayerController* PC)
{
	return SNew(SRTSBattleHUD, PC);
}
