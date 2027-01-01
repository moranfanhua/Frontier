#include "ResourceNode.h"
#include "RTSBuilderComponent.h"
#include "Extractor.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Match/RTSResearchComponent.h"
#include "Match/RTSPlayerState.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

AResourceNode::AResourceNode()
{
	// 矿点不需要每帧更新
	PrimaryActorTick.bCanEverTick = false;

	// 默认使用原生采集设施类
	ExtractorClass = AExtractor::StaticClass();

	// 创建根组件
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));

	SetRootComponent(SceneRoot);

	// 创建矿点模型
	NodeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NodeMesh"));

	// 将模型挂接到根组件
	NodeMesh->SetupAttachment(SceneRoot);

	// 设置矿点模型尺寸
	NodeMesh->SetRelativeScale3D(FVector(1.6f, 1.6f, 0.6f));

	// 让模型底部与地面对齐
	NodeMesh->SetRelativeLocation(FVector(0.f, 0.f, 30.f));

	// 水平旋转 45 度
	NodeMesh->SetRelativeRotation(FRotator(0.f, 45.f, 0.f));

	// 设置碰撞
	NodeMesh->SetCollisionProfileName(TEXT("BlockAll"));

	// 允许矿点影响导航网格
	NodeMesh->SetCanEverAffectNavigation(true);
}

bool AResourceNode::IsReserved() const
{
	// 检查当前预占者是否仍然有效
	return ReservedBy.IsValid();
}

bool AResourceNode::IsReservedBy(const URTSBuilderComponent* Builder) const
{
	// 检查申请者是否合法，并比较当前预占者
	return IsValid(Builder) && ReservedBy.Get() == Builder;
}

bool AResourceNode::TryReserve(URTSBuilderComponent* Builder)
{
	// 检查执行权限、矿点状态和建造组件是否合法
	if (!HasAuthority() || GetNetMode() == NM_Client || IsActorBeingDestroyed() || !IsValid(Builder) ||
	    !Builder->HasBegunPlay() || !Builder->IsRegistered() || Builder->GetWorld() != GetWorld())
	{
		return false;
	}

	// 已经存在采集设施的矿点不能重复建设
	if (IsBuilt() || RemainingOre() == 0)
	{
		return false;
	}

	// 已经存在预占者
	if (IsReserved())
	{
		// 允许原预占者重复申请
		return IsReservedBy(Builder);
	}

	// 保存当前预占者
	ReservedBy = Builder;

	UE_LOG(LogTemp, Display, TEXT("RTS Reserve: Acquired %s by %s"), *GetName(), *GetNameSafe(Builder->GetOwner()));

	return true;
}

void AResourceNode::ReleaseReservation(const URTSBuilderComponent* Builder)
{
	// 只有当前预占者可以释放矿点
	if (!HasAuthority() || GetNetMode() == NM_Client || !IsReservedBy(Builder))
	{
		return;
	}

	// 清除预占者
	ReservedBy.Reset();

	UE_LOG(LogTemp, Display, TEXT("RTS Reserve: Released %s by %s"), *GetName(), *GetNameSafe(Builder->GetOwner()));
}

bool AResourceNode::TryCreateExtractor(const URTSBuilderComponent* Builder, ARTSPlayerState* Player)
{
	// 检查权限、矿点状态、预占者和建筑类
	if (!HasAuthority() || GetNetMode() == NM_Client || IsActorBeingDestroyed() || IsBuilt() ||
	    !IsReservedBy(Builder) || !IsValid(Player) || !ExtractorClass)
	{
		return false;
	}

	if (IsA<ARTSCrystalNode>() && !Player->GetResearch()->Has(ERTSTech::Prospect))
		return false;
	// 获取矿点模型顶部中心位置
	const FVector Top = NodeMesh->Bounds.Origin + FVector::UpVector * NodeMesh->Bounds.BoxExtent.Z;

	// 创建 Actor 生成参数
	FActorSpawnParameters Params;

	// 将矿点设置为设施的 Actor Owner
	Params.Owner = this;

	// 允许设施在指定位置生成
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 生成采集设施
	auto* Facility = GetWorld()->SpawnActor<AExtractor>(ExtractorClass, Top, GetActorRotation(), Params);

	// 检查是否生成成功
	if (!IsValid(Facility))
	{
		return false;
	}

	// 再次检查矿点状态，并初始化资源生产
	if (!IsValid(this) || IsBuilt() || !IsReservedBy(Builder) ||
	    !Facility->InitializeExtractor(Player, GetIncomeAmount(), GetIncomeInterval()))
	{
		// 初始化失败，销毁临时生成的设施
		Facility->Destroy();

		return false;
	}

	// 保存当前矿点的采集设施
	ActiveExtractor = Facility;

	UE_LOG(LogTemp, Display, TEXT("RTS Extractor: %s -> %s"), *GetName(), *Facility->GetName());

	return true;
}

void AResourceNode::EndPlay(const EEndPlayReason::Type Reason)
{
	// 矿点退出游戏世界时销毁关联设施
	if (auto* Facility = ActiveExtractor.Get())
	{
		Facility->Destroy();
	}

	Super::EndPlay(Reason);
}

ARTSCrystalNode::ARTSCrystalNode()
{
	Deposit = 180;
	BuildCost = 35;
	IncomeAmount = 2;
	IncomeInterval = 6;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(
	    TEXT("/Game/RTS/Materials/M_UnitState.M_UnitState"));
	NodeMesh->SetStaticMesh(Mesh.Object);
	NodeMesh->SetMaterial(0, Mat.Object);
	NodeMesh->SetRelativeScale3D(FVector(1.8, 1.8, 1.35));
	NodeMesh->SetRelativeLocation(FVector(0, 0, 67.5));
}
void ARTSCrystalNode::BeginPlay()
{
	Super::BeginPlay();
	NodeMesh->SetVectorParameterValueOnMaterials(TEXT("StateColor"), FVector(.63, .05, .95));
}
