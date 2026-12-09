#include "WinApp.h"
#include <cassert>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif
namespace ReepEngine {

// --------------------
// ウィンドウプロシージャ
// --------------------
LRESULT CALLBACK WinApp::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    auto* app = reinterpret_cast<WinApp*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        app = static_cast<WinApp*>(reinterpret_cast<CREATESTRUCT*>(lparam)->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    // Reuse dispatched input: DirectInput reacquisition alone cannot distinguish
    // an activation click from a button held in another window.
    if (app) {
        if (msg == WM_LBUTTONDOWN && GetForegroundWindow() == hwnd) {
            app->clientLeftClick_ = true;
            app->clientLeftClickPosition_ = {
                static_cast<SHORT>(LOWORD(lparam)), static_cast<SHORT>(HIWORD(lparam)) };
        } else if (msg == WM_KILLFOCUS ||
            (msg == WM_ACTIVATE && LOWORD(wparam) == WA_INACTIVE) ||
            (msg == WM_ACTIVATEAPP && !wparam) || msg == WM_NCDESTROY) {
            app->clientLeftClick_ = false;
            app->SetGameplayCursorArea({});
        }
    }
    if (msg == WM_NCDESTROY) SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);

    // Window shortcut shared by every scene; ignore key-repeat and inactive input.
    if (app && msg == WM_KEYDOWN && wparam == VK_F8 &&
        GetForegroundWindow() == hwnd && (lparam & (1LL << 30)) == 0) {
        app->f8Pressed_ = true;
    }
    if (app && msg == WM_KEYDOWN && wparam == VK_F11 &&
        GetForegroundWindow() == hwnd && (lparam & (1LL << 30)) == 0) {
        app->ToggleFullscreen();
        return 0;
    }

    if (app && msg == WM_SETCURSOR && LOWORD(lparam) == HTCLIENT &&
        !IsRectEmpty(&app->gameplayCursorArea_) && app->UpdateGameplayCursor()) {
        return TRUE;
    }

#ifdef USE_IMGUI
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
        return true;
    }
#endif
    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, msg, wparam, lparam);
}

// --------------------
// 初期化
// --------------------
void WinApp::Initialize() {

    // ウィンドウクラス登録
    wc_ = {};
    wc_.lpfnWndProc = WindowProc;
    wc_.lpszClassName = L"CG2WindowClass";
    wc_.hInstance = GetModuleHandle(nullptr);
    wc_.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClass(&wc_);

    // クライアント領域サイズ
    RECT wrc{ 0, 0, kClientWidth, kClientHeight };
    AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, FALSE);

    // ウィンドウ生成
    hwnd_ = CreateWindow(
        wc_.lpszClassName,
        L"LE2C_26_ワカマツ_サンガ",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        wrc.right - wrc.left,
        wrc.bottom - wrc.top,
        nullptr, nullptr,
        wc_.hInstance,
        this);

    assert(hwnd_ != nullptr);

    ShowWindow(hwnd_, SW_SHOW);
}

void WinApp::SetFullscreen(bool fullscreen) {
    if (!hwnd_ || isFullscreen_ == fullscreen) {
        return;
    }

    if (fullscreen) {
        windowedStyle_ = GetWindowLongPtr(hwnd_, GWL_STYLE);
        windowedExStyle_ = GetWindowLongPtr(hwnd_, GWL_EXSTYLE);
        windowedPlacement_.length = sizeof(WINDOWPLACEMENT);
        GetWindowPlacement(hwnd_, &windowedPlacement_);

        HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
        MONITORINFO monitorInfo{};
        monitorInfo.cbSize = sizeof(MONITORINFO);
        if (!GetMonitorInfo(monitor, &monitorInfo)) {
            return;
        }

        const LONG_PTR fullscreenStyle = windowedStyle_ & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW);
        const LONG_PTR fullscreenExStyle =
            windowedExStyle_ &
            ~static_cast<LONG_PTR>(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE);

        SetWindowLongPtr(hwnd_, GWL_STYLE, fullscreenStyle);
        SetWindowLongPtr(hwnd_, GWL_EXSTYLE, fullscreenExStyle);
        SetWindowPos(
            hwnd_,
            HWND_TOP,
            monitorInfo.rcMonitor.left,
            monitorInfo.rcMonitor.top,
            monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
            monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
            SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        ShowWindow(hwnd_, SW_SHOW);
        isFullscreen_ = true;
        return;
    }

    SetWindowLongPtr(hwnd_, GWL_STYLE, windowedStyle_);
    SetWindowLongPtr(hwnd_, GWL_EXSTYLE, windowedExStyle_);
    SetWindowPlacement(hwnd_, &windowedPlacement_);
    SetWindowPos(
        hwnd_,
        nullptr,
        0,
        0,
        0,
        0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    ShowWindow(hwnd_, SW_SHOW);
    isFullscreen_ = false;
}

void WinApp::ToggleFullscreen() {
    SetFullscreen(!isFullscreen_);
}

int32_t WinApp::GetClientWidth() const {
    if (!hwnd_) {
        return kClientWidth;
    }

    RECT rect{};
    if (!GetClientRect(hwnd_, &rect)) {
        return kClientWidth;
    }
    return static_cast<int32_t>(rect.right - rect.left);
}

int32_t WinApp::GetClientHeight() const {
    if (!hwnd_) {
        return kClientHeight;
    }

    RECT rect{};
    if (!GetClientRect(hwnd_, &rect)) {
        return kClientHeight;
    }
    return static_cast<int32_t>(rect.bottom - rect.top);
}

bool WinApp::ProcessMessage() {
    clientLeftClick_ = false;
    f8Pressed_ = false;
    MSG msg{};

    // Drain activation and click messages before ImGui/Input/scene update.
    // Processing just one message could defer the activation click for frames.
    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return true;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return false;
}

bool WinApp::WasLeftClickInClient() const {
    RECT client{};
    return clientLeftClick_ && hwnd_ && GetForegroundWindow() == hwnd_ &&
        GetClientRect(hwnd_, &client) && PtInRect(&client, clientLeftClickPosition_);
}

void WinApp::SetGameplayCursorArea(const RECT& clientArea) {
    if (IsRectEmpty(&clientArea) && IsRectEmpty(&gameplayCursorArea_) && !gameplayCursorHidden_) {
        return;
    }
    gameplayCursorArea_ = clientArea;
    UpdateGameplayCursor();
}

bool WinApp::UpdateGameplayCursor() {
    POINT cursor{};
    RECT clientRect{};
    const bool cursorInClient = hwnd_ && GetCursorPos(&cursor) && WindowFromPoint(cursor) == hwnd_ &&
        ScreenToClient(hwnd_, &cursor) && GetClientRect(hwnd_, &clientRect) && PtInRect(&clientRect, cursor);
    const bool hide = cursorInClient && GetForegroundWindow() == hwnd_ && PtInRect(&gameplayCursorArea_, cursor);

    if (hide != gameplayCursorHidden_) {
#ifdef USE_IMGUI
        // The Win32 backend can also change the native cursor from NewFrame.
        if (ImGui::GetCurrentContext()) {
            ImGuiIO& io = ImGui::GetIO();
            if (hide) {
                restoreImGuiCursorChanges_ = (io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange) == 0;
                io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            } else if (restoreImGuiCursorChanges_) {
                io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
                restoreImGuiCursorChanges_ = false;
            }
        }
#endif
        if (!hide && cursorInClient) {
            SetCursor(wc_.hCursor);
        }
        gameplayCursorHidden_ = hide;
    }
    if (hide) {
        SetCursor(nullptr);
    }
    return hide;
}


// --------------------
// 終了処理
// --------------------
void WinApp::Finalize() {

    if (hwnd_) {
        SetGameplayCursorArea({});
        SetWindowLongPtr(hwnd_, GWLP_USERDATA, 0);
        clientLeftClick_ = false;
        //CloseWindow(hwnd); // もともと main.cpp の最後にあったやつ
        hwnd_ = nullptr;
    }

    // CoInitializeEx とペア
    CoUninitialize();
}

} // namespace ReepEngine
