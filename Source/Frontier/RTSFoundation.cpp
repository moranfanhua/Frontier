#include "RTSFoundation.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ArrowComponent.h"

ARTSFoundation::ARTSFoundation()
{
    // 基地暂时不需要每帧更新
    PrimaryActorTick.bCanEverTick = false;

    // 创建根组件
    SceneRoot = CreateDefaultSubobject<USceneComponent>(
        TEXT("SceneRoot"));

    SetRootComponent(SceneRoot);

    // 创建基地模型组件
    FoundationMesh =
        CreateDefaultSubobject<UStaticMeshComponent>(
            TEXT("FoundationMesh"));

    FoundationMesh->SetupAttachment(SceneRoot);

    // 设置模型位置
    FoundationMesh->SetRelativeLocation(
        FVector(0.f, 0.f, 150.f));

    // 设置模型大小
    FoundationMesh->SetRelativeScale3D(
        FVector(5.f, 5.f, 3.f));

    // 设置碰撞
    FoundationMesh->SetCollisionProfileName(
        TEXT("BlockAll"));

    // 允许基地影响导航网格
    FoundationMesh->SetCanEverAffectNavigation(true);

    // 创建单位出生点
    UnitSpawnPoint =
        CreateDefaultSubobject<UArrowComponent>(
            TEXT("UnitSpawnPoint"));

    UnitSpawnPoint->SetupAttachment(SceneRoot);

    // 出生点位于基地前方
    UnitSpawnPoint->SetRelativeLocation(
        FVector(400.f, 0.f, 100.f));

    // 游戏运行时隐藏箭头
    UnitSpawnPoint->SetHiddenInGame(true);
}

void ARTSFoundation::BeginPlay()
{
    Super::BeginPlay();

    UE_LOG(
        LogTemp,
        Display,
        TEXT("RTS Foundation initialized: %s"),
        *GetName()
    );

    UE_LOG(
        LogTemp,
        Display,
        TEXT("Unit Spawn Location: %s"),
        *GetUnitSpawnLocation().ToString()
    );
}

FVector ARTSFoundation::GetUnitSpawnLocation() const
{
    return UnitSpawnPoint->GetComponentLocation();
}