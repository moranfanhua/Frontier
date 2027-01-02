#include "RTSSession.h"
#include "RTSGameMode.h"
#include "RTSPlayerState.h"
#include "World/RTSWorldMap.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "RTSBoundedReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/FileHelper.h"
#include "UObject/StrongObjectPtr.h"

bool SerializeColony(ARTSGameMode* Game, TArray<uint8>& Data, bool Load, uint32 Format);

void FRTSGameRules::Serialize(FArchive& A)
{
	A << Colony << Seed << Start << Difficulty << Resources << Hostility << Initial << Routes << Type << Fog << Relic
	  << Endless;
}
void FRTSSaveHeader::Serialize(FArchive& A)
{
	A << Title << Stamp << Population << Speed << Seconds << Paused;
	Rules.Serialize(A);
	A << Image;
}
namespace FrontierSlots
{
constexpr uint32 Magic = 0x46525453, Version = 2;
constexpr int MaxBytes = 64 * 1024 * 1024;
FString Root()
{
#if WITH_DEV_AUTOMATION_TESTS
	if (FParse::Param(FCommandLine::Get(), TEXT("FrontierSaveTest")))
		return FPaths::ProjectSavedDir() / TEXT("Automation/Save19");
#endif
	return FPaths::ProjectSavedDir() / TEXT("SaveGames/Colonies");
}
bool Valid(const FString& Slot)
{
	if (Slot.IsEmpty() || Slot.Len() > 96)
		return false;
	for (auto C : Slot)
		if (!FChar::IsAlnum(C) && C != '_')
			return false;
	return true;
}
FString File(const FString& Slot)
{
	return Root() / (Slot + TEXT(".sav"));
}
bool ReadFile(const FString& Path, FRTSWorldSnapshot& Out)
{
	const auto Size = IFileManager::Get().FileSize(*Path);
	if (Size < 32 || Size > MaxBytes)
		return false;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() != Size)
		return false;
	FRTSBoundedReader A(Bytes);
	uint32 Tag = 0, V = 0, Checksum = 0;
	A << Tag << V << Checksum;
	if (Tag != Magic || (V != 1 && V != Version) || Checksum != FCrc::MemCrc32(Bytes.GetData() + 12, Bytes.Num() - 12))
		return false;
	Out.Format = V;
	auto& H = Out.Header;
	H.Serialize(A);
	A << Out.Data;
	return !A.IsError() && A.AtEnd() && !Out.Data.IsEmpty() && H.Rules.Valid() && H.Speed >= 1 && H.Speed <= 3 &&
	       H.Seconds >= 0 && FMath::IsFinite(H.Seconds) && H.Stamp > 0 && H.Stamp <= FDateTime::MaxValue().GetTicks() &&
	       H.Title.Len() <= 64 && (H.Image.IsEmpty() || H.Image.Num() == 160 * 90 * 4);
}
bool Read(const FString& Slot, FRTSWorldSnapshot& Out)
{
	if (!Valid(Slot))
		return false;
	Out.Header.Slot = Slot;
	if (ReadFile(File(Slot), Out))
		return true;
	Out.Header.Backup = true;
	return ReadFile(File(Slot) + TEXT(".bak"), Out);
}
bool Write(FRTSWorldSnapshot& In)
{
	if (!Valid(In.Header.Slot))
		return false;
	TArray<uint8> Bytes;
	FMemoryWriter A(Bytes, true);
	uint32 Tag = Magic, V = Version, Crc = 0;
	A << Tag << V << Crc;
	In.Header.Serialize(A);
	A << In.Data;
	if (A.IsError() || Bytes.Num() > MaxBytes)
		return false;
	Crc = FCrc::MemCrc32(Bytes.GetData() + 12, Bytes.Num() - 12);
	A.Seek(8);
	A << Crc;
	const auto Path = File(In.Header.Slot), Temp = Path + TEXT(".tmp"), Backup = Path + TEXT(".bak");
	auto& Files = IFileManager::Get();
	Files.MakeDirectory(*Root(), true);
	FRTSWorldSnapshot Check;
	if (!FFileHelper::SaveArrayToFile(Bytes, *Temp) || !ReadFile(Temp, Check))
		return false;
	if (ReadFile(Path, Check) && Files.Copy(*Backup, *Path, true) != COPY_OK)
		return false;
	return Files.Move(*Path, *Temp, true);
}
void Thumbnail(UWorld* World, TArray<uint8>& Image)
{
	if (!FApp::CanEverRender() || FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
		return;
	auto* Client = World->GetGameViewport();
	auto* View = Client ? Client->Viewport : nullptr;
	if (!View)
		return;
	const auto Size = View->GetSizeXY();
	TArray<FColor> Pixels;
	if (Size.X < 160 || Size.Y < 90 || !GetViewportScreenShot(View, Pixels) || Pixels.Num() != Size.X * Size.Y)
		return;
	Image.Reserve(160 * 90 * 4);
	for (int Y = 0; Y < 90; Y++)
		for (int X = 0; X < 160; X++)
		{
			auto C = Pixels[(Y * Size.Y / 90) * Size.X + X * Size.X / 160];
			Image.Add(C.R);
			Image.Add(C.G);
			Image.Add(C.B);
			Image.Add(255);
		}
}
} // namespace FrontierSlots
TArray<FRTSSaveHeader> URTSSaveSubsystem::List() const
{
	TArray<FString> Files;
	TSet<FString> Seen;
	TArray<FRTSSaveHeader> Items;
	IFileManager::Get().FindFiles(Files, *(FrontierSlots::Root() / TEXT("*.sav*")), true, false);
	for (auto Name : Files)
	{
		Name.RemoveFromEnd(TEXT(".bak"));
		if (!Name.RemoveFromEnd(TEXT(".sav")) || Seen.Contains(Name))
			continue;
		Seen.Add(Name);
		FRTSWorldSnapshot Snap;
		if (FrontierSlots::Read(Name, Snap))
			Items.Add(MoveTemp(Snap.Header));
	}
	Items.Sort([](auto& L, auto& R) { return L.Stamp > R.Stamp; });
	return Items;
}
bool URTSSaveSubsystem::Delete(FString Slot)
{
	if (!FrontierSlots::Valid(Slot))
		return false;
	auto Path = FrontierSlots::File(Slot);
	auto& F = IFileManager::Get();
	return F.Delete(*(Path + TEXT(".bak")), false) && F.Delete(*Path, false);
}
void URTSSaveSubsystem::RequestPreview()
{
	auto* Client = GetGameInstance()->GetGameViewportClient();
	if (Client && !CaptureHandle.IsValid() && FApp::CanEverRender() &&
	    !FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
		CaptureHandle = Client->OnDrawn().AddUObject(this, &URTSSaveSubsystem::Capture);
}
void URTSSaveSubsystem::Capture()
{
	if (auto* Client = GetGameInstance()->GetGameViewportClient())
		Client->OnDrawn().Remove(CaptureHandle);
	CaptureHandle.Reset();
	Preview.Reset();
	FrontierSlots::Thumbnail(GetGameInstance()->GetWorld(), Preview);
}
void URTSSaveSubsystem::Reset()
{
	if (auto* Client = GetGameInstance()->GetGameViewportClient())
		Client->OnDrawn().Remove(CaptureHandle);
	CaptureHandle.Reset();
	Preview.Reset();
	Pending = nullptr;
	Reschedule();
	Error.Reset();
}
bool URTSSaveSubsystem::Save(FString Kind, FString Title)
{
	auto* S = CastChecked<URTSGameInstance>(GetGameInstance());
	auto* W = S->GetWorld();
	auto* Game = W->GetAuthGameMode<ARTSGameMode>();
	Error = TEXT("保存失败");
	if (!S->Running || !Game || !Game->WorldMap.IsValid() || Game->GetBattleResult() != ERTSBattleResult::InProgress ||
	    Pending)
		return false;
	TStrongObjectPtr<URTSSaveGame> Record(NewObject<URTSSaveGame>());
	auto& Snap = Record->Snapshot;
	auto& H = Snap.Header;
	H.Rules = S->Rules;
	H.Speed = S->Speed;
	H.Paused = S->Tactical;
	H.Seconds = S->Time();
	H.Population = W->GetFirstPlayerController()->GetPlayerState<ARTSPlayerState>()->GetTotalPopulation();
	H.Stamp = FDateTime::UtcNow().GetTicks();
	H.Title = Title.TrimStartAndEnd().Left(48);
	if (H.Title.IsEmpty())
		H.Title = S->Rules.Colony;
	if (Kind == TEXT("Manual"))
		H.Slot = TEXT("Manual_") + FGuid::NewGuid().ToString();
	else if (Kind == TEXT("Auto"))
	{
		H.Slot = TEXT("Auto0");
		int64 Oldest = MAX_int64;
		for (int i = 0; i < 3; i++)
		{
			auto Name = FString::Printf(TEXT("Auto%d"), i);
			FRTSWorldSnapshot Old;
			if (!FrontierSlots::Read(Name, Old))
			{
				H.Slot = Name;
				break;
			}
			if (Old.Header.Stamp < Oldest)
			{
				Oldest = Old.Header.Stamp;
				H.Slot = Name;
			}
		}
	}
	else
		H.Slot = Kind;
	if (!SerializeColony(Game, Snap.Data, false, FrontierSlots::Version))
		return false;
	H.Image = Preview;
	if (!FrontierSlots::Write(Snap))
		return false;
	UE_LOG(LogTemp, Display, TEXT("Save19 stored %s %d bytes"), *H.Slot, Snap.Data.Num());
	Error.Reset();
	return true;
}
bool URTSSaveSubsystem::Load(FString Slot)
{
	if (Pending)
		return false;
	auto* Record = NewObject<URTSSaveGame>();
	if (!FrontierSlots::Read(Slot, Record->Snapshot))
	{
		Error = TEXT("存档损坏或版本不兼容");
		return false;
	}
	Pending = Record;
	NextAuto = 0;
	CastChecked<URTSGameInstance>(GetGameInstance())->Start(Record->Snapshot.Header.Rules, true);
	return true;
}
bool URTSSaveSubsystem::Restore(ARTSGameMode* Game)
{
	if (!Pending)
		return false;
	auto& Snap = Pending->Snapshot;
	if (!SerializeColony(Game, Snap.Data, true, Snap.Format))
		return false;
	auto* S = CastChecked<URTSGameInstance>(GetGameInstance());
	S->Speed = Snap.Header.Speed;
	S->Tactical = Snap.Header.Paused;
	S->Started = S->GetWorld()->GetTimeSeconds() - Snap.Header.Seconds;
	UE_LOG(LogTemp, Display, TEXT("Save19 restored %s"), *Snap.Header.Slot);
	Reset();
	return true;
}
void URTSSaveSubsystem::Tick(float Delta)
{
	auto* S = CastChecked<URTSGameInstance>(GetGameInstance());
	int Minutes = S->Settings()->AutoMinutes;
	if (!Minutes || !S->Running || !S->Configured)
		return;
	if (!NextAuto)
		NextAuto = S->Time() + Minutes * 60;
	if (!AutoPreview && NextAuto - S->Time() < FMath::Max(.25f, Delta * 2))
	{
		RequestPreview();
		AutoPreview = true;
	}
	if (S->Time() >= NextAuto)
	{
		AutoPreview = false;
		NextAuto = S->Time() + Minutes * 60;
		S->SaveNow(TEXT("Auto"));
	}
}
