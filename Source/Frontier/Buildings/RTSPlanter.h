#pragma once
#include "CoreMinimal.h"
#include "RTSConstructionSite.h"
#include "RTSPlanter.generated.h"

UCLASS()
class FRONTIER_API ARTSPlanter : public ARTSConstructionSite
{
	GENERATED_BODY()
public:
	ARTSPlanter();
	bool IsPlanterSite() const override
	{
		return true;
	}
};

UCLASS()
class FRONTIER_API ARTSHouse : public ARTSConstructionSite
{
	GENERATED_BODY()
public:
	ARTSHouse();
};
