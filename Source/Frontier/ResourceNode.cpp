#include "ResourceNode.h"
#include "RTSBuilderComponent.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"

AResourceNode::AResourceNode()
{
	// 矿点不需要每帧更新
	PrimaryActorTick.bCanEverTick = false;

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

	// 已经完成建设的矿点不能重复预占
	if (bBuilt)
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

bool AResourceNode::MarkBuilt(const URTSBuilderComponent* Builder)
{
	// 检查权限、矿点状态和当前预占者
	if (!HasAuthority() || GetNetMode() == NM_Client || IsActorBeingDestroyed() || bBuilt || !IsReservedBy(Builder))
	{
		return false;
	}

	// 标记矿点已经完成建设
	bBuilt = true;

	return true;
}
