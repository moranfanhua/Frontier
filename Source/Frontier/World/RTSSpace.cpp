#include "World/RTSSpace.h"
#include "World/RTSWorldImage.h"
#include "World/RTSWorldPreview.h"
#include "Match/RTSGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

namespace RTSWorld
{
ARTSWorldPreview* Map(const UWorld* World)
{
	auto* Mode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
	return Mode ? Mode->WorldMap.Get() : nullptr;
}

AActor* Resolve(AActor* Hit)
{
	if (!IsValid(Hit))
		return nullptr;
	return Hit->IsA<ARTSWorldImage>() ? Hit->GetOwner() : Hit;
}
AActor* Pick(AActor* Hit)
{
	auto* Source = Resolve(Hit);
	if (!IsValid(Source))
		return nullptr;
	auto* Surface = Map(Source->GetWorld());
	return Surface && Surface->Concealed(Source) ? nullptr : Source;
}
void Ignore(FCollisionQueryParams& Query, const AActor* Actor)
{
	Query.AddIgnoredActor(Actor);
	if (auto* Surface = Map(Actor->GetWorld()))
		Surface->IgnoreImages(Query, Actor);
}
FVector Prepare(AActor* Unit, FVector Goal)
{
	if (!Map(Unit->GetWorld()))
		return Goal;
	Goal = Wrap(Goal);
	const FVector Here = Unit->GetActorLocation();
	const FVector Start = Goal + ShortestDelta(Goal, Here);
	if (!Start.Equals(Here, .01))
		Unit->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
	return Goal;
}

FVector OnScreen(const APlayerController* Player, FVector P)
{
	const APawn* Camera = Player ? Player->GetPawn() : nullptr;
	return Camera ? Near(Player->GetWorld(), Camera->GetActorLocation(), P) : P;
}
} // namespace RTSWorld
