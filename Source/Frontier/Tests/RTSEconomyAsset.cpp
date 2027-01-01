#if WITH_EDITOR
#include "Match/RTSEconomy.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "UObject/Package.h"
static FAutoConsoleCommand SeedEconomy(
    TEXT("Frontier.SeedEconomy"), TEXT("Create initial economy data only when missing"),
    FConsoleCommandDelegate::CreateLambda(
        []()
        {
	        if (GIsEditor || !FParse::Param(FCommandLine::Get(), TEXT("SeedEconomy")))
		        return;
	        FString Path = TEXT("/Game/RTS/Data/DA_Economy");
	        if (!FPackageName::DoesPackageExist(Path))
	        {
		        auto* Package = CreatePackage(*Path);
		        auto* Asset = NewObject<URTSEconomyRules>(Package, TEXT("DA_Economy"), RF_Public | RF_Standalone);
		        FSavePackageArgs Args;
		        Args.TopLevelFlags = RF_Public | RF_Standalone;
		        FString Filename =
		            FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
		        bool saved = UPackage::SavePackage(Package, Asset, *Filename, Args);
		        UE_LOG(LogTemp, Display, TEXT("SeedEconomy saved=%d"), saved);
	        }
	        FPlatformMisc::RequestExit(false);
        }));
#endif