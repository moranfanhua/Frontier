#include "RTSEconomy.h"
const TCHAR* FRTSBundle::Name(int i)
{
	static const TCHAR* Names[] = {TEXT("矿石"), TEXT("金属"), TEXT("零件"), TEXT("水"),
	                               TEXT("晶矿"), TEXT("合金"), TEXT("电路"), TEXT("燃料")};
	return Names[i];
}
FString FRTSBundle::Describe() const
{
	FString result;
	for (int i = 0; i < Count; ++i)
		if (At(i))
			result += FString::Printf(TEXT("%s%s %d"), result.IsEmpty() ? TEXT("") : TEXT("  "), Name(i), At(i));
	return result;
}
URTSEconomyRules::URTSEconomyRules()
{
	using ProcessType = ERTSProcess;
	using B = FRTSBundle;
	auto Add = [&](ProcessType type, const TCHAR* name, B input, B output, float seconds)
	{
		auto& row = Recipes.AddDefaulted_GetRef();
		row.Machine = type;
		row.Title = name;
		row.Input = input;
		row.Output = output;
		row.Seconds = seconds;
	};
	Add(ProcessType::Foundry, TEXT("干法冶炼"), B(4), B(0, 2), 8);
	Add(ProcessType::Foundry, TEXT("水冷精炼"), B(5, 0, 0, 2), B(0, 4), 8);
	Add(ProcessType::Pump, TEXT("地下取水"), B(), B(0, 0, 0, 6), 6);
	Add(ProcessType::Pump, TEXT("深井增压"), B(1), B(0, 0, 0, 12), 6);
	Add(ProcessType::Workshop, TEXT("标准装配"), B(0, 3), B(0, 0, 2), 10);
	Add(ProcessType::Workshop, TEXT("精密装配"), B(0, 4, 0, 3), B(0, 0, 4), 10);
	Add(ProcessType::Shaper, TEXT("热压塑形"), B(0, 4, 1), B(0, 0, 0, 0, 0, 3), 10);
	Add(ProcessType::Shaper, TEXT("燃料熔铸"), B(0, 5, 1, 0, 0, 0, 0, 2), B(0, 0, 0, 0, 0, 6), 10);
	Add(ProcessType::Purifier, TEXT("晶体蚀刻"), B(0, 0, 1, 2, 3), B(0, 0, 0, 0, 0, 0, 1), 12);
	Add(ProcessType::Purifier, TEXT("微量回收"), B(12, 0, 0, 8), B(0, 0, 0, 0, 1), 20);
	Add(ProcessType::Packager, TEXT("集成封装"), B(0, 0, 2, 0, 3, 1), B(0, 0, 0, 0, 0, 0, 4), 10);
	Add(ProcessType::Reactor, TEXT("燃料合成"), B(4, 0, 0, 3), B(0, 0, 0, 0, 0, 0, 0, 6), 8);
}
const FRTSRecipe* URTSEconomyRules::Find(ERTSProcess type, int index) const
{
	for (auto& row : Recipes)
		if (row.Machine == type && row.Valid() && index-- == 0)
			return &row;
	return nullptr;
}
