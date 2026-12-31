#include "RTSResearchComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "RTSPlayerState.h"
#include "RTSGameMode.h"
#include "RTSOwnershipComponent.h"
#include "Buildings/RTSResearchLab.h"
#include "Units/RTSUnit.h"
#include "Engine/World.h"

using Tech = ERTSTech;
URTSTechnologyTree::URTSTechnologyTree()
{
	auto Add = [this](const TCHAR* Name, const TCHAR* Effect, int32 Cost, Tech Parent = Tech::None)
	{
		auto& R = Rows.AddDefaulted_GetRef();
		R.Title = Name;
		R.Effect = Effect;
		R.Cost = Cost;
		R.Requires = Parent;
	};
	Add(TEXT("温室农业"), TEXT("解锁温室 · 每 5 秒产 4 食物"), 45);
	Add(TEXT("高效栽培"), TEXT("种植机与温室可升级 · 每轮 +2"), 85, Tech::Greenhouse);
	Add(TEXT("食品保存"), TEXT("解锁粮仓 · 食物容量 +150"), 35);
	Add(TEXT("生态调控"), TEXT("粮仓可升级 · 再增 150 容量"), 70, Tech::Storage);
	Add(TEXT("建筑工程"), TEXT("住宅可升级 · 容量 6 → 10"), 45);
	Add(TEXT("模块化施工"), TEXT("新放置建筑工期缩短 25%"), 80, Tech::Housing);
	Add(TEXT("精密仪器"), TEXT("研究所可升级 · 增加一个岗位"), 40);
	Add(TEXT("协同研究"), TEXT("降低多所协作损耗"), 75, Tech::Instruments);
	Add(TEXT("防御工程"), TEXT("解锁防御塔 · 自动攻击敌军"), 55);
	Add(TEXT("火控系统"), TEXT("防御塔可升级 · 伤害 12 → 20"), 90, Tech::Defense);
	Add(TEXT("军事组织"), TEXT("新训练订单用时缩短 25%"), 40);
	Add(TEXT("武器改良"), TEXT("己方士兵伤害提高 25%"), 90, Tech::Drill);
}
bool URTSTechnologyTree::IsUsable() const
{
	if (Rows.Num() != int32(Tech::None))
		return false;
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const auto& R = Rows[i];
		if (R.Cost <= 0 || R.Title.IsEmpty() || (R.Requires != Tech::None && int32(R.Requires) >= i))
			return false;
	}
	return true;
}
URTSResearchComponent::URTSResearchComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<URTSTechnologyTree> Defaults(
	    TEXT("/Game/RTS/Data/DA_TechnologyTree.DA_TechnologyTree"));
	Tree = Defaults.Object;
}
void URTSResearchComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Tree || !Tree->IsUsable())
		Tree = nullptr;
	if (GetOwner()->HasAuthority())
		GetWorld()->GetTimerManager().SetTimer(Clock, this, &URTSResearchComponent::Advance, .25f, true);
}
void URTSResearchComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorld()->GetTimerManager().ClearTimer(Clock);
	Super::EndPlay(Reason);
}
URTSResearchComponent* URTSResearchComponent::For(const AActor* Actor)
{
	auto* Info = IsValid(Actor) ? Actor->FindComponentByClass<URTSOwnershipComponent>() : nullptr;
	auto* P = Info ? Info->GetOwningPlayerState() : nullptr;
	return IsValid(P) ? P->GetResearch() : nullptr;
}
const FRTSTechRow& URTSResearchComponent::Row(Tech Id) const
{
	const auto* Data = Tree ? Tree.Get() : GetDefault<URTSTechnologyTree>();
	check(Data->Rows.IsValidIndex(int32(Id)));
	return Data->Rows[int32(Id)];
}
bool URTSResearchComponent::Active() const
{
	auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ARTSGameMode>() : nullptr;
	return HasBegunPlay() && GetOwner()->HasAuthority() && Mode &&
	       Mode->GetBattleResult() == ERTSBattleResult::InProgress;
}
bool URTSResearchComponent::Has(Tech Id) const
{
	return Id == Tech::None || (Id < Tech::None && Points(Id) >= Row(Id).Cost);
}
bool URTSResearchComponent::Request(Tech Id, bool Priority)
{
	if (!Active() || Id >= Tech::None || Has(Id))
		return false;
	const Tech Parent = Row(Id).Requires;
	if (!Has(Parent) && (Priority || !Queue.Contains(Parent)))
		return false;
	if (Priority)
	{
		Queue.Remove(Id);
		Queue.Insert(Id, 0);
		return true;
	}
	if (Queue.Contains(Id))
		return false;
	Queue.Add(Id);
	return true;
}
bool URTSResearchComponent::Remove(Tech Id)
{
	if (!Active() || !Queue.Remove(Id))
		return false;
	// 移除失去前置的后续项目，已投入的进度仍留在 Progress。
	TArray<Tech> Kept;
	for (auto Pending : Queue)
	{
		auto Parent = Row(Pending).Requires;
		if (Has(Parent) || Kept.Contains(Parent))
			Kept.Add(Pending);
	}
	Queue = MoveTemp(Kept);
	return true;
}
void URTSResearchComponent::Advance()
{
	if (!Active() || Queue.IsEmpty())
		return;
	const Tech Id = Current();
	const float Delta = Rate() * .25f;
	if (Delta <= 0)
		return;
	auto& Value = Progress.FindOrAdd(Id);
	Value = FMath::Min(float(Row(Id).Cost), Value + Delta);
	if (Has(Id))
	{
		Queue.RemoveAt(0);
		GetOwner<ARTSPlayerState>()->OnBuildFeedback.Broadcast(FText::FromString(TEXT("研究完成 · ") + Row(Id).Title));
	}
}
void URTSResearchComponent::Register(ARTSResearchLab* Lab)
{
	Labs.AddUnique(Lab);
}
void URTSResearchComponent::Unregister(ARTSResearchLab* Lab)
{
	Labs.RemoveAll([Lab](auto Ref) { return !Ref.IsValid() || Ref.Get() == Lab; });
}
int32 URTSResearchComponent::Staff() const
{
	int32 Count = 0;
	for (auto Lab : Labs)
		if (Lab.IsValid())
			Count += Lab->Staff();
	return Count;
}
float URTSResearchComponent::Rate() const
{
	// 人数最多的研究所先计入，空楼不影响效率。
	TArray<int32, TInlineAllocator<8>> Counts;
	for (auto Lab : Labs)
		if (Lab.IsValid() && Lab->Staff())
			Counts.Add(Lab->Staff());
	Counts.Sort(TGreater<int32>());
	float Sum = 0;
	for (int32 i = 0; i < Counts.Num(); ++i)
		Sum += Counts[i] / (1.f + i * (Has(Tech::Network) ? .25f : .5f));
	return Sum;
}
bool URTSResearchComponent::Assigned(ARTSUnit* Unit) const
{
	for (auto Lab : Labs)
		if (Lab.IsValid() && Lab->Contains(Unit))
			return true;
	return false;
}
void URTSResearchComponent::Release(ARTSUnit* Unit)
{
	for (auto Lab : Labs)
		if (Lab.IsValid())
			Lab->Release(Unit);
}
