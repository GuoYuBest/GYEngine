#include "SampleVolumeBuffer.h"

namespace
{
	struct FInitialSampleVolume
	{
		std::vector<fvector_4d> Offsets;
		bool bReuse = false;
	};

	FInitialSampleVolume& GetInitialSampleVolume()
	{
		static FInitialSampleVolume Initial;
		return Initial;
	}
}

FSampleVolumeBuffer::FSampleVolumeBuffer()
{
	auto& Initial = GetInitialSampleVolume();
	if (Initial.bReuse && !Initial.Offsets.empty())
	{
		VolumeBuffer = Initial.Offsets;
		return;
	}

	// Reflection also constructs a mesh manager during startup. Keep its original
	// RNG draws until the first noise texture has been produced.
	BuildRandomVolumeBuffer();
	if (Initial.Offsets.empty())
	{
		Initial.Offsets = VolumeBuffer;
	}
}

void FSampleVolumeBuffer::ReuseInitialOffsets()
{
	GetInitialSampleVolume().bReuse = true;
}

void FSampleVolumeBuffer::BuildVolumeBuffer()
{
	VolumeBuffer.clear();

	//构造八个角
	VolumeBuffer.push_back(fvector_4d(+1.0f, +1.0f, +1.0f, 0.0f));
	VolumeBuffer.push_back(fvector_4d(-1.0f, -1.0f, -1.0f, 0.0f));
																
	VolumeBuffer.push_back(fvector_4d(-1.0f, +1.0f, +1.0f, 0.0f));
	VolumeBuffer.push_back(fvector_4d(+1.0f, -1.0f, -1.0f, 0.0f));
																
	VolumeBuffer.push_back(fvector_4d(+1.0f, +1.0f, -1.0f, 0.0f));
	VolumeBuffer.push_back(fvector_4d(-1.0f, -1.0f, +1.0f, 0.0f));
																
	VolumeBuffer.push_back(fvector_4d(-1.0f, +1.0f, -1.0f, 0.0f));
	VolumeBuffer.push_back(fvector_4d(+1.0f, -1.0f, +1.0f, 0.0f));

	//构建中心点
	VolumeBuffer.push_back(fvector_4d(-1.0f, 0.0f, 0.0f, 0.0f));
	VolumeBuffer.push_back(fvector_4d(+1.0f, 0.0f, 0.0f, 0.0f));

	VolumeBuffer.push_back(fvector_4d(0.0f, -1.0f, 0.0f, 0.0f));
	VolumeBuffer.push_back(fvector_4d(0.0f, +1.0f, 0.0f, 0.0f));

	VolumeBuffer.push_back(fvector_4d(0.0f, 0.0f, -1.0f, 0.0f));
	VolumeBuffer.push_back(fvector_4d(0.0f, 0.0f, +1.0f, 0.0f));
}

void FSampleVolumeBuffer::BuildRandomVolumeBuffer()
{
	if (VolumeBuffer.size() == 0)
	{
		BuildVolumeBuffer();
	}

	for (auto &Tmp : VolumeBuffer)
	{
		Tmp.normalize();

		Tmp *= get_float_random_in_range(0.24f, 1.f);		
	}
}

void FSampleVolumeBuffer::Update(XMFLOAT4* InBuffer)
{
	memcpy(InBuffer, GetVolumeBuffer(), VolumeBuffer.size() * sizeof(fvector_4d));
}
