#include "RTSPlanter.h"
#include "Combat/RTSHealthComponent.h"

ARTSPlanter::ARTSPlanter()
{
	NameText = TEXT("种植机");
	UpgradeTech = ERTSTech::Cultivation;
	Health->SetDefaultHealth(300);
	Watts = 3;
	BuildCost = 40;
	BuildSeconds = 15;
	IncomeAmount = 2;
	IncomeInterval = 5;
	Part(TEXT("Bed"), {0, 0, 28}, {156, 156, 38}, {.06f, .11f, .16f});
	for (int32 i = 0; i < 4; ++i)
		Part(*FString::Printf(TEXT("Row%d"), i), {0, double(36 * i - 54), 56}, {140, 26, 20}, {.22f, .82f, .08f});
}

ARTSHouse::ARTSHouse()
{
	NameText = TEXT("住宅");
	UpgradeTech = ERTSTech::Housing;
	Health->SetDefaultHealth(400);
	BuildCost = 50;
	BuildSeconds = 15;
	Housing = 6;
	Size = {260, 200};
	Part(TEXT("Cabin"), {0, 0, 68}, {246, 188, 118}, {.56f, .69f, .79f});
	Part(TEXT("Roof"), {0, 0, 133}, {260, 200, 16}, {.13f, .27f, .41f});
	Part(TEXT("Skylight"), {0, 0, 147}, {175, 65, 12}, {.06f, .58f, .72f});
	Part(TEXT("Door"), {0, -95, 54}, {55, 9, 88}, {.055f, .105f, .16f});
	for (int32 i = 0; i < 2; ++i)
		Part(*FString::Printf(TEXT("Window%d"), i), {i ? 76. : -76., -95, 80}, {54, 9, 33}, {1.f, .63f, .18f});
}
