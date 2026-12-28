#pragma once
#include "Core/RenderBuffer.h"

namespace DepthBuffer
{
	void CreateDepthBufferSRV(
		ID3D12Device* InD3dDevice,
		ID3D12Resource* InDepthStencilBuffer,
		D3D12_CPU_DESCRIPTOR_HANDLE InCpuDescriptor);
}
