#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSMilitary.h"
#include "Match/RTSPlayerState.h"
#include "Engine/World.h"

struct FRTSArmyCheck
{
	static void Unlock(ARTSPlayerState* P, ERTSTech Key)
	{
		auto* R = P->GetResearch();
		R->Progress.Add(Key, R->Row(Key).Cost);
	}
	static void Supply(ARTSPlayerState* P)
	{
		auto Bill = P->Capacity();
		for (int i = 0; i < FRTSBundle::Count; ++i)
			Bill.At(i) = FMath::Max(0, Bill.At(i) - P->Inventory().At(i));
		P->Exchange({}, Bill);
	}
	static URTSUnitProductionComponent* Build(ARTSPlayerState* P, FVector Spot, bool Factory)
	{
		auto* S = P->GetWorld()->SpawnActor<ARTSConstructionSite>(
		    Factory ? ARTSVehicleFactory::StaticClass() : ARTSBarracks::StaticClass(), Spot, FRotator::ZeroRotator);
		if (!S)
			return nullptr;
		Unlock(P, S->Unlock);
		Supply(P);
		auto* Q = S->FindComponentByClass<URTSUnitProductionComponent>();
		if (!Q || !Q->GetTrainableDefinitions().IsEmpty() || !S->Plan(P) || !P->CommitConstruction(S))
			return nullptr;
		S->bPaid = S->bComplete = true;
		S->Paint();
		P->RegisterFacility(S);
		S->Completed(P);
		return Q;
	}
	static void CheckArt(UWorld* W);
	static void Run(UWorld* W);
};
#endif
