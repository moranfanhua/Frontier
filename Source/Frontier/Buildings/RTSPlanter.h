#pragma once
#include "CoreMinimal.h"
#include "ResourceNode.h"
#include "Extractor.h"
#include "Player/RTSSelectable.h"
#include "RTSPlanter.generated.h"

UCLASS()
class FRONTIER_API ARTSPlanterSite : public AResourceNode
{
	GENERATED_BODY()
public:
	ARTSPlanterSite();
	virtual bool IsPlanterSite() const override
	{
		return true;
	}
	virtual void BeginPlay() override;
};

UCLASS()
class FRONTIER_API ARTSPlanter : public AExtractor, public IRTSSelectable
{
	GENERATED_BODY()
public:
	ARTSPlanter();
	virtual void BeginPlay() override;
	virtual void SetRTSSelected(bool bSelected) override;
	URTSIncomeComponent* GetProduction() const
	{
		return Income;
	}

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Marker;
};
