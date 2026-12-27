#include "RTSUnitDefinition.h"
#include "RTSUnit.h"

bool URTSUnitDefinition::IsConfigured() const
{
	return UnitType != ERTSUnitType::None && UnitClass && !UnitClass->HasAnyClassFlags(CLASS_Abstract) &&
	       TrainingCost > 0 && FMath::IsFinite(TrainingTime) && TrainingTime > 0.f && PopulationCost == 1 &&
	       FMath::IsFinite(MoveSpeed) && MoveSpeed > 0.f;
}