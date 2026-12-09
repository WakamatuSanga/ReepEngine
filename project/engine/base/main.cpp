#include <Windows.h>
#include "MyGame.h"
#include "Engine/Core/SrvManager.h"
#include "Engine/Utility/Logger.h"

// COM例外ハンドラ
static LONG WINAPI ExportDump(EXCEPTION_POINTERS* exception) {
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // COMシステムの初期化
    CoInitializeEx(0, COINIT_MULTITHREADED);
    SetUnhandledExceptionFilter(ExportDump);

    // --- ゲームエンジン（MyGame）の実行 ---
    MyGame* game = MyGame::GetInstance();

    int exitCode = 0;
    try {
        game->Initialize(); // 全ての初期化
        game->Run();        // メインループ（更新と描画）
    } catch (const ReepEngine::SrvDescriptorUnavailable& error) {
        ReepEngine::logger::Log(std::string("[Shared SRV] ") + error.what() + "\n");
        exitCode = 1;
    }
    game->Finalize();   // 全ての解放処理

    // -------------------

    CoUninitialize();
    return exitCode;
}
