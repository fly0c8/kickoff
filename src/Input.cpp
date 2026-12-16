#include "Input.h"
#include "Util.h"

namespace {

ButtonState PadButton(int pad, int button)
{
    ButtonState s;
    s.down = IsGamepadButtonDown(pad, button);
    s.pressed = IsGamepadButtonPressed(pad, button);
    s.released = IsGamepadButtonReleased(pad, button);
    return s;
}

ButtonState Keys(int k1, int k2 = KEY_NULL)
{
    ButtonState s;
    s.down = IsKeyDown(k1) || (k2 != KEY_NULL && IsKeyDown(k2));
    s.pressed = IsKeyPressed(k1) || (k2 != KEY_NULL && IsKeyPressed(k2));
    s.released = IsKeyReleased(k1) || (k2 != KEY_NULL && IsKeyReleased(k2));
    return s;
}

void Merge(ButtonState& a, const ButtonState& b)
{
    a.down |= b.down;
    a.pressed |= b.pressed;
    a.released |= b.released;
}

Vector2 RadialDeadzone(Vector2 v, float dz)
{
    float l = Len(v);
    if (l < dz) return Vector2{0, 0};
    float scaled = fminf(1.0f, (l - dz) / (1.0f - dz));
    return Vector2{v.x / l * scaled, v.y / l * scaled};
}

void LatchButton(ButtonState& l, const ButtonState& f)
{
    l.down = f.down;
    l.pressed |= f.pressed;
    l.released |= f.released;
}

} // namespace

void LatchPad(PadState& l, const PadState& f)
{
    l.move = f.move;
    l.sprint = f.sprint;
    LatchButton(l.a, f.a);
    LatchButton(l.b, f.b);
    LatchButton(l.x, f.x);
    LatchButton(l.y, f.y);
    LatchButton(l.start, f.start);
    LatchButton(l.back, f.back);
    LatchButton(l.rb, f.rb);
}

void ClearEdges(PadState& p)
{
    ButtonState* all[] = {&p.a, &p.b, &p.x, &p.y, &p.start, &p.back, &p.rb};
    for (ButtonState* b : all) b->pressed = b->released = false;
}

int InputDevice::ActiveGamepad() const
{
    if (gamepad != AnyGamepad) return (gamepad >= 0 && IsGamepadAvailable(gamepad)) ? gamepad : -1;
    for (int i = 0; i < 4; ++i)   // raylib's MAX_GAMEPADS
        if (IsGamepadAvailable(i)) return i;
    return -1;
}

PadState InputDevice::Read() const
{
    PadState s;
    Vector2 mv{0, 0};

    const int gamepad = ActiveGamepad();
    if (gamepad >= 0) {
        Vector2 stick{GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_X),
                      GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_Y)};
        stick = RadialDeadzone(stick, 0.22f);
        Vector2 dpad{
            (float)IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) -
                (float)IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_LEFT),
            (float)IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_DOWN) -
                (float)IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_FACE_UP)};
        mv = Vector2Add(stick, dpad);

        s.a = PadButton(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        s.b = PadButton(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        s.x = PadButton(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
        s.y = PadButton(gamepad, GAMEPAD_BUTTON_RIGHT_FACE_UP);
        s.start = PadButton(gamepad, GAMEPAD_BUTTON_MIDDLE_RIGHT);
        s.back = PadButton(gamepad, GAMEPAD_BUTTON_MIDDLE_LEFT);

        float rt = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_RIGHT_TRIGGER);
        s.rb = PadButton(gamepad, GAMEPAD_BUTTON_RIGHT_TRIGGER_1);   // right bumper
        s.sprint = rt > 0.3f || IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_RIGHT_TRIGGER_2);
    }

    if (keyboard) {
        float kx = (float)(IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) - (float)(IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT));
        float ky = (float)(IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) - (float)(IsKeyDown(KEY_W) || IsKeyDown(KEY_UP));
        mv = Vector2Add(mv, Vector2{kx, ky});
        Merge(s.a, Keys(KEY_J, KEY_SPACE));
        Merge(s.x, Keys(KEY_K));
        Merge(s.b, Keys(KEY_L));
        Merge(s.y, Keys(KEY_I));
        Merge(s.start, Keys(KEY_ENTER, KEY_P));
        Merge(s.back, Keys(KEY_ESCAPE, KEY_BACKSPACE));
        Merge(s.rb, Keys(KEY_Q));
        s.sprint |= IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    }

    float l = Len(mv);
    if (l > 1.0f) mv = Vector2{mv.x / l, mv.y / l};
    s.move = mv;
    return s;
}
