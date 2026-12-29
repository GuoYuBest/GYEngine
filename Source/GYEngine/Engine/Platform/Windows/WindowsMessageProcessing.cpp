#include "WindowsMessageProcessing.h"
#include "WindowsEngine.h"
#include "../../Component/Input/Input.h"
#include "../../Core/World.h"
#include "../../GameplayFramework/InputActions.h"
#include "../../Interface/DirectXDeviceInterfece.h"
#if EDITOR_ENGINE
#include "../../../Common/OperationHandleSelectManage.h"
#include "../../../EditorEngine/EditorEngine.h"
#include "../../../imgui/imgui_internal.h"
#endif
#include <WindowsX.h>

#if EDITOR_ENGINE
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

namespace
{
	enum class EViewportPointerOwner
	{
		None,
		Selection,
		Navigation
	};

	HWND FocusedViewportWindow = nullptr;
	EViewportPointerOwner PointerOwner = EViewportPointerOwner::None;
	POINT LastPointerPosition = {};
	FInputKeyFrame KeyFrame;
#if EDITOR_ENGINE
	int LastEditorClickFrame = -1;
#endif
	constexpr WPARAM MouseButtonMask = MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2;

#if EDITOR_ENGINE
	LRESULT ForwardImGuiMessage(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
	{
		return ImGui::GetCurrentContext() && ImGui::GetIO().BackendPlatformUserData
			? ImGui_ImplWin32_WndProcHandler(Window, Message, WParam, LParam)
			: 0;
	}

	bool IsEditorPopupOpen()
	{
		return ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
	}

	bool EditorOwnsKeyboard()
	{
		if (!ImGui::GetCurrentContext())
		{
			return false;
		}

		const ImGuiIO& IO = ImGui::GetIO();
		return IO.WantCaptureKeyboard || IO.WantTextInput || ImGui::IsAnyItemActive() ||
			IsEditorPopupOpen() || (PointerOwner != EViewportPointerOwner::Navigation && LastEditorClickFrame == ImGui::GetFrameCount());
	}

	bool EditorOwnsPointerAt(POINT Position)
	{
		const ImGuiContext* Context = ImGui::GetCurrentContext();
		if (!Context)
		{
			return false;
		}

		const ImGuiIO& IO = Context->IO;
		if (IO.WantTextInput || ImGui::IsAnyItemActive() || IsEditorPopupOpen() ||
			(IO.WantCaptureMouse && !Context->HoveredWindow))
		{
			return true;
		}

		// guoyu:窗口消息可能在同一帧内连续到达。按本次坐标命中面板，并保留停靠区的场景穿透区域。
		const ImVec2 MousePosition(static_cast<float>(Position.x), static_cast<float>(Position.y));
		for (const ImGuiWindow* EditorWindow : Context->Windows)
		{
			if (!EditorWindow->Active || EditorWindow->Hidden ||
				(EditorWindow->Flags & ImGuiWindowFlags_NoMouseInputs) || EditorWindow->Viewport != ImGui::GetMainViewport())
			{
				continue;
			}

			ImRect Bounds = EditorWindow->OuterRectClipped;
			const bool bResizable = IO.ConfigWindowsResizeFromEdges &&
				!(EditorWindow->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize));
			Bounds.Expand(bResizable ? Context->WindowsHoverPadding : Context->Style.TouchExtraPadding);
			const ImVec2 HoleMin(EditorWindow->Pos.x + EditorWindow->HitTestHoleOffset.x,
				EditorWindow->Pos.y + EditorWindow->HitTestHoleOffset.y);
			const ImRect Hole(HoleMin, ImVec2(HoleMin.x + EditorWindow->HitTestHoleSize.x,
				HoleMin.y + EditorWindow->HitTestHoleSize.y));
			if (Bounds.Contains(MousePosition) && !Hole.Contains(MousePosition))
			{
				return true;
			}
		}
		return false;
	}

#else
	constexpr bool EditorOwnsKeyboard() { return false; }
	constexpr bool EditorOwnsPointerAt(POINT) { return false; }
#endif

	bool IsFocusedClientPoint(HWND Window, POINT Position)
	{
		RECT ClientBounds = {};
		return Window == FocusedViewportWindow && GetClientRect(Window, &ClientBounds) &&
			PtInRect(&ClientBounds, Position);
	}

	void EndPointerSession(POINT Position)
	{
		const EViewportPointerOwner PreviousOwner = PointerOwner;
		PointerOwner = EViewportPointerOwner::None;
		if (PreviousOwner == EViewportPointerOwner::Selection)
		{
			LMouseUpDelegate.Broadcast(Position.x, Position.y);
#if EDITOR_ENGINE
			if (auto* Engine = IDirectXDeviceInterfece{}.GetEngine(); Engine && !Engine->IsPlaying())
			{
				Engine->FinishEditorChange();
			}
#endif
		}
		else if (PreviousOwner == EViewportPointerOwner::Navigation)
		{
			MouseUpDelegate.Broadcast(Position.x, Position.y);
		}
	}

	void CancelPointerSession(HWND Window)
	{
		if (PointerOwner == EViewportPointerOwner::None)
		{
			return;
		}

#if EDITOR_ENGINE
		const UINT ReleasedButton = PointerOwner == EViewportPointerOwner::Selection ? WM_LBUTTONUP : WM_RBUTTONUP;
#endif
		KeyFrame = {};
		EndPointerSession(LastPointerPosition);
#if EDITOR_ENGINE
		// guoyu:失去捕获后可能收不到物理松键，通知 ImGui 同步释放它记录的按钮。
		ForwardImGuiMessage(Window, ReleasedButton, 0, MAKELPARAM(LastPointerPosition.x, LastPointerPosition.y));
#endif
		if (GetCapture() == Window)
		{
			ReleaseCapture();
		}
	}

	void BeginPointerSession(HWND Window, EViewportPointerOwner Owner, WPARAM Buttons, POINT Position)
	{
		const WPARAM OwnerButton = Owner == EViewportPointerOwner::Selection ? MK_LBUTTON : MK_RBUTTON;
		if (PointerOwner != EViewportPointerOwner::None || (Buttons & (MouseButtonMask & ~OwnerButton)) ||
			!IsFocusedClientPoint(Window, Position))
		{
			return;
		}

#if EDITOR_ENGINE
		if (EditorOwnsPointerAt(Position))
		{
			LastEditorClickFrame = ImGui::GetFrameCount();
			return;
		}
		if (Owner == EViewportPointerOwner::Selection)
		{
			if (auto* Editor = IDirectXDeviceInterfece{}.GetEditorEngine();
				Editor && Editor->TrySelectViewportLight(Position.x, Position.y))
			{
				return;
			}
		}
#endif

		if (GetCapture() == nullptr)
		{
			SetCapture(Window);
		}
		if (GetCapture() != Window)
		{
			return;
		}

		PointerOwner = Owner;
		LastPointerPosition = Position;
		if (PointerOwner == EViewportPointerOwner::Selection)
		{
#if EDITOR_ENGINE
			if (auto* Engine = IDirectXDeviceInterfece{}.GetEngine(); Engine && !Engine->IsPlaying())
			{
				Engine->BeginEditorChange();
			}
#endif
			// guoyu:先按左键实际位置刷新手柄悬停，再通知物体选择和拖拽。
			MouseMoveDelegate.Broadcast(Position.x, Position.y);
			LMouseDownDelegate.Broadcast(Position.x, Position.y);
		}
		else
		{
			MouseDownDelegate.Broadcast(Position.x, Position.y);
		}
	}

	bool OwnsGameplayF10(HWND Window, WPARAM Key, LPARAM KeyFlags)
	{
		if (Key != VK_F10 || (HIWORD(KeyFlags) & KF_ALTDOWN) ||
			Window != FocusedViewportWindow || EditorOwnsKeyboard())
		{
			return false;
		}
		const auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
		if (!Engine
#if EDITOR_ENGINE
			|| !Engine->IsPlaying()
#endif
		)
		{
			return false;
		}
		const auto* World = Engine->GetWorld();
		return World && World->GetInputActions().IsBoundTo(VK_F10);
	}

	void OnViewportKeyDown(HWND Window, WPARAM Key, LPARAM KeyFlags, bool bSystemKey)
	{
		// guoyu:仅首次按下建立按键状态，避免已用于导航或面板的按键在自动重复时触发快捷键。
		if (Window != FocusedViewportWindow || Key >= KeyFrame.Down.size() || KeyFrame.Down[Key] ||
			(HIWORD(KeyFlags) & KF_REPEAT) || EditorOwnsKeyboard())
		{
			return;
		}

		if (bSystemKey && (PointerOwner != EViewportPointerOwner::Navigation ||
			(Key != 'W' && Key != 'A' && Key != 'S' && Key != 'D')))
		{
			return;
		}

		KeyFrame.Down[Key] = true;
		KeyFrame.Pressed[Key] = true;
#if EDITOR_ENGINE
		if (bSystemKey || !ViewportInput::CanUseKeyboardShortcuts())
		{
			return;
		}
		if (Key == VK_DELETE)
		{
			auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
			const auto& Actors = FOperationHandleSelectManage::Get()->GetSelectedActors();
			if (Engine && !Actors.empty())
			{
				std::string Error;
				Engine->QueueActorDeletion(Actors, Error);
			}
		}
		else if (Key == 'W' || Key == 'E' || Key == 'R' || Key == 'F')
		{
			FInputKey InputKey;
			InputKey.KeyName = static_cast<char>(Key);
			ViewportShortcutDelegate.Broadcast(InputKey);
		}
#endif
	}
}

bool ViewportInput::IsKeyDown(UINT InKey)
{
	return FocusedViewportWindow && InKey < KeyFrame.Down.size() && KeyFrame.Down[InKey] && !EditorOwnsKeyboard();
}

FInputKeyFrame ViewportInput::ConsumeKeyFrame()
{
	if (!FocusedViewportWindow || EditorOwnsKeyboard())
	{
		KeyFrame = {};
		return {};
	}
	// Key edges are latched independently so even a complete tap between two frames is delivered.
	const FInputKeyFrame Result = KeyFrame;
	KeyFrame.Pressed.fill(false);
	KeyFrame.Released.fill(false);
	return Result;
}

bool ViewportInput::CanUseKeyboardShortcuts()
{
#if EDITOR_ENGINE
	const auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
	if (Engine && Engine->IsPlaying())
	{
		return false;
	}
#endif
	return FocusedViewportWindow && PointerOwner == EViewportPointerOwner::None && !EditorOwnsKeyboard();
}

void ResetViewportInputForLevelSwitch(HWND Window)
{
	KeyFrame = {};
	CancelPointerSession(Window);
}

LRESULT CALLBACK EngineWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	const POINT MousePosition = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	const bool bOwnerReleased = (msg == WM_LBUTTONUP && PointerOwner == EViewportPointerOwner::Selection) ||
		(msg == WM_RBUTTONUP && PointerOwner == EViewportPointerOwner::Navigation);
	if (bOwnerReleased)
	{
		// guoyu:ImGui 松键时可能同步触发 WM_CAPTURECHANGED，先结束本次交互以免重复通知。
		EndPointerSession(MousePosition);
	}
#if EDITOR_ENGINE
	const LRESULT ImGuiResult = ForwardImGuiMessage(hwnd, msg, wParam, lParam);
#endif

	switch (msg)
	{
	case WM_CLOSE:
		CancelPointerSession(hwnd);
#if EDITOR_ENGINE
		if (ImGui::GetCurrentContext() && ImGui::GetFrameCount() > 0 && ImGui::GetIO().IniFilename)
		{
			ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);
		}
#endif
		PostQuitMessage(0);
		return 0;
	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
		BeginPointerSession(hwnd, EViewportPointerOwner::Selection, wParam, MousePosition);
		return 0;
	case WM_RBUTTONDOWN:
	case WM_RBUTTONDBLCLK:
		BeginPointerSession(hwnd, EViewportPointerOwner::Navigation, wParam, MousePosition);
		return 0;
	case WM_LBUTTONUP:
	case WM_RBUTTONUP:
		if (bOwnerReleased && !(wParam & MouseButtonMask) && GetCapture() == hwnd)
		{
			ReleaseCapture();
		}
		return 0;
	case WM_MOUSEMOVE:
		LastPointerPosition = MousePosition;
		if ((PointerOwner == EViewportPointerOwner::Selection && !(wParam & MK_LBUTTON)) ||
			(PointerOwner == EViewportPointerOwner::Navigation && !(wParam & MK_RBUTTON)))
		{
			CancelPointerSession(hwnd);
		}
		else if (PointerOwner != EViewportPointerOwner::None ||
			(IsFocusedClientPoint(hwnd, MousePosition) && !EditorOwnsPointerAt(MousePosition)))
		{
			MouseMoveDelegate.Broadcast(MousePosition.x, MousePosition.y);
		}
		return 0;
	case WM_MOUSEWHEEL:
	{
		POINT ClientPosition = MousePosition;
		if (PointerOwner == EViewportPointerOwner::None && ScreenToClient(hwnd, &ClientPosition) &&
			IsFocusedClientPoint(hwnd, ClientPosition) && !EditorOwnsPointerAt(ClientPosition))
		{
			MousesWheelsDelegate.Broadcast(MousePosition.x, MousePosition.y, GET_WHEEL_DELTA_WPARAM(wParam));
		}
		return 0;
	}
	case WM_KEYDOWN:
	case WM_SYSKEYDOWN:
	{
		const bool bGameplayF10 = OwnsGameplayF10(hwnd, wParam, lParam);
		OnViewportKeyDown(hwnd, wParam, lParam, msg == WM_SYSKEYDOWN && !bGameplayF10);
		if (bGameplayF10)
		{
			return 0;
		}
		break;
	}
	case WM_KEYUP:
	case WM_SYSKEYUP:
		if (wParam < KeyFrame.Down.size() && KeyFrame.Down[wParam])
		{
			KeyFrame.Down[wParam] = false;
			KeyFrame.Released[wParam] = true;
		}
		if (OwnsGameplayF10(hwnd, wParam, lParam))
		{
			return 0;
		}
		break;
	case WM_SETFOCUS:
		FocusedViewportWindow = hwnd;
		break;
	case WM_ACTIVATEAPP:
		if (wParam)
		{
			break;
		}
		[[fallthrough]];
	case WM_KILLFOCUS:
		FocusedViewportWindow = nullptr;
		[[fallthrough]];
	case WM_CANCELMODE:
		KeyFrame = {};
		CancelPointerSession(hwnd);
		break;
	case WM_CAPTURECHANGED:
		CancelPointerSession(hwnd);
		break;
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

#if EDITOR_ENGINE
	if (ImGuiResult)
	{
		return ImGuiResult;
	}
#endif
	return DefWindowProc(hwnd, msg, wParam, lParam);
}
