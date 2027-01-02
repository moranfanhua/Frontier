#pragma once
#include "RTSConstructionSite.h"
#include "RTSMilitary.generated.h"
UCLASS()
class FRONTIER_API ARTSBarracks : public ARTSConstructionSite
{
	GENERATED_BODY()
public:
	ARTSBarracks();
};
UCLASS()
class FRONTIER_API ARTSVehicleFactory : public ARTSConstructionSite
{
	GENERATED_BODY()
public:
	ARTSVehicleFactory();
};
