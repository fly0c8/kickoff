#include "Game.h"
#include <cmath>
#include <cstdio>
#include "Audio.h"
#include "Util.h"

namespace {

const float kHalfLengths[] = {120.0f, 180.0f, 300.0f};
const char* kHalfLabels[] = {"2 MIN HALVES", "3 MIN HALVES", "5 MIN HALVES"};
const char* kDiffLabels[] = {"EASY", "NORMAL", "HARD"};

int Unit() { return (int)(GetScreenHeight() / 720.0f * 20.0f); }

void Centered(const char* t, float cx, float y, int size, Color c)
{
    int w = MeasureText(t, size);
    DrawText(t, (int)(cx - w / 2) + size / 10 + 1, (int)y + size / 10 + 1, size, Color{0, 0, 0, 150});
    DrawText(t, (int)(cx - w / 2), (int)y, size, c);
}

void DrawStripes(float scroll)
{
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    float h = sh / 8.0f;
    float off = fmodf(scroll, h * 2.0f);
    for (int i = -2; i < 10; ++i) {
        Color c = (i % 2 == 0) ? Color{58, 140, 60, 255} : Color{66, 152, 66, 255};
        DrawRectangleRec(Rectangle{0, i * h + off, sw, h + 1}, c);
    }
}

} // namespace

void Game::Init()
{
    device.gamepad = InputDevice::AnyGamepad;
    device.keyboard = true;
}

void Game::Frame()
{
    float dt = GetFrameTime();
    time += dt;
    pad = device.Read();

    switch (screen) {
    case Screen::Title: UpdateTitle(); break;
    case Screen::Setup: UpdateSetup(); break;
    case Screen::Playing: UpdatePlaying(dt); break;
    }

    BeginDrawing();
    switch (screen) {
    case Screen::Title: DrawTitle(); break;
    case Screen::Setup: DrawSetup(); break;
    case Screen::Playing: DrawPlaying(); break;
    }
    EndDrawing();
}

// ---------------------------------------------------------------------------
// Title
// ---------------------------------------------------------------------------

void Game::UpdateTitle()
{
    if (pad.a.pressed || pad.start.pressed) screen = Screen::Setup;
#if !defined(PLATFORM_WEB)   // a browser tab can't quit itself
    if (pad.back.pressed || pad.b.pressed) quit = true;
#endif
}

void Game::DrawTitle() const
{
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    int u = Unit();
    ClearBackground(BLACK);
    DrawStripes(time * 40.0f);
    DrawRectangle(0, 0, (int)sw, (int)sh, Color{0, 0, 0, 90});

    // bouncing ball
    float bx = sw * 0.5f + sinf(time * 1.3f) * sw * 0.3f;
    float bz = fabsf(sinf(time * 3.0f)) * u * 6.0f;
    float by = sh * 0.62f;
    DrawEllipse((int)(bx + bz * 0.3f), (int)(by + u), u * 1.2f, u * 0.6f, Color{0, 0, 0, 90});
    DrawCircleV(Vector2{bx, by - bz}, u * 1.2f, WHITE);
    DrawCircleV(Vector2{bx + u * 0.3f, by - bz - u * 0.3f}, u * 0.35f, Color{30, 30, 30, 255});
    DrawCircleV(Vector2{bx - u * 0.5f, by - bz + u * 0.3f}, u * 0.3f, Color{30, 30, 30, 255});

    float wob = sinf(time * 2.0f) * u * 0.3f;
    Centered("KICKOFF", sw * 0.5f + 4, sh * 0.2f + wob + 4, u * 6, Color{120, 30, 70, 255});
    Centered("KICKOFF", sw * 0.5f, sh * 0.2f + wob, u * 6, Color{255, 140, 185, 255});
    Centered("ARCADE FOOTBALL", sw * 0.5f, sh * 0.2f + u * 7, (int)(u * 1.4f), WHITE);

    if ((int)(time * 2.0f) % 2 == 0) Centered("PRESS  A  /  ENTER", sw * 0.5f, sh * 0.78f, (int)(u * 1.5f), Color{255, 230, 80, 255});
#if !defined(PLATFORM_WEB)
    Centered("B / ESC  QUIT", sw * 0.5f, sh * 0.78f + u * 2.4f, (int)(u * 0.8f), Color{220, 220, 220, 255});
#endif

    Centered("(C) 2026 ZEROC8", sw * 0.5f, sh - u * 4.4f, (int)(u * 0.9f), Color{255, 255, 255, 255});
    Centered("BUILD " __DATE__ " " __TIME__, sw * 0.5f, sh - u * 3.0f, (int)(u * 0.6f), Color{150, 150, 150, 255});
#if defined(PLATFORM_WEB)
    const char* noPad = "KEYBOARD READY - PRESS A BUTTON ON YOUR CONTROLLER TO USE IT";
#else
    const char* noPad = "NO CONTROLLER FOUND - KEYBOARD READY";
#endif
    const int padIdx = device.ActiveGamepad();
    const char* padTxt = padIdx >= 0 ? TextFormat("CONTROLLER: %s", GetGamepadName(padIdx)) : noPad;
    Centered(padTxt, sw * 0.5f, sh - u * 1.6f, (int)(u * 0.7f), Color{200, 200, 200, 255});
}

// ---------------------------------------------------------------------------
// Setup: choose position
// ---------------------------------------------------------------------------

Rectangle Game::SetupMap() const
{
    float sh = (float)GetScreenHeight();
    float h = sh * 0.72f;
    float w = h * cfg::PitchWidth / cfg::PitchLength;
    return Rectangle{sh * 0.08f, sh * 0.16f, w, h};
}

Vector2 Game::SlotScreenPos(int slot) const
{
    Rectangle m = SetupMap();
    Vector2 b = kFormation[slot].base;
    // show the team attacking up, in its kick-off shape, top half of the map = opponent's half
    return Vector2{m.x + (b.x + cfg::HalfW) / cfg::PitchWidth * m.width,
                   m.y + (b.y * 0.9f + cfg::HalfL) / cfg::PitchLength * m.height};
}

void Game::UpdateSetup()
{
    if (pad.b.pressed || pad.back.pressed) {
        screen = Screen::Title;
        return;
    }
    if (pad.y.pressed) difficulty = (difficulty + 1) % 3;
    if (pad.x.pressed) lengthIdx = (lengthIdx + 1) % 3;
    if (pad.a.pressed || pad.start.pressed) {
        StartMatch();
        return;
    }

    // stick / d-pad navigation between formation slots
    float mag = Len(pad.move);
    if (mag < 0.35f) navHeld = false;
    if (mag > 0.6f && !navHeld) {
        navHeld = true;
        Vector2 d = Vector2Scale(pad.move, 1.0f / mag);
        Vector2 cur = SlotScreenPos(selectedSlot);
        int best = -1;
        float bestCost = 1e9f;
        for (int i = 0; i < cfg::TeamSize; ++i) {
            if (i == selectedSlot) continue;
            Vector2 v = Vector2Subtract(SlotScreenPos(i), cur);
            float along = Dot(v, d);
            if (along <= 1.0f) continue;
            float cost = along + fabsf(Cross(d, v)) * 2.0f;
            if (cost < bestCost) { bestCost = cost; best = i; }
        }
        if (best >= 0) {
            selectedSlot = best;
            sfx::Bounce(0.6f);
        }
    }

    // mouse is handy too
    for (int i = 0; i < cfg::TeamSize; ++i) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && Dist(GetMousePosition(), SlotScreenPos(i)) < Unit() * 1.4f) selectedSlot = i;
    }
}

void Game::DrawSetup() const
{
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    int u = Unit();
    ClearBackground(Color{30, 34, 40, 255});
    DrawText("CHOOSE YOUR STARTING PLAYER", (int)(sh * 0.08f), (int)(sh * 0.05f), (int)(u * 2.0f), WHITE);

    // mini pitch
    Rectangle m = SetupMap();
    for (int i = 0; i < 10; ++i)
        DrawRectangleRec(Rectangle{m.x, m.y + i * m.height / 10.0f, m.width, m.height / 10.0f + 1}, (i % 2) ? Color{58, 140, 60, 255} : Color{66, 152, 66, 255});
    Color line{255, 255, 255, 170};
    DrawRectangleLinesEx(m, 2, line);
    DrawLineEx(Vector2{m.x, m.y + m.height / 2}, Vector2{m.x + m.width, m.y + m.height / 2}, 2, line);
    DrawCircleLinesV(Vector2{m.x + m.width / 2, m.y + m.height / 2}, cfg::CenterCircleR / cfg::PitchWidth * m.width, line);
    float paw = cfg::PenaltyAreaW / cfg::PitchWidth * m.width, pad_ = cfg::PenaltyAreaD / cfg::PitchLength * m.height;
    DrawRectangleLinesEx(Rectangle{m.x + (m.width - paw) / 2, m.y, paw, pad_}, 2, line);
    DrawRectangleLinesEx(Rectangle{m.x + (m.width - paw) / 2, m.y + m.height - pad_, paw, pad_}, 2, line);
    Centered("ATTACK", m.x + m.width / 2, m.y - u * 1.3f, (int)(u * 0.8f), Color{255, 230, 80, 255});

    Color shirt{245, 120, 165, 255};
    for (int i = 0; i < cfg::TeamSize; ++i) {
        Vector2 p = SlotScreenPos(i);
        bool sel = i == selectedSlot;
        float r = u * (sel ? 1.2f : 0.9f) * (sel ? 1.0f + 0.08f * sinf(time * 8.0f) : 1.0f);
        if (sel) DrawCircleV(p, r + 5, Color{255, 220, 0, 255});
        DrawCircleV(p, r, i == 0 ? Color{40, 40, 40, 255} : shirt);
        const char* num = TextFormat("%d", kFormation[i].number);
        Centered(num, p.x, p.y - u * 0.45f, (int)(u * 0.9f), WHITE);
        Centered(RoleShort(kFormation[i].role), p.x, p.y + r + 2, (int)(u * 0.65f), WHITE);
    }

    // info panel
    float px = m.x + m.width + u * 1.5f;
    float py = m.y;
    {
        Role r = kFormation[selectedSlot].role;
        DrawText(TextFormat("#%d  %s", kFormation[selectedSlot].number, kPlayerNames[0][selectedSlot]), (int)px, (int)py, (int)(u * 1.6f), Color{255, 220, 0, 255});
        DrawText(RoleName(r), (int)px, (int)(py + u * 1.7f), (int)(u * 0.9f), Color{200, 230, 255, 255});
        DrawText("You kick off with this player. After\nthat, like Kick Off, you always control\nwhoever has or is nearest the ball.", (int)px, (int)(py + u * 3.2f), u, WHITE);
    }

    float oy = py + u * 7.8f;
    DrawText(TextFormat("Y  DIFFICULTY:  %s", kDiffLabels[difficulty]), (int)px, (int)oy, u, Color{200, 230, 255, 255});
    DrawText(TextFormat("X  LENGTH:      %s", kHalfLabels[lengthIdx]), (int)px, (int)(oy + u * 1.5f), u, Color{200, 230, 255, 255});

    float cy = oy + u * 4.0f;
    DrawText("CONTROLS              PAD        KEYS", (int)px, (int)cy, (int)(u * 0.8f), Color{255, 230, 80, 255});
    const char* rows[] = {
        "Move                  L-stick    WASD/arrows",
        "Sprint                RT         Shift",
        "Pass (hold=distance)  A          J / Space",
        "Cross (hold=distance) B          L",
        "Sharp shot (hold)     Y          I",
        "Attack: steal ball    X          K",
        "Aftertouch            stick right after a kick",
        "Pause                 Start      Enter / P",
    };
    for (int i = 0; i < 8; ++i) DrawText(rows[i], (int)px, (int)(cy + u * (1.2f + i * 1.05f)), (int)(u * 0.8f), Color{220, 220, 220, 255});

    if ((int)(time * 2.0f) % 2 == 0) DrawText("A  KICK OFF!", (int)px, (int)(sh - u * 2.6f), (int)(u * 1.5f), Color{120, 255, 120, 255});
    DrawText("B  BACK", (int)(sw - u * 6), (int)(sh - u * 2.0f), (int)(u * 0.8f), Color{200, 200, 200, 255});
}

void Game::StartMatch()
{
    MatchSettings s;
    s.difficulty = difficulty;
    s.halfSeconds = kHalfLengths[lengthIdx];

    std::vector<Human> humans;
    Human p1;
    p1.device = device;
    p1.team = 0;
    p1.fixedSlot = selectedSlot;
    p1.autoSwitch = true;   // single player: always control the team-mate nearest the ball
    p1.label = "P1";
    p1.color = Color{255, 220, 0, 255};
    humans.push_back(p1);
    // Multiplayer later: push more Humans here with device.gamepad = 1, 2, ... and their own team/slot.

    match.Init(s, humans);
    paused = false;
    screen = Screen::Playing;
}

// ---------------------------------------------------------------------------
// Playing
// ---------------------------------------------------------------------------

void Game::UpdatePlaying(float dt)
{
    if (match.State() == MatchState::FullTime) {
        if (match.CanLeaveFullTime()) {
            if (pad.a.pressed || pad.start.pressed) StartMatch();
            if (pad.b.pressed || pad.back.pressed) {
                sfx::SetCrowd(false);
                screen = Screen::Setup;
            }
        }
        match.Update(dt);
        return;
    }
    if (paused) {
        if (pad.start.pressed || pad.a.pressed) paused = false;
        if (pad.b.pressed || pad.back.pressed) {
            paused = false;
            sfx::SetCrowd(false);
            screen = Screen::Setup;
        }
        return;
    }
    if (pad.start.pressed || pad.back.pressed) {
        paused = true;
        return;
    }
    match.Update(dt);
}

void Game::DrawPlaying() const
{
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    int u = Unit();
    match.Draw();

    if (paused) {
        DrawRectangle(0, 0, (int)sw, (int)sh, Color{0, 0, 0, 150});
        Centered("PAUSED", sw * 0.5f, sh * 0.3f, u * 4, WHITE);
        Centered("A / START   RESUME", sw * 0.5f, sh * 0.3f + u * 6, (int)(u * 1.2f), Color{120, 255, 120, 255});
        Centered("B / BACK   QUIT TO MENU", sw * 0.5f, sh * 0.3f + u * 8, (int)(u * 1.2f), Color{255, 160, 160, 255});
    }

    if (match.State() == MatchState::FullTime) {
        DrawRectangle(0, 0, (int)sw, (int)sh, Color{0, 0, 0, 140});
        Centered("FULL TIME", sw * 0.5f, sh * 0.25f, u * 4, WHITE);
        const Team& a = match.GetTeam(0);
        const Team& b = match.GetTeam(1);
        Centered(TextFormat("%s  %d - %d  %s", a.name.c_str(), a.score, b.score, b.name.c_str()), sw * 0.5f, sh * 0.25f + u * 5.5f, (int)(u * 1.6f), Color{255, 230, 80, 255});
        const char* verdict = a.score > b.score ? "YOU WIN!" : (a.score < b.score ? "YOU LOSE..." : "DRAW");
        Centered(verdict, sw * 0.5f, sh * 0.25f + u * 8.5f, u * 2, WHITE);
        if (match.CanLeaveFullTime()) {
            Centered("A  REMATCH        B  MENU", sw * 0.5f, sh * 0.7f, (int)(u * 1.2f), Color{200, 230, 255, 255});
        }
    }
}
