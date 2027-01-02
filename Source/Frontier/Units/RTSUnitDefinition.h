#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Match/RTSEconomy.h"
#include "Match/RTSResearchComponent.h"
#include "RTSUnitDefinition.generated.h"

class ARTSUnit;

// 兵种类型
UENUM(BlueprintType)
enum class ERTSUnitType : uint8
{
	Worker,
	Scout,
	Soldier,
	Civilian,
	Heavy,
	Sniper,
	Engineer = 7,
	Assault,
	AntiArmor,
	Medic,
	Mortar,
	ArmoredCar,
	Tank,
	Howitzer,

	None UMETA(Hidden) // 无效兵种，仅用于查询失败时返回
};

// 单位能力类型
UENUM(BlueprintType)
enum class ERTSUnitAbility : uint8
{
	BuildExtractor UMETA(DisplayName = "建设采集设施"),
	Repair UMETA(DisplayName = "维修"),
	Attack UMETA(DisplayName = "攻击"),
	Capture UMETA(DisplayName = "占领"),
	Explore UMETA(DisplayName = "探索"),
	Heal,
	RepairVehicle,
	Siege
};

UENUM()
enum class ERTSProducer : uint8
{
	Headquarters,
	Barracks,
	Factory
};
UENUM()
enum class ERTSArmor : uint8
{
	Infantry,
	Heavy,
	Vehicle,
	Plating
};
UENUM()
enum class ERTSWeapon : uint8
{
	SmallArms,
	Precision,
	Energy,
	Explosive,
	Cannon
};
UENUM()
enum class ERTSMobility : uint8
{
	Foot,
	Wheels,
	Tracks
};
UENUM()
enum class ERTSStance : uint8
{
	Defensive,
	Aggressive,
	Hold,
	Passive
};

UCLASS(BlueprintType)
class FRONTIER_API URTSUnitDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	FName StableId;
	UPROPERTY(EditAnywhere)
	TArray<ERTSProducer> Producers;
	UPROPERTY(EditAnywhere)
	TArray<ERTSTech> RequiresTech;
	UPROPERTY(EditAnywhere)
	FRTSBundle Materials;
	UPROPERTY(EditAnywhere)
	ERTSMobility Mobility = ERTSMobility::Foot;
	UPROPERTY(EditAnywhere)
	ERTSArmor Armor = ERTSArmor::Infantry;
	UPROPERTY(EditAnywhere)
	ERTSWeapon Weapon = ERTSWeapon::SmallArms;
	UPROPERTY(EditAnywhere)
	int32 Watts = 0;
	UPROPERTY(EditAnywhere)
	float MinimumRange = 0;
	UPROPERTY(EditAnywhere)
	float BlastRadius = 0;
	UPROPERTY(EditAnywhere)
	float BuildRate = 1;
	UPROPERTY(EditAnywhere)
	int32 SupportAmount = 0;
	UPROPERTY(EditAnywhere)
	float SupportRange = 250;
	bool Mechanical() const
	{
		return Mobility != ERTSMobility::Foot;
	}
	int Crew(const URTSResearchComponent* R) const;

	// ==================== 基础信息 ====================

	// 兵种类型
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Identity")
	ERTSUnitType UnitType = ERTSUnitType::Soldier;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Vision", meta = (ClampMin = "0", ClampMax = "32"))
	int32 SightCells = 5;

	// 兵种显示名称
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Identity")
	FText DisplayName;

	// 兵种职责说明
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Identity")
	FText RoleDescription;

	// ==================== 单位能力 ====================

	// 当前兵种具备的能力集合
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Abilities")
	TSet<ERTSUnitAbility> Abilities;

	// ==================== 战斗属性 ====================

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Combat", meta = (ClampMin = "1"))
	int32 MaxHealth = 100;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Combat", meta = (ClampMin = "1"))
	int32 AttackDamage = 25;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Combat", meta = (ClampMin = "100", Units = "cm"))
	float AttackRange = 180.f;

	// 两次出手之间的总间隔，包含前摇
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Combat", meta = (ClampMin = "0.1", Units = "s"))
	float AttackInterval = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Combat", meta = (ClampMin = "0.01", Units = "s"))
	float AttackWindup = 0.867f;

	// ==================== 生产配置 ====================

	// 单位蓝图类
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Production")
	TSubclassOf<ARTSUnit> UnitClass;

	// 训练费用
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Production", meta = (ClampMin = "1"))
	int32 TrainingCost = 35;

	// 训练时间
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Production", meta = (ClampMin = "0.1"))
	float TrainingTime = 12.f;

	// 人口消耗
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Production", meta = (ClampMin = "0"))
	int32 PopulationCost = 1;

	// ==================== 移动配置 ====================

	// 移动速度
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Movement", meta = (ClampMin = "1"))
	float MoveSpeed = 400.f;

	// ==================== 外观配置 ====================

	// 预留外观配置，允许为空
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTS|Visual")
	TSoftObjectPtr<class URTSUnitVisual> VisualConfig;

	// 检查兵种配置是否合法
	bool IsConfigured() const;
};

UCLASS()
class FRONTIER_API URTSUnitCatalog : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere)
	TArray<TObjectPtr<URTSUnitDefinition>> Units;
	static const URTSUnitCatalog* Get();
	static URTSUnitDefinition* Find(ERTSUnitType Type);
	static URTSUnitDefinition* Resolve(FName Id);
};
