#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA
#include "Buildings/Extractor.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Match/RTSGameMode.h"
#include "Units/RTSUnit.h"
#include "Units/RTSUnitVisual.h"
#include "World/RTSWorldImage.h"
#include "SpineAtlasAsset.h"
#include "SpineSkeletonAnimationComponent.h"
#include "SpineSkeletonDataAsset.h"

namespace RTSVisualCheck
{
#define CHECK_VISUAL(Expr)                                                                                             \
	if (!(Expr))                                                                                                       \
	{                                                                                                                  \
		UE_LOG(LogTemp, Error, TEXT("VisualCheck FAIL %s"), TEXT(#Expr));                                              \
		return false;                                                                                                  \
	}

static bool Check(UWorld* World)
{
	auto* Mode = World->GetAuthGameMode<ARTSGameMode>();
	CHECK_VISUAL(Mode);
	auto& Model = Mode->BuildingModels.FindOrAdd(AExtractor::StaticClass());
	Model.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Model.Offset.SetTranslation(FVector(0, 0, 93));
	auto* Extractor = World->SpawnActor<AExtractor>();
	CHECK_VISUAL(Extractor && Model.Mesh);
	bool HiddenProxy = false, VisibleModel = false;
	for (auto* Part : TInlineComponentArray<UStaticMeshComponent*>(Extractor))
	{
		if (Part->GetStaticMesh() == Model.Mesh)
			VisibleModel = !Part->bHiddenInGame && !Part->CanEverAffectNavigation() &&
			               Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
			               Part->GetRelativeLocation().Z == 93;
		else
			HiddenProxy = Part->bHiddenInGame && Part->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block;
	}
	CHECK_VISUAL(HiddenProxy && VisibleModel);

	auto* Def = LoadObject<URTSUnitDefinition>(nullptr, TEXT("/Game/RTS/Data/Units/DA_Unit_Soldier.DA_Unit_Soldier"));
	CHECK_VISUAL(Def);
	Def = DuplicateObject<URTSUnitDefinition>(Def, GetTransientPackage());
	auto* Unit = World->SpawnActor<ARTSUnit>(Def->UnitClass, FVector(0, 0, 1500), FRotator::ZeroRotator);
	CHECK_VISUAL(Unit);
	auto* Body = Unit->FindComponentByTag<UStaticMeshComponent>(TEXT("UnitBody"));
	CHECK_VISUAL(Body);
	auto* Visual = NewObject<URTSUnitVisual>();
	Visual->Idle = TEXT("idle");
	Visual->Walk = TEXT("walk");
	Visual->Build = TEXT("build");
	Visual->Attack = TEXT("attack");
	Visual->Hit = TEXT("hit");
	Visual->Death = TEXT("death");
	Visual->Atlas = NewObject<USpineAtlasAsset>();
	Visual->Atlas->SetRawData(TEXT("page.png\nsize: 16,16\npiece\nbounds: 0,0,16,16\n"));
	Visual->Atlas->atlasPages.Add(
	    LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture")));
	CHECK_VISUAL(Visual->Atlas->atlasPages[0]);
	Visual->SkeletonData = NewObject<USpineSkeletonDataAsset>();
	Visual->SkeletonData->SetSkeletonDataFileName(TEXT("check.json"));
	const ANSICHAR Json[] = R"({
		"skeleton":{"spine":"4.3.00"},
		"bones":[{"name":"root"}],
		"slots":[{"name":"body","bone":"root","attachment":"piece"}],
		"skins":[{"name":"default","attachments":{"body":{"piece":{"width":16,"height":16}}}}],
		"animations":{"idle":{"bones":{"root":{"translate":[{},{"time":1,"x":20}]}}},"walk":{},"build":{},"attack":{},"hit":{},"death":{}}
	})";
	TArray<uint8> Data;
	Data.Append(reinterpret_cast<const uint8*>(Json), sizeof(Json) - 1);
	Visual->SkeletonData->SetRawData(Data);
	Def->VisualConfig = Visual;
	CHECK_VISUAL(Unit->ApplyUnitDefinition(Def) && Body->bHiddenInGame);
	auto* Anim = Unit->FindComponentByClass<USpineSkeletonAnimationComponent>();
	auto* View = Unit->FindComponentByClass<URTSUnitRenderer>();
	CHECK_VISUAL(Anim && View);
	auto Clip = [&Anim]()
	{
		auto* Entry = Anim->GetTrack(0);
		FString Name;
		if (Entry)
			Entry->ProcessEvent(Entry->FindFunctionChecked(TEXT("getAnimationName")), &Name);
		return Name;
	};
	CHECK_VISUAL(Clip() == TEXT("idle"));
	Anim->SetPlaybackTime(0);
	View->UpdateRenderer(Anim);
	CHECK_VISUAL(View->GetNumSections() == 1 && View->GetProcMeshSection(0)->ProcVertexBuffer.Num() == 4);
	const double StartX = View->GetProcMeshSection(0)->ProcVertexBuffer[0].Position.X;
	Anim->SetPlaybackTime(.5f);
	View->UpdateRenderer(Anim);
	CHECK_VISUAL(FMath::IsNearlyEqual(View->GetProcMeshSection(0)->ProcVertexBuffer[0].Position.X - StartX, 10., .01));
	auto* Image = World->SpawnActor<ARTSWorldImage>();
	CHECK_VISUAL(Image);
	Image->Sync(Unit, FVector(32000, 0, 0));
	auto* Mirror = Image->FindComponentByClass<USpineSkeletonRendererComponent>();
	CHECK_VISUAL(Mirror && Mirror->GetNumSections() == 1 &&
	             Mirror->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	CHECK_VISUAL(Mirror->GetProcMeshSection(0)->ProcVertexBuffer[0].Position.Equals(
	    View->GetProcMeshSection(0)->ProcVertexBuffer[0].Position));
	Unit->OnUnitStateChanged.Broadcast(ERTSUnitState::Moving);
	CHECK_VISUAL(Clip() == TEXT("walk"));
	Unit->SetConstructing(true);
	CHECK_VISUAL(Clip() == TEXT("build"));
	Unit->SetConstructing(false);
	auto* Attack = Unit->FindComponentByClass<URTSAttackComponent>();
	CHECK_VISUAL(Attack);
	Unit->SetAttacking(true);
	Attack->OnAttackStarted.Broadcast();
	CHECK_VISUAL(Clip() == TEXT("attack"));
	Unit->GetHealthComponent()->ApplyDamage(1);
	CHECK_VISUAL(Clip() == TEXT("hit"));
	Attack->OnAttackStarted.Broadcast();
	CHECK_VISUAL(Clip() == TEXT("attack"));
	Def->VisualConfig.Reset();
	CHECK_VISUAL(Unit->ApplyUnitDefinition(Def) && !Body->bHiddenInGame);
	Image->Sync(Unit, FVector(32000, 0, 0));
	CHECK_VISUAL(!Image->FindComponentByClass<USpineSkeletonRendererComponent>());
	Def->VisualConfig = Visual;
	CHECK_VISUAL(Unit->ApplyUnitDefinition(Def));
	Anim = Unit->FindComponentByClass<USpineSkeletonAnimationComponent>();
	CHECK_VISUAL(Anim);
	Unit->GetHealthComponent()->ApplyDamage(10000);
	CHECK_VISUAL(Clip() == TEXT("death"));
	return true;
}
#undef CHECK_VISUAL

static void Run(UWorld* World)
{
	if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
	    !FParse::Param(FCommandLine::Get(), TEXT("FrontierWorldTest")))
		return;
	if (Check(World))
	{
		UE_LOG(LogTemp, Display, TEXT("VisualCheck PASS"));
		FPlatformMisc::RequestExit(false);
	}
	else
		FPlatformMisc::RequestExitWithStatus(false, 1);
}
static FAutoConsoleCommandWithWorld Command(TEXT("Frontier.CheckVisual"), TEXT("Standalone visual check"),
                                            FConsoleCommandWithWorldDelegate::CreateStatic(Run));
} // namespace RTSVisualCheck
#endif
