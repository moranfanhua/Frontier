#include "RTSUnitDefinition.h"
#include "RTSUnit.h"

bool URTSUnitDefinition::IsConfigured() const
{
	const bool bValidAttack = !Abilities.Contains(ERTSUnitAbility::Attack) ||
	                          (AttackDamage > 0 && FMath::IsFinite(AttackRange) && AttackRange >= 100.f &&
	                           FMath::IsFinite(AttackInterval) && AttackInterval >= 0.1f &&
	                           FMath::IsFinite(AttackWindup) && AttackWindup > 0.f && AttackWindup < AttackInterval);

	return MaxHealth > 0 && bValidAttack && UnitType != ERTSUnitType::None && UnitClass &&
	       !UnitClass->HasAnyClassFlags(CLASS_Abstract) && TrainingCost > 0 && FMath::IsFinite(TrainingTime) &&
	       TrainingTime > 0.f && PopulationCost >= 0 &&
	       (UnitType != ERTSUnitType::Civilian || (PopulationCost == 1 && Abilities.IsEmpty())) &&
	       FMath::IsFinite(MoveSpeed) && MoveSpeed > 0.f;
}
