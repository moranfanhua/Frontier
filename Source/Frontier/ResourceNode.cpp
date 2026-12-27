#include "ResourceNode.h"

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
