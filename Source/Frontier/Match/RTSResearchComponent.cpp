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
	auto Add = [this](const TCHAR* Title, const TCHAR* Effect, int32 Cost, TArray<Tech> Parents)
	{
		auto& R = Rows.AddDefaulted_GetRef();
		R.Title = Title;
		R.Effect = Effect;
		R.Cost = Cost;
		R.Parents = MoveTemp(Parents);
	};
	Add(TEXT("殖民基础"), TEXT("开启农业、工业、科研和军事四个方向"), 1, {});
	Add(TEXT("食品保存"), TEXT("解锁粮仓，食物容量增加150"), 35, {Tech::Origin});
	Add(TEXT("温室农业"), TEXT("解锁温室，基础产量4食物/轮"), 45, {Tech::Storage});
	Add(TEXT("营养配给"), TEXT("新生人口耗粮从20降至16"), 45, {Tech::Storage});
	Add(TEXT("高效栽培"), TEXT("种植机和温室可升级，每轮额外产粮2"), 70, {Tech::Greenhouse, Tech::Instruments});
	Add(TEXT("公共卫生"), TEXT("自然增长速度提高20%"), 65, {Tech::Nutrition});
	Add(TEXT("水耕农艺"), TEXT("所有种植设施每轮额外产粮1"), 90, {Tech::Cultivation});
	Add(TEXT("生态调控"), TEXT("粮仓可升级，额外增加150容量"), 80, {Tech::Medicine, Tech::Housing});
	Add(TEXT("闭环生态"), TEXT("每座温室每轮额外产粮2"), 125, {Tech::Hydro, Tech::Ecology});
	Add(TEXT("建筑工程"), TEXT("住宅可升级，容量从6增至10"), 40, {Tech::Origin});
	Add(TEXT("预制构件"), TEXT("新放置的自由建筑节省5矿石"), 45, {Tech::Housing});
	Add(TEXT("深层采掘"), TEXT("每座矿场每轮多产1矿石"), 50, {Tech::Housing});
	Add(TEXT("模块施工"), TEXT("新放置的自由建筑工期缩短25%"), 75, {Tech::Prefab});
	Add(TEXT("精炼工艺"), TEXT("每座矿场每轮再多产1矿石"), 75, {Tech::Mining, Tech::Instruments});
	Add(TEXT("循环建材"), TEXT("常规升级的矿石费用从30降至20"), 95, {Tech::Construction, Tech::Ecology});
	Add(TEXT("自动装配"), TEXT("基地每轮多产1矿石"), 95, {Tech::Smelting});
	Add(TEXT("无人工厂"), TEXT("新放置的自由建筑再节省8矿石"), 130, {Tech::Recycling, Tech::Robotics});
	Add(TEXT("精密仪器"), TEXT("研究所可升级，增加一个岗位"), 40, {Tech::Origin});
	Add(TEXT("协同研究"), TEXT("多所效率递减系数从0.5降至0.25"), 60, {Tech::Instruments});
	Add(TEXT("田野调查"), TEXT("农业研究速度提高35%"), 45, {Tech::Instruments});
	Add(TEXT("并行计算"), TEXT("全部研究速度提高15%"), 80, {Tech::Network, Tech::Mining});
	Add(TEXT("技能培训"), TEXT("工业研究速度提高35%"), 65, {Tech::Field});
	Add(TEXT("量子通信"), TEXT("多所递减系数降至0.1，配合雷达识别敌军和目标"), 105, {Tech::Compute});
	Add(TEXT("战术模拟"), TEXT("军事研究速度提高35%"), 85, {Tech::Training, Tech::Drill});
	Add(TEXT("科研学院"), TEXT("每座有人工作的研究所额外贡献1点/秒"), 115, {Tech::Relay, Tech::Simulation});
	Add(TEXT("军事组织"), TEXT("新训练订单用时缩短25%"), 40, {Tech::Origin});
	Add(TEXT("防御工程"), TEXT("解锁自动攻击敌人的防御塔"), 50, {Tech::Drill});
	Add(TEXT("武器改良"), TEXT("士兵每次攻击伤害提高25%"), 60, {Tech::Drill});
	Add(TEXT("火控系统"), TEXT("防御塔可升级，伤害从12增至20"), 75, {Tech::Defense, Tech::Instruments});
	Add(TEXT("精密膛线"), TEXT("士兵攻击射程提高15%"), 75, {Tech::Weapons});
	Add(TEXT("阵地雷达"), TEXT("防御塔射程从700提高至950，提前预警并估算抵达时间"), 100,
	    {Tech::Targeting, Tech::Compute});
	Add(TEXT("快速装填"), TEXT("士兵攻击冷却缩短20%"), 95, {Tech::Rifling, Tech::Smelting});
	Add(TEXT("联合火力"), TEXT("防御塔每次攻击额外造成12伤害"), 135, {Tech::Radar, Tech::Loader});
	Add(TEXT("灌溉管网"), TEXT("温室每轮用水降为1"), 85, {Tech::Hydro, Tech::Smelting});
	Add(TEXT("育种中心"), TEXT("种植机每轮额外产粮1"), 95, {Tech::Hydro});
	Add(TEXT("净水系统"), TEXT("水泵生产速度提高25%"), 100, {Tech::Irrigation});
	Add(TEXT("立体居住"), TEXT("新住宅额外提供2人口容量"), 105, {Tech::Ecology, Tech::Construction});
	Add(TEXT("培育舱"), TEXT("人口增长速度提高35%，与节粮计划互斥"), 155, {Tech::Biosphere, Tech::Habitat});
	Add(TEXT("节粮计划"), TEXT("新生人口耗粮再减少6，与培育舱互斥"), 155, {Tech::Biosphere, Tech::Nursery});
	Add(TEXT("电驱采掘"), TEXT("矿场可逐座升级，产量翻倍且耗电8"), 65, {Tech::Mining});
	Add(TEXT("合金制造"), TEXT("解锁塑形机"), 85, {Tech::Smelting});
	Add(TEXT("燃料合成"), TEXT("解锁反应池"), 90, {Tech::Smelting, Tech::Hydro});
	Add(TEXT("燃气轮机"), TEXT("解锁燃料发电机"), 105, {Tech::Chemistry});
	Add(TEXT("立体仓储"), TEXT("解锁工业仓库"), 115, {Tech::Alloy, Tech::Recycling});
	Add(TEXT("自动生产"), TEXT("配件机可升级为无人型，需电35"), 160, {Tech::Robotics, Tech::Circuit});
	Add(TEXT("晶矿勘探"), TEXT("可在紫色晶矿建造采集机"), 50, {Tech::Instruments});
	Add(TEXT("晶体提纯"), TEXT("解锁提纯机，将晶矿加工为电路"), 75, {Tech::Prospect, Tech::Smelting});
	Add(TEXT("电路封装"), TEXT("解锁封装机，高效生产电路"), 100, {Tech::Purify, Tech::Compute});
	Add(TEXT("微量回收"), TEXT("提纯机可从矿石和水中回收晶矿"), 145, {Tech::Purify, Tech::Chemistry});
	Add(TEXT("产线校准"), TEXT("精炼炉、水泵及配件机可逐栋改良"), 100, {Tech::Training, Tech::Robotics});
	Add(TEXT("量子控制"), TEXT("每座有人研究所额外提供2点科研"), 165, {Tech::Academy, Tech::Circuit});
	Add(TEXT("复合装甲"), TEXT("解锁重装兵"), 95, {Tech::Defense, Tech::Alloy});
	Add(TEXT("光电瞄具"), TEXT("解锁狙击手"), 110, {Tech::Rifling, Tech::Circuit});
	Add(TEXT("加固工事"), TEXT("防御塔每击增加6伤害"), 95, {Tech::Targeting, Tech::Alloy});
	Add(TEXT("激光测距"), TEXT("狙击手射程提高20%"), 135, {Tech::Optics, Tech::Radar});
	Add(TEXT("突击学说"), TEXT("重装兵伤害提高50%，与伏击学说互斥"), 165, {Tech::Armor, Tech::Loader});
	Add(TEXT("伏击学说"), TEXT("狙击手伤害提高40%，与突击学说互斥"), 165, {Tech::Rangefinder, Tech::Loader});
	Add(TEXT("保鲜工程"), TEXT("新粮仓额外增加100食物容量"), 145, {Tech::Ecology, Tech::Nursery});
	Add(TEXT("水循环"), TEXT("解锁生命维持研究"), 165, {Tech::Sanitation, Tech::Biosphere});
	Add(TEXT("生命维持"), TEXT("允许制造生命维持模块"), 185, {Tech::ClosedLoop, Tech::Calibration});
	Add(TEXT("低温休眠"), TEXT("允许制造冬眠舱"), 205, {Tech::Preservation, Tech::LifeSupport});
	Add(TEXT("生态韧性"), TEXT("定居考验的短缺宽限增加30秒"), 225, {Tech::Habitat, Tech::ClosedLoop});
	Add(TEXT("自治都市"), TEXT("解锁永久定居计划"), 245, {Tech::Resilience, Tech::Robotics});
	Add(TEXT("重型制造"), TEXT("解锁大型航天工程"), 145, {Tech::Alloy, Tech::Calibration});
	Add(TEXT("航天工程"), TEXT("解锁发射场和舰体框架"), 165, {Tech::Machining, Tech::Industry});
	Add(TEXT("聚变推进"), TEXT("允许制造推进系统"), 185, {Tech::Spaceport, Tech::Chemistry});
	Add(TEXT("能源核心"), TEXT("允许制造能源核心并解锁核心工程"), 205, {Tech::Combustion, Tech::Quantum});
	Add(TEXT("轨道装配"), TEXT("飞船模块制造时间缩短30%"), 225, {Tech::Spaceport, Tech::Automation});
	Add(TEXT("星际航行"), TEXT("允许启动发射程序"), 245, {Tech::Propulsion, Tech::Navigation});
	Add(TEXT("遗迹勘探"), TEXT("解锁遗迹研究站"), 145, {Tech::Field, Tech::Prospect});
	Add(TEXT("远古解码"), TEXT("解锁遗迹解析"), 165, {Tech::Archaeology, Tech::Compute});
	Add(TEXT("量子导航"), TEXT("允许制造导航计算机"), 185, {Tech::Relay, Tech::Circuit});
	Add(TEXT("时空共振"), TEXT("解析速度提高50%"), 205, {Tech::Decoding, Tech::Quantum});
	Add(TEXT("飞升工程"), TEXT("解锁飞升核心"), 225, {Tech::Resonance, Tech::Fusion});
	Add(TEXT("意识上传"), TEXT("允许启动飞升实验"), 245, {Tech::Ascender, Tech::LifeSupport});
	Add(TEXT("攻城工程"), TEXT("对敌军建筑增伤25%"), 145, {Tech::Artillery, Tech::Alloy});
	Add(TEXT("前线补给"), TEXT("士兵对敌军单位增伤10%"), 165, {Tech::Drill, Tech::Preservation});
	Add(TEXT("破甲弹药"), TEXT("对重甲卫士额外增伤35%"), 185, {Tech::Siege, Tech::Optics});
	Add(TEXT("要塞火控"), TEXT("防御塔额外造成10伤害"), 205, {Tech::Shield, Tech::Targeting});
	Add(TEXT("战略指挥"), TEXT("对精英敌军额外增伤20%"), 225, {Tech::Logistics, Tech::Radar});
	Add(TEXT("重型火力"), TEXT("对敌军建筑再增伤40%"), 245, {Tech::Breach, Tech::Command});
}
bool URTSTechnologyTree::IsUsable() const
{
	if (Rows.Num() != int32(Tech::None) || !Rows[0].Parents.IsEmpty())
		return false;
	// 从唯一根节点向外逐轮标记，不能到达的节点含断链或循环。
	TSet<Tech> Reached;
	for (int32 pass = 0; pass < Rows.Num(); ++pass)
	{
		int32 Before = Reached.Num();
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			const auto& R = Rows[i];
			if (R.Cost <= 0 || R.Title.IsEmpty() || (i > 0 && R.Parents.IsEmpty()) || R.Parents.Num() > 2)
				return false;
			if (R.Parents.Num() == 2 && R.Parents[0] == R.Parents[1])
				return false;
			if (!R.Parents.ContainsByPredicate([&](Tech Parent) { return !Reached.Contains(Parent); }))
				Reached.Add(Tech(i));
		}
		if (Reached.Num() == Rows.Num())
			return true;
		if (Before == Reached.Num())
			return false;
	}
	return false;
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
	return Id == Tech::None || Id == Tech::Origin || (Id < Tech::None && Points(Id) >= Row(Id).Cost);
}
bool URTSResearchComponent::Excluded(Tech Id) const
{
	Tech Other = Tech::None;
	switch (Id)
	{
	case Tech::Cloning:
		Other = Tech::Diet;
		break;
	case Tech::Diet:
		Other = Tech::Cloning;
		break;
	case Tech::Assault:
		Other = Tech::Ambush;
		break;
	case Tech::Ambush:
		Other = Tech::Assault;
		break;
	default:
		return false;
	}
	return Has(Other) || Queue.Contains(Other);
}
bool URTSResearchComponent::Ready(Tech Id, bool AllowQueue) const
{
	if (Id >= Tech::None || Has(Id) || Excluded(Id))
		return false;
	for (auto Parent : Row(Id).Parents)
		if (!Has(Parent) && (!AllowQueue || !Queue.Contains(Parent)))
			return false;
	return true;
}
TArray<Tech> URTSResearchComponent::Plan(Tech Id) const
{
	TArray<Tech> Path;
	TFunction<void(Tech)> Visit = [&](Tech Node)
	{
		if (Node >= Tech::None || Has(Node) || Queue.Contains(Node) || Path.Contains(Node))
			return;
		for (auto Parent : Row(Node).Parents)
			Visit(Parent);
		Path.Add(Node);
	};
	Visit(Id);
	if (Path.ContainsByPredicate([this](Tech Key) { return Excluded(Key); }))
		Path.Reset();
	return Path;
}
bool URTSResearchComponent::EnqueuePath(Tech Id)
{
	if (!Active())
		return false;
	auto Path = Plan(Id);
	if (Path.IsEmpty())
		return false;
	Queue.Append(Path);
	return true;
}
bool URTSResearchComponent::Request(Tech Id, bool Priority)
{
	if (!Active() || !Ready(Id, !Priority))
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
		if (!Row(Pending).Parents.ContainsByPredicate([&](Tech Parent)
		                                              { return !Has(Parent) && !Kept.Contains(Parent); }))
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
	if (!Ready(Id))
		return;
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
void URTSResearchComponent::Register(ARTSWorkplace* Lab)
{
	Labs.AddUnique(Lab);
}
void URTSResearchComponent::Unregister(ARTSWorkplace* Lab)
{
	Labs.RemoveAll([Lab](auto Ref) { return !Ref.IsValid() || Ref.Get() == Lab; });
}
int32 URTSResearchComponent::Staff() const
{
	int32 Count = 0;
	for (auto Lab : Labs)
		if (Lab.IsValid() && Lab->IsA<ARTSResearchLab>())
			Count += Lab->Staff();
	return Count;
}
float URTSResearchComponent::Rate() const
{
	return RateFor(Current());
}
float URTSResearchComponent::RateFor(Tech Id) const
{
	// 人数最多的研究所先计入，空楼不影响效率。
	TArray<int32, TInlineAllocator<8>> Counts;
	for (auto Lab : Labs)
		if (Lab.IsValid() && Lab->IsA<ARTSResearchLab>() && Lab->Staff())
			Counts.Add(Lab->Staff());
	Counts.Sort(TGreater<int32>());
	float Sum = RelicBonus;
	for (int32 i = 0; i < Counts.Num(); ++i)
		Sum += Counts[i] / (1.f + i * (Has(Tech::Relay) ? .1f : Has(Tech::Network) ? .25f : .5f));
	if (Has(Tech::Quantum))
		Sum += 2 * Counts.Num();
	if (Has(Tech::Academy))
		Sum += Counts.Num();
	if (Has(Tech::Compute))
		Sum *= 1.15f;
	const int32 B = Branch(Id);
	if ((B == 0 && Has(Tech::Field)) || (B == 1 && Has(Tech::Training)) || (B == 3 && Has(Tech::Simulation)))
		Sum *= 1.35f;
	return Sum * GetOwner<ARTSPlayerState>()->Grid().Factor();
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
