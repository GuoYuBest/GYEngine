#pragma once

// Keep WinSock2 first because Windows.h can otherwise include WinSock.h.
#include <WinSock2.h>
#include <Windows.h>

#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <wrl.h>
#include <DirectXCollision.h>
#include <DirectXColors.h>
#include <DirectXMath.h>
#include <DirectXPackedVector.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>
