#include "Extractor.h"
#include "RTSBuildingModel.h"
#include "Match/RTSResearchComponent.h"
#include "ResourceNode.h"
#include "RTSIncomeComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AExtractor::AExtractor()
{
	// 采集设施不需要每帧更新
	PrimaryActorTick.bCanEverTick = false;
	Health = CreateDefaultSubobject<URTSHealthComponent>(TEXT("Health"));
	Health->SetDefaultHealth(180);

	// 创建根组件
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));

	SetRootComponent(SceneRoot);

	// 创建采集设施模型
	ExtractorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExtractorMesh"));

	// 挂接到根组件
	ExtractorMesh->SetupAttachment(SceneRoot);

	// 加载引擎自带圆柱体模型
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// 设置静态网格模型
	ExtractorMesh->SetStaticMesh(Cylinder.Object);

	// 设置模型尺寸
	ExtractorMesh->SetRelativeScale3D(FVector(0.9f, 0.9f, 1.2f));

	// 让模型底部对齐设施原点
	ExtractorMesh->SetRelativeLocation(FVector(0.f, 0.f, 60.f));

	// 可被右键射线命中，同时允许单位通过。
	ExtractorMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExtractorMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	ExtractorMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	// 不重复影响导航网格
	ExtractorMesh->SetCanEverAffectNavigation(false);

	// 创建归属组件
	Ownership = CreateDefaultSubobject<URTSOwnershipComponent>(TEXT("Ownership"));

	// 创建资源收入组件
	Income = CreateDefaultSubobject<URTSIncomeComponent>(TEXT("Income"));
}

void AExtractor::BeginPlay()
{
	Super::BeginPlay();
	FRTSBuildingModel::Attach(this, ExtractorMesh);
	Health->OnDeath.AddUObject(this, &AExtractor::HandleDeath);
}

void AExtractor::HandleDeath()
{
	Income->StopIncome();
	Destroy();
}

bool AExtractor::InitializeExtractor(ARTSPlayerState* Player, int32 Amount, float Interval)
{
	// 检查执行权限、设施状态和玩家身份
	if (!HasAuthority() || GetNetMode() == NM_Client || IsActorBeingDestroyed() || !IsValid(Player) ||
	    !Player->HasValidIdentity() || Income->IsIncomeActive())
	{
		return false;
	}

	// 将采集设施分配给建造玩家
	Ownership->AssignToPlayer(Player);

	// 确认归属成功，并启动资源生产
	return Ownership->IsOwnedByPlayer(Player) &&
	       Income->StartIncome(Amount, Interval, bProducesFood ? ERTSIncomeType::Food : ERTSIncomeType::Resources);
}

bool AExtractor::UpgradeDrive(ARTSPlayerState* P)
{
	auto* Node = Cast<AResourceNode>(GetOwner());
	if (!HasAuthority() || !IsValid(P) || !Node || Node->RemainingOre() == 0 || bProducesFood || Electric ||
	    !Ownership->IsOwnedByPlayer(P) || !P->GetResearch()->Has(ERTSTech::Electric) || !P->Spend(FRTSBundle(20, 3, 2)))
		return false;
	Electric = true;
	P->Drives.Add(this);
	ExtractorMesh->SetRelativeScale3D(FVector(1.18, 1.18, 1.65));
	ExtractorMesh->SetRelativeLocation(FVector(0, 0, 82.5));
	Income->StartIncome(Node->GetIncomeAmount(), Node->GetIncomeInterval());
	return true;
}