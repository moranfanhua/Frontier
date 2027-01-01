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

UCLASS()
class FRONTIER_API ARTSShaper : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSShaper();
};

UCLASS()
class FRONTIER_API ARTSPurifier : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSPurifier();
};

UCLASS()
class FRONTIER_API ARTSPackager : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSPackager();
};

UCLASS()
class FRONTIER_API ARTSReactor : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSReactor();
};

UCLASS()
class FRONTIER_API ARTSTurbine : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSTurbine();
};

UCLASS()
class FRONTIER_API ARTSDepot : public ARTSIndustrialSite
{
	GENERATED_BODY()
public:
	ARTSDepot();
};
