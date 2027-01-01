#include "RTSIndustry.h"
#include "RTSIncomeComponent.h"
#include "Combat/RTSHealthComponent.h"
void ARTSIndustrialSite::Completed(ARTSPlayerState* Account)
{
	if (Process == ERTSProcess::Pump || Process == ERTSProcess::Foundry)
		GetProduction()->StartProcess();
}
void ARTSWorkshop::Completed(ARTSPlayerState* Account)
{
	Super::Completed(Account);
	GetProduction()->StartProcess();
}
ARTSFoundry::ARTSFoundry()
{
	NameText = TEXT("精炼炉");
	Process = ERTSProcess::Foundry;
	BuildCost = 35;
	Materials.Metal = 0;
	Watts = 12;
	BuildSeconds = 12;
	Health->SetDefaultHealth(300);
	Part(TEXT("Deck"), {0, 0, 26}, {146, 146, 48}, {.11f, .17f, .23f});
	Part(TEXT("Module0"), {-38, 0, 114}, {44, 70, 130}, {.95f, .25f, .04f});
	Part(TEXT("Module1"), {36, 0, 89}, {62, 102, 80}, {.36f, .42f, .52f});
}
ARTSPump::ARTSPump()
{
	NameText = TEXT("水泵");
	Process = ERTSProcess::Pump;
	BuildCost = 25;
	Materials.Metal = 0;
	Watts = 6;
	BuildSeconds = 12;
	Health->SetDefaultHealth(300);
	Part(TEXT("Deck"), {0, 0, 26}, {146, 146, 48}, {.11f, .17f, .23f});
	Part(TEXT("Module0"), {0, 0, 74}, {120, 120, 50}, {.04f, .49f, .9f});
	Part(TEXT("Module1"), {0, 0, 124}, {48, 48, 52}, {.36f, .42f, .52f});
	Part(TEXT("Module2"), {40, 0, 147}, {78, 26, 20}, {.04f, .49f, .9f});
}
ARTSWorkshop::ARTSWorkshop()
{
	NameText = TEXT("配件机");
	Process = ERTSProcess::Workshop;
	BuildCost = 45;
	Materials.Metal = 5;
	Watts = 15;
	BuildSeconds = 12;
	Health->SetDefaultHealth(300);
	Part(TEXT("Deck"), {0, 0, 26}, {146, 146, 48}, {.11f, .17f, .23f});
	Part(TEXT("Module0"), {-50, 0, 81}, {28, 120, 66}, {.54f, .35f, .92f});
	Part(TEXT("Module1"), {50, 0, 81}, {28, 120, 66}, {.36f, .42f, .52f});
	Part(TEXT("Module2"), {0, 0, 120}, {130, 42, 24}, {.54f, .35f, .92f});
}
ARTSGenerator::ARTSGenerator()
{
	NameText = TEXT("发电机");
	Process = ERTSProcess::Generator;
	BuildCost = 35;
	Materials.Metal = 2;
	Watts = 0;
	BuildSeconds = 12;
	Health->SetDefaultHealth(300);
	Part(TEXT("Deck"), {0, 0, 26}, {146, 146, 48}, {.11f, .17f, .23f});
	Part(TEXT("Module0"), {-48, 0, 100}, {24, 86, 105}, {1.f, .78f, .05f});
	Part(TEXT("Module1"), {0, 0, 100}, {24, 86, 105}, {.36f, .42f, .52f});
	Part(TEXT("Module2"), {48, 0, 100}, {24, 86, 105}, {1.f, .78f, .05f});
}
ARTSWarehouse::ARTSWarehouse()
{
	NameText = TEXT("仓库");
	Process = ERTSProcess::Warehouse;
	BuildCost = 40;
	Materials.Metal = 3;
	Watts = 0;
	BuildSeconds = 12;
	Health->SetDefaultHealth(300);
	Part(TEXT("Deck"), {0, 0, 26}, {146, 146, 48}, {.11f, .17f, .23f});
	Part(TEXT("Module0"), {0, 0, 86}, {138, 126, 76}, {.22f, .83f, .6f});
	Part(TEXT("Module1"), {0, 0, 128}, {148, 142, 14}, {.36f, .42f, .52f});
}
