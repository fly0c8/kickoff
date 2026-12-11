// Kickoff - a top-down arcade football game in the spirit of Kick Off (Amiga).
// (c) 2026 ZeroC8
// C++17 + raylib 5.5. Builds for the desktop and, with Emscripten, for the browser (WebAssembly).

#include <cstdlib>
#include <ctime>
#include "Audio.h"
#include "Game.h"
#include "raylib.h"

#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

static Game* gGame = nullptr;

static void Frame()
{
#if !defined(PLATFORM_WEB)
    bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
    if (IsKeyPressed(KEY_F11) || (alt && IsKeyPressed(KEY_ENTER))) ToggleBorderlessWindowed();
#endif
    sfx::Update(GetFrameTime());
    gGame->Frame();
}

int main()
{
    srand((unsigned)time(nullptr));

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Kickoff  (c) 2026 ZeroC8");
    SetWindowMinSize(800, 450);
    SetExitKey(KEY_NULL);   // Esc is used in menus

    InitAudioDevice();
    // The crowd is synthesised on the very first start (cached afterwards): show something meanwhile.
    BeginDrawing();
    ClearBackground(Color{30, 34, 40, 255});
    DrawText("WARMING UP THE CROWD...", GetScreenWidth() / 2 - MeasureText("WARMING UP THE CROWD...", 30) / 2, GetScreenHeight() / 2 - 15, 30, RAYWHITE);
    EndDrawing();
    sfx::Init();

    Game game;
    game.Init();
    gGame = &game;

#if defined(PLATFORM_WEB)
    // The browser drives the loop (requestAnimationFrame); this call never returns.
    emscripten_set_main_loop(Frame, 0, 1);
#else
    SetTargetFPS(144);
    while (!WindowShouldClose() && !game.WantsQuit()) Frame();
#endif

    sfx::Shutdown();
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
