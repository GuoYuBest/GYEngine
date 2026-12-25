#include "WindowsMessageProcessing.h"
#include "../../Component/Input/Input.h"
#include <WindowsX.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK EngineWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
	{
		return true;
	}
	
	switch (msg)
	{
	case WM_CLOSE:
		if (ImGui::GetCurrentContext() && ImGui::GetFrameCount() > 0 && ImGui::GetIO().IniFilename)
		{
			ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);
		}
		PostQuitMessage(0);
		return 0;
	case WM_LBUTTONDOWN:
		LMouseDownDelegate.Broadcast(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
		return 0;
	case WM_LBUTTONUP:
		LMouseUpDelegate.Broadcast(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
		return 0;
	case WM_RBUTTONDOWN:
		MouseDownDelegate.Broadcast(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
		return 0;
	case WM_RBUTTONUP:
		MouseUpDelegate.Broadcast(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
		return 0;
	case WM_MOUSEMOVE:
		MouseMoveDelegate.Broadcast(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
		return 0;
	case WM_MOUSEWHEEL:
		MousesWheelsDelegate.Broadcast(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam),(short)HIWORD(wParam));
		return 0;
	case WM_DPICHANGED:
	{
		const RECT& Bounds = *reinterpret_cast<const RECT*>(lParam);
		// guoyu:应用 Windows 建议的窗口框，随后的尺寸消息负责更新渲染器。
		SetWindowPos(hwnd, nullptr, Bounds.left, Bounds.top,
			Bounds.right - Bounds.left, Bounds.bottom - Bounds.top,
			SWP_NOZORDER | SWP_NOACTIVATE);
		return 0;
	}
	case WM_SIZE:
	{
		const int ClientWidth = LOWORD(lParam);
		const int ClientHeight = HIWORD(lParam);

		// guoyu:最小化和窗口尺寸过渡期间可能收到无效尺寸，过滤后再通知视口处理。
		if (wParam != SIZE_MINIMIZED && ClientWidth >= 2 && ClientHeight >= 2)
		{
			OnResetSizeDelegate.Broadcast(ClientWidth, ClientHeight);
		}

		return 0;
	}
	}

	//交给windows自己处理完成
	return DefWindowProc(hwnd, msg, wParam, lParam);
}