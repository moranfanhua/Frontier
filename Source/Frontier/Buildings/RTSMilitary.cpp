#include "RTSMilitary.h"
#include "RTSFoundation.h"
#include "Combat/RTSHealthComponent.h"
ARTSBarracks::ARTSBarracks()
{
	NameText = TEXT("兵营");
	Unlock = ERTSTech::Drill;
	BuildCost = 45;
	Materials.Metal = 6;
	BuildSeconds = 12;
	Size = {240, 200};
	Health->SetDefaultHealth(420);
	CreateDefaultSubobject<URTSUnitProductionComponent>(TEXT("Training"))->Channel = ERTSProducer::Barracks;
	Part(TEXT("Deck"), {0, 0, 40}, {230, 190, 80}, {.12f, .21f, .25f});
	Part(TEXT("Roof"), {0, 0, 86}, {232, 192, 12}, {.21f, .39f, .42f});
	Part(TEXT("Stripe"), {0, 0, 94}, {210, 24, 6}, {.05f, .9f, .8f});
	Part(TEXT("Gate"), {116, 0, 34}, {5, 90, 68}, {.04f, .06f, .09f});
}
ARTSVehicleFactory::ARTSVehicleFactory()
{
	NameText = TEXT("载具工厂");
	Unlock = ERTSTech::Alloy;
	BuildCost = 80;
	Materials = FRTSBundle(0, 12, 4, 0, 0, 3);
	BuildSeconds = 20;
	Size = {300, 260};
	Health->SetDefaultHealth(650);
	CreateDefaultSubobject<URTSUnitProductionComponent>(TEXT("Training"))->Channel = ERTSProducer::Factory;
	Part(TEXT("Hull"), {0, 0, 65}, {284, 246, 130}, {.12f, .18f, .25f});
	Part(TEXT("Gate"), {143, 0, 50}, {6, 154, 100}, {.04f, .07f, .11f});
	for (int i = 0; i < 3; ++i)
		Part(*FString::Printf(TEXT("Truss%d"), i), {double(i - 1) * 112, 0, 143}, {24, 246, 26}, {1.f, .55f, .08f});
}
