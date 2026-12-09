#pragma once
#include <Windows.h>
#include <cstdint>

namespace ReepEngine {

class WinApp {
public:
    static const int32_t kClientWidth = 1280;
    static const int32_t kClientHeight = 720;

public:
    WinApp() = default;
    ~WinApp() = default; 

    // ウィンドウプロシージャ
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

    // 初期化 / 終了
    void Initialize();        // WindowsAPI の初期化
    bool ProcessMessage();
    void Finalize();          // WindowsAPI の終了処理 ← 追加

    void SetFullscreen(bool fullscreen);
    void ToggleFullscreen();
    bool IsFullscreen() const { return isFullscreen_; }
    int32_t GetClientWidth() const;
    int32_t GetClientHeight() const;
    // A new press delivered to this window's client area in the current message pump.
    bool WasLeftClickInClient() const;
    bool WasF8Pressed() const { return f8Pressed_; }
    void SetGameplayCursorArea(const RECT& clientArea);

    // getter
    HWND      GetHwnd()      const { return hwnd_; }
    HINSTANCE GetHInstance() const { return wc_.hInstance; }

private:
    bool UpdateGameplayCursor();

    WNDCLASS wc_{};    // ウィンドウクラス
    HWND     hwnd_ = nullptr;
    WINDOWPLACEMENT windowedPlacement_{ sizeof(WINDOWPLACEMENT) };
    LONG_PTR windowedStyle_ = WS_OVERLAPPEDWINDOW;
    LONG_PTR windowedExStyle_ = 0;
    bool isFullscreen_ = false;
    bool clientLeftClick_ = false;
    bool f8Pressed_ = false;
    POINT clientLeftClickPosition_{};
    RECT gameplayCursorArea_{};
    bool gameplayCursorHidden_ = false;
#ifdef USE_IMGUI
    bool restoreImGuiCursorChanges_ = false;
#endif
};

} // namespace ReepEngine
