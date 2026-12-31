#include "RTSPlacementComponent.h"
#include "Buildings/RTSResearchLab.h"
#include "RTSPlayerController.h"
#include "RTSSelectionComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSRelic.h"
#include "Units/RTSUnit.h"
#include "Engine/EngineTypes.h"
#include "Engine/OverlapResult.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

URTSPlacementComponent::URTSPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Catalog = {ARTSPlanter::StaticClass(),    ARTSHouse::StaticClass(),   ARTSResearchLab::StaticClass(),
	           ARTSGreenhouse::StaticClass(), ARTSGranary::StaticClass(), ARTSTower::StaticClass()};
}

ARTSUnit* URTSPlacementComponent::BuilderFor(FVector Point) const
{
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || !PC->HasAuthority() || PC->IsBattlefieldLocked() || PC->IsFoundationWindowOpen())
		return nullptr;
	ARTSUnit* Best = nullptr;
	for (auto Ref : PC->FindComponentByClass<URTSSelectionComponent>()->GetUnits())
	{
		auto* Unit = Ref.Get();
		if (!PC->CanControlActor(Unit) || Unit->IsConstructing() || !Unit->FindComponentByClass<URTSBuilderComponent>())
			continue;
		if (!Best || FVector::DistSquared2D(Unit->GetActorLocation(), Point) <
		                 FVector::DistSquared2D(Best->GetActorLocation(), Point))
			Best = Unit;
	}
	return Best;
}

FString URTSPlacementComponent::Check(const ARTSConstructionSite* Type, ARTSUnit* Worker, FVector& Center,
                                      FRotator Rotation) const
{
	if (!Worker || !Type || Center.ContainsNaN())
		return TEXT("请选择可用工人");
	auto* PC = GetOwner<ARTSPlayerController>();
	auto* Account = PC->GetPlayerState<ARTSPlayerState>();
	if (!Account || !Account->GetResearch()->Has(Type->Unlock))
		return TEXT("需要前置科技");
	auto* World = GetWorld();
	const FVector Half = Type->HalfSize();
	FCollisionQueryParams Query;
	for (TActorIterator<ARTSUnit> It(World); It; ++It)
		Query.AddIgnoredActor(*It);
	// 中心、四角、四边都必须落在合法地面。
	double Lowest = DBL_MAX, Highest = -DBL_MAX;
	for (int32 i = -1; i <= 1; ++i)
		for (int32 j = -1; j <= 1; ++j)
		{
			const FVector Pos = Center + Rotation.RotateVector({i * Half.X, j * Half.Y, 0});
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Pos + FVector(0, 0, 500), Pos - FVector(0, 0, 500),
			                                     ECC_Visibility, Query) ||
			    !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("RTSGround")))
				return TEXT("需要完整空地");
			if (Hit.ImpactNormal.Z < .985)
				return TEXT("坡度过大");
			Lowest = FMath::Min(Lowest, Hit.ImpactPoint.Z);
			Highest = FMath::Max(Highest, Hit.ImpactPoint.Z);
		}
	if (Highest - Lowest > 10)
		return TEXT("地面高差过大");
	Center.Z = Highest;
	// 使用与最终实体一致的旋转盒，检查采样点之间的细墙、矿点和未开工地基。
	TArray<FOverlapResult> Hits;
	World->OverlapMultiByObjectType(Hits, Center + FVector(0, 0, Half.Z + 1), Rotation.Quaternion(),
	                                FCollisionObjectQueryParams::AllObjects,
	                                FCollisionShape::MakeBox(Half + FVector(4, 4, 0)));
	for (const auto& Hit : Hits)
	{
		auto* Other = Hit.GetActor();
		if (!Other || Other->ActorHasTag(TEXT("RTSGround")))
			continue;
		if (auto* Unit = Cast<ARTSUnit>(Other))
		{
			if (Unit->IsHidden() || Unit->IsDead())
				continue;
			if (!PC->CanControlActor(Unit))
				return TEXT("敌方或中立单位占用");
			if (Unit->IsConstructing())
				return TEXT("正在施工的工人占用");
			continue;
		}
		if (Other->IsA<AResourceNode>() || Other->IsA<ARTSFoundation>() || Other->IsA<ARTSRelic>() ||
		    (Hit.Component.IsValid() && Hit.Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block))
			return TEXT("与建筑或障碍重叠");
	}
	for (TActorIterator<ARTSFoundation> It(World); It; ++It)
	{
		const FVector Gap = Rotation.UnrotateVector(It->GetUnitSpawnLocation() - Center).GetAbs() - Half;
		if (Gap.X < 160 && Gap.Y < 160)
			return TEXT("请保留基地出口");
	}
	FVector Stand;
	if (!ARTSConstructionSite::FindStand(Worker, Center, Rotation, Half, Stand))
		return TEXT("工人无法抵达");
	return {};
}

ARTSConstructionSite* URTSPlacementComponent::PlaceAt(int32 Index, FVector Point, int32 Turns)
{
	if (!Catalog.IsValidIndex(Index) || !Catalog[Index])
		return nullptr;
	auto* PC = GetOwner<ARTSPlayerController>();
	auto* P = PC->GetPlayerState<ARTSPlayerState>();
	auto* Worker = BuilderFor(Point);
	const FRotator Rot(0, (Turns % 4) * 90, 0);
	auto* Type = Catalog[Index].GetDefaultObject();
	const FString Error = Check(Type, Worker, Point, Rot);
	if (!Error.IsEmpty() || !P || !P->CanAfford(Type->Price(P->GetResearch())))
	{
		Status = FText::FromString(Error.IsEmpty() ? TEXT("可用资源不足") : Error);
		return nullptr;
	}
	auto* Site = GetWorld()->SpawnActor<ARTSConstructionSite>(Catalog[Index], Point, Rot);
	if (!Site)
		return nullptr;
	auto* Builder = Worker->FindComponentByClass<URTSBuilderComponent>();
	if (!Site->Plan(P) || !IsValid(Builder) || !Builder->TryBuildExtractorCommand(P, Site))
	{
		if (IsValid(Site))
			Site->Destroy();
		Status = FText::FromString(TEXT("工人未能接单"));
		return nullptr;
	}
	return Site;
}

void URTSPlacementComponent::Open()
{
	if (bActive)
	{
		Cancel();
		return;
	}
	if (!BuilderFor(FVector::ZeroVector))
		return;
	bActive = true;
	GetOwner<ARTSPlayerController>()->FindComponentByClass<URTSSelectionComponent>()->CancelDrag();
	Status = FText::GetEmpty();
	ShowPanel();
}
void URTSPlacementComponent::Choose(int32 Index)
{
	if (!bActive || !Catalog.IsValidIndex(Index) || !Catalog[Index])
		return;
	auto* P = GetOwner<ARTSPlayerController>()->GetPlayerState<ARTSPlayerState>();
	if (!P || !P->GetResearch()->Has(Catalog[Index].GetDefaultObject()->Unlock))
	{
		Status = FText::FromString(TEXT("需要前置科技"));
		return;
	}
	if (Preview.IsValid())
		Preview->Destroy();
	Choice = Index;
	QuarterTurns = 0;
	Preview = GetWorld()->SpawnActor<ARTSConstructionSite>(Catalog[Index], FVector(0, 0, -5000), FRotator::ZeroRotator);
	if (!Preview.IsValid())
	{
		Cancel();
		return;
	}
	Preview->SetActorEnableCollision(false);
	Preview->SetCanBeDamaged(false);
	Preview->SetActorHiddenInGame(true);
	NextCheck = 0;
	UpdateCursor();
}
void URTSPlacementComponent::Rotate()
{
	if (Preview.IsValid())
	{
		QuarterTurns = (QuarterTurns + 1) % 4;
		NextCheck = 0;
		UpdateCursor();
	}
}
void URTSPlacementComponent::UpdateCursor(bool bConfirm)
{
	if (!bActive)
		return;
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!BuilderFor(FVector::ZeroVector))
	{
		Cancel();
		return;
	}
	if (!Preview.IsValid())
		return;
	FHitResult Hit;
	if (!PC->GetHitResultUnderCursorByChannel(UEngineTypes::ConvertToTraceType(ECC_Visibility), false, Hit))
	{
		Preview->SetActorHiddenInGame(true);
		Status = FText::FromString(TEXT("请指向地面"));
		return;
	}
	FVector Point = Hit.ImpactPoint;
	if (bConfirm)
	{
		if (PlaceAt(Choice, Point, QuarterTurns))
			Cancel();
		return;
	}
	const FRotator Rot(0, 90 * QuarterTurns, 0);
	Preview->SetActorHiddenInGame(false);
	Preview->SetActorLocationAndRotation(Point, Rot);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextCheck)
		return;
	NextCheck = Now + .075;
	const FString Error = Check(Preview.Get(), BuilderFor(Point), Point, Rot);
	const bool Funds = PC->GetPlayerState<ARTSPlayerState>()->CanAfford(
	    Preview->Price(PC->GetPlayerState<ARTSPlayerState>()->GetResearch()));
	Preview->SetPreview(Error.IsEmpty(), Funds);
	Status = !Error.IsEmpty() ? FText::FromString(Error)
	         : Funds          ? FText::GetEmpty()
	                          : FText::FromString(TEXT("可用资源不足"));
}
void URTSPlacementComponent::Cancel()
{
	bActive = false;
	if (Preview.IsValid())
		Preview->Destroy();
	Preview.Reset();
	Choice = INDEX_NONE;
	if (Panel.IsValid())
	{
		if (auto* Viewport = GetWorld()->GetGameViewport())
			Viewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
		Panel.Reset();
	}
}
void URTSPlacementComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Cancel();
	Super::EndPlay(Reason);
}
void URTSPlacementComponent::Demolish()
{
	auto* PC = GetOwner<ARTSPlayerController>();
	if (bActive || !PC->HasAuthority() || PC->IsBattlefieldLocked() || PC->IsFoundationWindowOpen())
		return;
	auto* Site = Cast<ARTSConstructionSite>(PC->FindComponentByClass<URTSSelectionComponent>()->GetNonUnit());
	if (Site && PC->CanControlActor(Site))
		Site->Destroy();
}

void URTSPlacementComponent::ShowPanel()
{
	auto* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport)
		return;
	auto Row = SNew(SUniformGridPanel).SlotPadding(FMargin(4));
	int32 Slot = 0;
	TWeakObjectPtr<URTSPlacementComponent> Weak(this);
	for (int32 i = 0; i < Catalog.Num(); ++i)
	{
		if (!Catalog[i])
			continue;
		const auto* CDO = Catalog[i].GetDefaultObject();
		auto* Account = GetOwner<ARTSPlayerController>()->GetPlayerState<ARTSPlayerState>();
		if (!Account || !Account->GetResearch()->Has(CDO->Unlock))
			continue;
		const float Duration =
		    CDO->GetBuildSeconds() * (Account->GetResearch()->Has(ERTSTech::Construction) ? .75f : 1.f);
		const auto Title = FText::FromString(FString::Printf(TEXT("%d  %s    %d资源 · %g秒"), i + 1, *CDO->Label(),
		                                                     CDO->Price(Account->GetResearch()), Duration));
		auto Click = [Weak, i]()
		{
			if (Weak.IsValid())
				Weak->Choose(i);
			return FReply::Handled();
		};
		// clang-format off
		Row->AddSlot(Slot%3,Slot/3)
		[
			SNew(SButton).IsFocusable(false).HAlign(HAlign_Center).ContentPadding(FMargin(8,10)).OnClicked_Lambda(Click)
			.ButtonColorAndOpacity(FLinearColor(.065f,.22f,.27f))
			[
				SNew(STextBlock).Text(Title).ColorAndOpacity(FLinearColor::White)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold",14))
			]
		];
		// clang-format on
		++Slot;
	}
	auto Description = [Weak]() { return Weak.IsValid() ? Weak->GetStatus() : FText::GetEmpty(); };
	// clang-format off
	Panel=SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible)
		.HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,0,0,30)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(.012f,.026f,.047f,.97f)).Padding(14)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Row]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,7)
				[
					SNew(STextBlock).Visibility_Lambda([Description](){return Description().IsEmpty()?EVisibility::Collapsed:EVisibility::HitTestInvisible;}).Font(FCoreStyle::GetDefaultFontStyle("Regular",15))
					.Text_Lambda(Description).ColorAndOpacity(FLinearColor(.45f,.95f,.8f))
				]
			]
		];
	// clang-format on
	Viewport->AddViewportWidgetContent(Panel.ToSharedRef(), 20);
}
