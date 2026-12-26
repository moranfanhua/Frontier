#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RTSSelectable.h"
#include "RTSUnit.generated.h"

class UStaticMeshComponent;
class URTSUnitDefinition;

UCLASS()
class FRONTIER_API ARTSUnit : public ACharacter, public IRTSSelectable
{
    GENERATED_BODY()

public:
    ARTSUnit();

	// 应用兵种配置
	bool ApplyUnitDefinition(URTSUnitDefinition* InDefinition);

	// 设置单位选中状态
	virtual void SetRTSSelected(bool bSelected) override;

	// 接收移动指令
	void MoveToLocationCommand(const FVector& TargetLocation);

protected:
    virtual void BeginPlay() override;

private:
	// 当前单位的兵种配置
	UPROPERTY(EditInstanceOnly, Category = "RTS|Unit")
	TObjectPtr<URTSUnitDefinition> UnitDefinition;

	// 单位脚下的选中圆环
    UPROPERTY(VisibleAnywhere, Category = "RTS|Selection")
    TObjectPtr<UStaticMeshComponent> SelectionRing;
};