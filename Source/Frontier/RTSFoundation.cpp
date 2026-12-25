#include "RTSFoundation.h"
#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ArrowComponent.h"

ARTSFoundation::ARTSFoundation()
{
	// 基地暂时不需要每帧更新
	PrimaryActorTick.bCanEverTick = false;

	// 创建根组件
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));

	SetRootComponent(SceneRoot);

	// 创建基地模型组件
	FoundationMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FoundationMesh"));

	FoundationMesh->SetupAttachment(SceneRoot);

	// 设置模型位置
	FoundationMesh->SetRelativeLocation(FVector(0.f, 0.f, 150.f));

	// 设置模型大小
	FoundationMesh->SetRelativeScale3D(FVector(5.f, 5.f, 3.f));

	// 设置碰撞
	FoundationMesh->SetCollisionProfileName(TEXT("BlockAll"));

	// 允许基地影响导航网格
	FoundationMesh->SetCanEverAffectNavigation(true);

	// 创建单位出生点
	UnitSpawnPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("UnitSpawnPoint"));

	UnitSpawnPoint->SetupAttachment(SceneRoot);

	// 出生点位于基地前方
	UnitSpawnPoint->SetRelativeLocation(FVector(400.f, 0.f, 100.f));

	// 游戏运行时隐藏箭头
	UnitSpawnPoint->SetHiddenInGame(true);

	// 创建基地选中圆环
	SelectionRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SelectionRing"));

	SelectionRing->SetupAttachment(SceneRoot);

	// 位于地面上方 3 cm
	SelectionRing->SetRelativeLocation(FVector(0.f, 0.f, 3.f));

	// 基地使用更大的圆环
	SelectionRing->SetRelativeScale3D(FVector(10.f, 10.f, 1.f));

	// 禁用碰撞
	SelectionRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 不影响导航网格
	SelectionRing->SetCanEverAffectNavigation(false);

	// 关闭阴影
	SelectionRing->SetCastShadow(false);

	// 默认隐藏
	SelectionRing->SetHiddenInGame(true);
}

void ARTSFoundation::BeginPlay()
{
	Super::BeginPlay();

	UE_LOG(LogTemp, Display, TEXT("RTS Foundation initialized: %s"), *GetName());

	UE_LOG(LogTemp, Display, TEXT("Unit Spawn Location: %s"), *GetUnitSpawnLocation().ToString());

	// 仅允许权威端启动资源生产
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	// 检查生产参数是否合法
	if (IncomeAmount <= 0 || IncomeInterval <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Foundation: Invalid income settings!"));

		return;
	}

	// 启动循环定时器
	GetWorldTimerManager().SetTimer(IncomeTimerHandle, this, &ARTSFoundation::GenerateIncome, IncomeInterval, true);

	UE_LOG(LogTemp, Display, TEXT("RTS Foundation income timer started: +%d every %.1fs"), IncomeAmount,
	       IncomeInterval);
}

FVector ARTSFoundation::GetUnitSpawnLocation() const
{
	return UnitSpawnPoint->GetComponentLocation();
}

void ARTSFoundation::SetRTSSelected(bool bSelected)
{
	if (SelectionRing)
	{
		SelectionRing->SetHiddenInGame(!bSelected);
	}

	UE_LOG(LogTemp, Display, TEXT("RTS Foundation Selected: %s"), bSelected ? TEXT("True") : TEXT("False"));
}

void ARTSFoundation::GenerateIncome()
{
	// 仅允许权威端生产资源
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	// 获取基地的归属组件
	const URTSOwnershipComponent* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	// 无归属基地不生产资源
	if (!Ownership || !Ownership->HasValidPlayer())
	{
		return;
	}

	// 获取基地当前所属的玩家
	ARTSPlayerState* OwningPlayer = Ownership->GetOwningPlayerState();

	if (!IsValid(OwningPlayer))
	{
		return;
	}

	// 向所属玩家发放资源
	OwningPlayer->AddResources(IncomeAmount);
}

void ARTSFoundation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 清除资源生产定时器
	GetWorldTimerManager().ClearTimer(IncomeTimerHandle);

	Super::EndPlay(EndPlayReason);
}
