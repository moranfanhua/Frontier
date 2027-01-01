#pragma once
#include "CoreMinimal.h"
#include "RTSResearchLab.h"
#include "RTSIndustry.generated.h"

UCLASS(Abstract)
class FRONTIER_API ARTSIndustrialSite : public ARTSConstructionSite
{
	GENERATED_BODY()
protected:
	void Completed(ARTSPlayerState* Account) override;
};
UCLASS()
class FRONTIER_API ARTSFoundry : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSFoundry();
};
UCLASS()
class FRONTIER_API ARTSPump : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSPump();
};
UCLASS()
class FRONTIER_API ARTSWorkshop : public ARTSWorkplace
{
	GENERATED_BODY()
public:
	ARTSWorkshop();
	void Completed(ARTSPlayerState* Account) override;
};
UCLASS()
class FRONTIER_API ARTSGenerator : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSGenerator();
};
UCLASS()
class FRONTIER_API ARTSWarehouse : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSWarehouse();
};
