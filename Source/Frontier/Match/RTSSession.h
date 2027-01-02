#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Engine/GameInstance.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/SaveGame.h"
#include "World/RTSWorldLayout.h"
#include "RTSSession.generated.h"

class ARTSPlayerController;
class ARTSGameMode;

enum class ERTSMenu : uint8
{
	Home,
	Setup,
	Pause,
	Save,
	Load,
	Settings,
	Keys,
	Confirm
};

struct FRTSGameRules
{
	FString Colony = TEXT("新边疆");
	int32 Seed = 1, Start = 0, Difficulty = 1, Resources = 1, Hostility = 2, Initial = 1, Routes = 15;
	ERTSMapType Type = ERTSMapType::Auto;
	bool Fog = true, Relic = true, Endless = false;

	bool Enabled(int32 I) const
	{
		return I >= 0 && I < 4 && !Endless && (Routes & (1 << I)) && (I != 0 || Hostility > 0) && (I != 2 || Relic);
	}
	int Mask() const
	{
		int M = 0;
		for (int i = 0; i < 4; i++)
			if (Enabled(i))
				M |= 1 << i;
		return M;
	}
	bool Valid() const;
	FVector Offset() const
	{
		return FVector(0, Start == 0 ? 0 : Start == 1 ? 1050 : -1050, 0);
	}
	float Budget() const;
	float Recovery() const;
	float Spacing() const;
	float Crisis() const;
	int FirstAttack() const;
	void Serialize(FArchive& A);
};
struct FRTSSaveHeader
{
	FString Slot, Title;
	FRTSGameRules Rules;
	int64 Stamp = 0;
	int32 Population = 0, Speed = 1;
	double Seconds = 0;
	bool Paused = false, Backup = false;
	TArray<uint8> Image;
	void Serialize(FArchive& A);
};
struct FRTSWorldSnapshot
{
	uint32 Format = 2;
	FRTSSaveHeader Header;
	TArray<uint8> Data;
};
UCLASS()
class FRONTIER_API URTSSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	FRTSWorldSnapshot Snapshot;
};
UCLASS()
class FRONTIER_API URTSSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	TArray<FRTSSaveHeader> List() const;
	bool Save(FString Kind, FString Title = FString());
	bool Load(FString Slot);
	bool Delete(FString Slot);
	bool Restore(ARTSGameMode* Game);
	void Tick(float Delta);
	bool AutoPreview = false;
	void RequestPreview();
	void Capture();
	TArray<uint8> Preview;
	FDelegateHandle CaptureHandle;
	void Reschedule()
	{
		NextAuto = 0;
		AutoPreview = false;
	}
	void Reset();
	bool Loading() const
	{
		return Pending != nullptr;
	}
	FString Error;

private:
	UPROPERTY()
	TObjectPtr<URTSSaveGame> Pending;
	double NextAuto = 0;
};
UCLASS(Config = GameUserSettings)
class FRONTIER_API URTSSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	UPROPERTY(Config)
	int32 AutoMinutes = 5;
	UPROPERTY(Config)
	int32 WarningAction = 1;
	UPROPERTY(Config)
	bool PauseResearch = false;
	UPROPERTY(Config)
	bool PauseCrisis = false;
	UPROPERTY(Config)
	bool EdgeScroll = false;
	UPROPERTY(Config)
	int32 CameraSpeed = 100;
	UPROPERTY(Config)
	TMap<FName, FName> Keys;
	FKey Key(FKey Default) const;
	bool ChangeKey(FKey Default, FKey Next);
	static TArray<TPair<FKey, FString>> Actions();
};
UCLASS()
class FRONTIER_API URTSGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	FRTSGameRules Rules, Draft;
	bool Configured = false, Running = false, Tactical = false, Open = false;
	double Started = 0;
	int Speed = 1;
	ERTSMenu Page = ERTSMenu::Home;
	FString Notice;
	int SlotFilter = 0;
	TSharedPtr<SWidget> Panel;
	TFunction<void()> Confirm;
	FKey Rebinding;
	URTSSaveSubsystem* Saves() const
	{
		return GetSubsystem<URTSSaveSubsystem>();
	}
	URTSSettingsSubsystem* Settings() const
	{
		return GetSubsystem<URTSSettingsSubsystem>();
	}
	void Start(FRTSGameRules NewRules, bool Load = false);
	void Ready(ARTSGameMode* Game);
	void Show(ERTSMenu Next);
	void Close();
	void Detach();
	void Home();
	void Rate(int Value);
	void CheckEvents();
	void SaveNow(FString Kind, FString Name = FString());
	void QuickLoad();
	void Escape();
	double Time() const;
	void ApplyPause();
	TSharedRef<SWidget> MakePanel();
	static URTSGameInstance* Get(const UWorld* W);
	static bool Allowed(const UWorld* W, int Route);

private:
	bool Warned = false, InCrisis = false;
	int Researched = 0;
};
