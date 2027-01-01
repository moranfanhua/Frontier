#include "RTSIndustry.h"
#include "RTSIncomeComponent.h"
#include "Combat/RTSHealthComponent.h"
void ARTSIndustrialSite::Completed(ARTSPlayerState* Account)
{
	if (Process == ERTSProcess::Turbine)
		GetProduction()->StartIncome(1, 10, ERTSIncomeType::Industry);
	else if (Process != ERTSProcess::Generator && Process != ERTSProcess::Warehouse && Process != ERTSProcess::Depot)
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
	UpgradeTech = ERTSTech::Calibration;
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
	UpgradeTech = ERTSTech::Calibration;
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
	UpgradeTech = ERTSTech::Calibration;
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

ARTSShaper::ARTSShaper()
{
	NameText = TEXT("塑形机");
	Process = ERTSProcess::Shaper;
	Unlock = ERTSTech::Alloy;
	Materials = FRTSBundle(55, 6, 2);
	BuildCost = Materials.Ore;
	Watts = 18;
	BuildSeconds = 16;
	Health->SetDefaultHealth(400);
	Part(TEXT("Deck"), {0, 0, 24}, {148, 148, 48}, {.12f, .17f, .22f});
	Part(TEXT("Module0"), {0, 0, 65}, {132, 110, 34}, {.2f, .65f, .75f});
	Part(TEXT("Module1"), {-50, 0, 120}, {24, 120, 76}, {.32f, .39f, .51f});
	Part(TEXT("Module2"), {50, 0, 120}, {24, 120, 76}, {.2f, .65f, .75f});
	Part(TEXT("Module3"), {0, 0, 165}, {134, 60, 20}, {.32f, .39f, .51f});
}

ARTSPurifier::ARTSPurifier()
{
	NameText = TEXT("提纯机");
	Process = ERTSProcess::Purifier;
	Unlock = ERTSTech::Purify;
	Materials = FRTSBundle(45, 4, 2);
	BuildCost = Materials.Ore;
	Watts = 12;
	BuildSeconds = 16;
	Health->SetDefaultHealth(400);
	Part(TEXT("Deck"), {0, 0, 24}, {148, 148, 48}, {.12f, .17f, .22f});
	Part(TEXT("Module0"), {0, 0, 96}, {92, 92, 96}, {.72f, .2f, .98f});
	Part(TEXT("Module1"), {0, 0, 151}, {116, 116, 14}, {.32f, .39f, .51f});
	Part(TEXT("Module2"), {0, 0, 183}, {48, 48, 50}, {.72f, .2f, .98f});
}

ARTSPackager::ARTSPackager()
{
	NameText = TEXT("封装机");
	Process = ERTSProcess::Packager;
	Unlock = ERTSTech::Circuit;
	Materials = FRTSBundle(70, 6, 4, 0, 0, 3);
	BuildCost = Materials.Ore;
	Watts = 24;
	BuildSeconds = 16;
	Health->SetDefaultHealth(400);
	Part(TEXT("Deck"), {0, 0, 24}, {148, 148, 48}, {.12f, .17f, .22f});
	Part(TEXT("Module0"), {-38, -38, 86}, {60, 60, 76}, {.08f, .83f, .64f});
	Part(TEXT("Module1"), {-38, 38, 86}, {60, 60, 76}, {.32f, .39f, .51f});
	Part(TEXT("Module2"), {38, 0, 114}, {62, 134, 132}, {.08f, .83f, .64f});
}

ARTSReactor::ARTSReactor()
{
	NameText = TEXT("反应池");
	Process = ERTSProcess::Reactor;
	Unlock = ERTSTech::Chemistry;
	Materials = FRTSBundle(50, 5, 2);
	BuildCost = Materials.Ore;
	Watts = 10;
	BuildSeconds = 16;
	Health->SetDefaultHealth(400);
	Part(TEXT("Deck"), {0, 0, 24}, {148, 148, 48}, {.12f, .17f, .22f});
	Part(TEXT("Module0"), {0, 0, 64}, {136, 136, 32}, {.96f, .42f, .14f});
	Part(TEXT("Module1"), {-60, 0, 96}, {16, 136, 32}, {.32f, .39f, .51f});
	Part(TEXT("Module2"), {60, 0, 96}, {16, 136, 32}, {.96f, .42f, .14f});
	Part(TEXT("Module3"), {0, -60, 96}, {104, 16, 32}, {.32f, .39f, .51f});
	Part(TEXT("Module4"), {0, 60, 96}, {104, 16, 32}, {.96f, .42f, .14f});
}

ARTSTurbine::ARTSTurbine()
{
	NameText = TEXT("燃料发电机");
	Process = ERTSProcess::Turbine;
	Unlock = ERTSTech::Combustion;
	Materials = FRTSBundle(60, 5, 4, 0, 0, 2);
	BuildCost = Materials.Ore;
	Watts = 0;
	BuildSeconds = 16;
	Health->SetDefaultHealth(400);
	Part(TEXT("Deck"), {0, 0, 24}, {148, 148, 48}, {.12f, .17f, .22f});
	Part(TEXT("Module0"), {-43, 0, 126}, {48, 80, 156}, {.97f, .75f, .12f});
	Part(TEXT("Module1"), {38, 0, 100}, {64, 116, 104}, {.32f, .39f, .51f});
	Part(TEXT("Module2"), {-43, 0, 210}, {58, 90, 12}, {.97f, .75f, .12f});
}

ARTSDepot::ARTSDepot()
{
	NameText = TEXT("工业仓库");
	Process = ERTSProcess::Depot;
	Unlock = ERTSTech::Depot;
	Materials = FRTSBundle(70, 5, 4, 0, 0, 4);
	BuildCost = Materials.Ore;
	Watts = 0;
	BuildSeconds = 16;
	Health->SetDefaultHealth(400);
	Part(TEXT("Deck"), {0, 0, 24}, {148, 148, 48}, {.12f, .17f, .22f});
	Part(TEXT("Module0"), {0, 0, 106}, {136, 136, 116}, {.4f, .73f, .55f});
	Part(TEXT("Module1"), {0, 0, 168}, {144, 144, 8}, {.32f, .39f, .51f});
	Part(TEXT("Module2"), {0, 0, 110}, {144, 144, 8}, {.4f, .73f, .55f});
}
