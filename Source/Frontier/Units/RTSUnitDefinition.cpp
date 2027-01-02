#include "RTSUnitDefinition.h"
#include "RTSUnit.h"

bool URTSUnitDefinition::IsConfigured() const
{
	const bool bValidAttack = !Abilities.Contains(ERTSUnitAbility::Attack) ||
	                          (AttackDamage > 0 && FMath::IsFinite(AttackRange) && AttackRange >= 100.f &&
	                           FMath::IsFinite(AttackInterval) && AttackInterval >= 0.1f &&
	                           FMath::IsFinite(AttackWindup) && AttackWindup > 0.f && AttackWindup < AttackInterval);

	return Watts >= 0 && Materials.Valid() && BuildRate > 0.f && SupportAmount >= 0 && SupportRange > 0.f &&
	       MinimumRange >= 0.f && MinimumRange < AttackRange && BlastRadius >= 0.f && MaxHealth > 0 && bValidAttack &&
	       UnitType != ERTSUnitType::None && UnitClass && !UnitClass->HasAnyClassFlags(CLASS_Abstract) &&
	       TrainingCost > 0 && FMath::IsFinite(TrainingTime) && TrainingTime > 0.f && PopulationCost >= 0 &&
	       (UnitType != ERTSUnitType::Civilian || (PopulationCost == 1 && Abilities.IsEmpty())) &&
	       FMath::IsFinite(MoveSpeed) && MoveSpeed > 0.f;
}

int URTSUnitDefinition::Crew(const URTSResearchComponent* R) const
{
	if (!Mechanical() || !R)
		return PopulationCost;
	if (R->Has(ERTSTech::Quantum) && R->Has(ERTSTech::Automation))
		return 0;
	return R->Has(ERTSTech::Robotics) ? FMath::Max(1, PopulationCost - 1) : PopulationCost;
}
const URTSUnitCatalog* URTSUnitCatalog::Get()
{
	static TStrongObjectPtr<URTSUnitCatalog> Cache;
	if (!Cache.IsValid())
		Cache.Reset(LoadObject<URTSUnitCatalog>(nullptr, TEXT("/Game/RTS/Data/Units/DA_UnitCatalog.DA_UnitCatalog")));
	return Cache.Get();
}
URTSUnitDefinition* URTSUnitCatalog::Find(ERTSUnitType Type)
{
	if (auto* C = Get())
		for (const auto& D : C->Units)
			if (D && D->UnitType == Type)
				return D;
	return nullptr;
}
URTSUnitDefinition* URTSUnitCatalog::Resolve(FName Id)
{
	if (auto* C = Get())
		for (const auto& D : C->Units)
			if (D && !Id.IsNone() && D->StableId == Id)
				return D;
	return nullptr;
}
