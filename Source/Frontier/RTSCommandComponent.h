#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSCommandComponent.generated.h"

class ARTSFoundation;
class ARTSUnit;
class AResourceNode;
class URTSSelectionComponent;

enum class ERTSTrainResult : uint8;
enum class ERTSUnitType : uint8;

// 右键上下文指令的执行结果
enum class ERTSContextResult : uint8
{
	Ignored,       // 忽略指令
	MoveIssued,    // 已下达移动指令
	RallySet,      // 已设置集结点
	NeedsBuilder,  // 缺少可用建造单位
	NodeReserved,  // 目标已被预占
	NodeBuilt,     // 矿点已经完工
	AttackIssued,
	NeedsAttacker,
	BuildRejected, // 建造请求被拒绝
	BuildAssigned  // 建造任务已分派
};

UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSCommandComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URTSCommandComponent();

	// 根据鼠标命中对象和当前选择处理指令
	ERTSContextResult HandleContextCommand(AActor* Target, const FVector& Point,
	                                       const URTSSelectionComponent& Selection);

	// 下达训练指令
	ERTSTrainResult IssueTrainCommand(ARTSFoundation* Foundation, ERTSUnitType Type);

	// 下达取消训练指令
	bool IssueCancelTrainingCommand(ARTSFoundation* Foundation, FGuid OrderId);

private:
	// 下达编队移动指令
	bool IssueMoveCommand(const TArray<TWeakObjectPtr<ARTSUnit>>& Units, const FVector& Point);

	// 下达集结点指令
	bool IssueRallyPointCommand(ARTSFoundation* Foundation, const FVector& Point);

	// 下达矿点建造指令
	ERTSContextResult IssueBuildCommand(const TArray<TWeakObjectPtr<ARTSUnit>>& Units, AResourceNode* Node);
};
