#pragma once
#include "Serialization/MemoryReader.h"
class FRTSBoundedReader : public FMemoryReader
{
public:
	explicit FRTSBoundedReader(const TArray<uint8>& Data) : FMemoryReader(Data, true)
	{
		ArMaxSerializeSize = Data.Num();
	}
};
