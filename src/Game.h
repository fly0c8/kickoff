#pragma once
#include "Input.h"
#include "Match.h"

// Screen flow: Title -> Setup (pick position, difficulty, length) -> Match -> back to Title.
class Game {
public:
    void Init();
    void Frame();   // update + draw one frame
    bool WantsQuit() const { return quit; }

private:
    enum class Screen { Title, Setup, Playing };

    void UpdateTitle();
    void DrawTitle() const;
    void UpdateSetup();
    void DrawSetup() const;
    void UpdatePlaying(float dt);
    void DrawPlaying() const;
    void StartMatch();

    Rectangle SetupMap() const;
    Vector2 SlotScreenPos(int slot) const;

    Screen screen = Screen::Title;
    InputDevice device;   // P1: keyboard + first connected gamepad
    PadState pad;
    Match match;

    int selectedSlot = 10;   // striker
    int difficulty = 1;
    int lengthIdx = 1;
    bool paused = false;
    bool quit = false;
    bool navHeld = false;
    float time = 0;
};
