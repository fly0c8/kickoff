#pragma once
#include "raylib.h"

struct ButtonState {
    bool down = false;
    bool pressed = false;
    bool released = false;
};

// One frame of abstract controller input. The game never asks raylib directly
// about buttons, so adding more local players later just means more InputDevices.
struct PadState {
    Vector2 move{0, 0};   // screen-space direction, length 0..1 (y points down)
    bool sprint = false;  // RT       (keyboard: Shift)
    ButtonState a;        // pass / call for the ball        (keyboard: J or Space)
    ButtonState x;        // attack: tackle / keeper dive     (keyboard: K)
    ButtonState b;        // wide pass (hold for distance)    (keyboard: L)
    ButtonState y;        // sharp shot (hold for power)      (keyboard: I)
    ButtonState start;    // pause                            (keyboard: Enter / P)
    ButtonState back;     // back                             (keyboard: Esc / Backspace)
    ButtonState rb;       // switch to player nearest the ball (keyboard: Q)
};

// Keep the "pressed"/"released" edges of `fresh` until a fixed simulation step consumes them.
void LatchPad(PadState& latched, const PadState& fresh);
void ClearEdges(PadState& pad);

struct InputDevice {
    int gamepad = 0;       // raylib gamepad index, -1 = none
    bool keyboard = true;  // also read the keyboard

    PadState Read() const;
};
