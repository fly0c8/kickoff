#include <algorithm>
#include <cstdio>
#include <cmath>
#include "Match.h"
#include "rlgl.h"
#include "Util.h"

using namespace cfg;

namespace {

const Color kGrassA{58, 140, 60, 255};
const Color kGrassB{66, 152, 66, 255};
const Color kLine{245, 245, 245, 235};
constexpr float LW = 0.12f;   // line width in metres

void Line(float x0, float y0, float x1, float y1) { DrawLineEx(Vector2{x0, y0}, Vector2{x1, y1}, LW, kLine); }

void Arc(Vector2 c, float r, float a0, float a1)
{
    DrawRing(c, r - LW * 0.5f, r + LW * 0.5f, a0, a1, 48, kLine);
}

void TextCentered(const char* txt, float cx, float y, int size, Color c, bool shadow = true)
{
    int w = MeasureText(txt, size);
    if (shadow) DrawText(txt, (int)(cx - w / 2) + size / 12 + 1, (int)y + size / 12 + 1, size, Color{0, 0, 0, 160});
    DrawText(txt, (int)(cx - w / 2), (int)y, size, c);
}

} // namespace

// Arcade: players and the ball are drawn larger than life so they stay readable in the wide view.
float Match::SpriteScale() const { return 1.4f * sqrtf(VisibleHeight / 32.0f); }

void Match::Draw() const
{
    ClearBackground(Color{38, 40, 46, 255});
    BeginMode2D(cam);

    DrawCrowd();
    DrawPitch();
    DrawGoal(-1, false);
    DrawGoal(1, false);

    // shadows first so nobody's shadow lands on top of another player
    for (const Player& p : players) {
        Vector2 sp = Vector2Add(p.pos, Vector2{0.36f, 0.44f});
        DrawCircleV(sp, PlayerRadius * SpriteScale() * 0.95f, Color{0, 0, 0, 55});
    }
    Vector2 shadow = Vector2Add(ball.pos, Vector2Scale(Vector2{0.45f, 0.6f}, ball.z * 0.7f));
    DrawCircleV(shadow, BallRadius * SpriteScale() * 0.93f, Color{0, 0, 0, 70});

    // players sorted by depth (y), ball drawn in between at its height
    int order[NumPlayers];
    for (int i = 0; i < NumPlayers; ++i) order[i] = i;
    std::sort(order, order + NumPlayers, [&](int a, int b) { return players[a].pos.y < players[b].pos.y; });
    bool ballDrawn = false;
    for (int i : order) {
        if (!ballDrawn && ball.z < 1.2f && ball.pos.y < players[i].pos.y) {
            DrawBall();
            ballDrawn = true;
        }
        DrawPlayer(players[i]);
    }
    if (!ballDrawn) DrawBall();

    DrawGoal(-1, true);
    DrawGoal(1, true);
    EndMode2D();

    DrawOverlays();
    DrawHud();
    DrawMinimap();
}

void Match::DrawCrowd() const
{
    bool cheering = goalFlash > 0;
    // stands
    DrawRectangleRec(Rectangle{-HalfW - 18.0f, -HalfL - 18.0f, PitchWidth + 36.0f, PitchLength + 36.0f}, Color{52, 52, 60, 255});
    for (const CrowdDot& c : crowd) {
        float bob = cheering ? fabsf(sinf(elapsed * 14.0f + c.phase)) * 0.25f : sinf(elapsed * 2.0f + c.phase) * 0.03f;
        DrawRectangleRec(Rectangle{c.pos.x - 0.28f, c.pos.y - 0.28f - bob, 0.56f, 0.56f}, c.color);
    }
    // grass surround
    DrawRectangleRec(Rectangle{-HalfW - 7.0f, -HalfL - 7.0f, PitchWidth + 14.0f, PitchLength + 14.0f}, Color{50, 120, 52, 255});

    // advertising boards
    const Color boards[] = {{220, 40, 50, 255}, {250, 250, 250, 255}, {30, 60, 160, 255}, {250, 200, 30, 255}};
    const char* ads[] = {"KICKOFF", "ZEROC8", "AMIGA 500", "RAYLIB"};
    int k = 0;
    for (float x = -HalfW - 5.0f; x < HalfW + 5.0f; x += 13.0f, ++k) {
        for (int s = -1; s <= 1; s += 2) {
            if (fabsf(x + 6.5f) < GoalWidth) continue;   // leave room behind the goals
            float y = s * (HalfL + 5.2f) - 0.5f;
            Color bc = boards[k % 4];
            DrawRectangleRec(Rectangle{x, y, 12.5f, 1.0f}, bc);
            Color tc = (k % 4 == 1 || k % 4 == 3) ? Color{30, 30, 30, 255} : WHITE;
            const char* t = ads[(k + (s > 0 ? 2 : 0)) % 4];
            Vector2 sz = MeasureTextEx(GetFontDefault(), t, 0.8f, 0.08f);
            DrawTextEx(GetFontDefault(), t, Vector2{x + 6.25f - sz.x * 0.5f, y + 0.1f}, 0.8f, 0.08f, tc);
        }
    }
    for (float y = -HalfL - 5.0f; y < HalfL + 5.0f; y += 13.0f, ++k) {
        for (int s = -1; s <= 1; s += 2) {
            float x = s * (HalfW + 5.2f) - 0.5f;
            DrawRectangleRec(Rectangle{x, y, 1.0f, 12.5f}, boards[k % 4]);
        }
    }
}

void Match::DrawPitch() const
{
    // mowing stripes
    const int stripes = 18;
    float h = (PitchLength + 8.0f) / stripes;
    for (int i = 0; i < stripes; ++i) {
        DrawRectangleRec(Rectangle{-HalfW - 4.0f, -HalfL - 4.0f + i * h, PitchWidth + 8.0f, h + 0.01f}, (i % 2) ? kGrassA : kGrassB);
    }

    DrawRectangleLinesEx(Rectangle{-HalfW - LW * 0.5f, -HalfL - LW * 0.5f, PitchWidth + LW, PitchLength + LW}, LW, kLine);
    Line(-HalfW, 0, HalfW, 0);
    Arc(Vector2{0, 0}, CenterCircleR, 0, 360);
    DrawCircleV(Vector2{0, 0}, 0.25f, kLine);

    for (int s = -1; s <= 1; s += 2) {
        float gy = s * HalfL;
        float pa = gy - s * PenaltyAreaD;
        float ga = gy - s * GoalAreaD;
        Line(-PenaltyAreaW * 0.5f, gy, -PenaltyAreaW * 0.5f, pa);
        Line(PenaltyAreaW * 0.5f, gy, PenaltyAreaW * 0.5f, pa);
        Line(-PenaltyAreaW * 0.5f, pa, PenaltyAreaW * 0.5f, pa);
        Line(-GoalAreaW * 0.5f, gy, -GoalAreaW * 0.5f, ga);
        Line(GoalAreaW * 0.5f, gy, GoalAreaW * 0.5f, ga);
        Line(-GoalAreaW * 0.5f, ga, GoalAreaW * 0.5f, ga);
        Vector2 spot{0, gy - s * PenaltySpot};
        DrawCircleV(spot, 0.2f, kLine);
        float half = acosf((PenaltyAreaD - PenaltySpot) / CenterCircleR) * RAD2DEG;
        float mid = s < 0 ? 90.0f : 270.0f;
        Arc(spot, CenterCircleR, mid - half, mid + half);
    }
    Arc(Vector2{-HalfW, -HalfL}, 1.0f, 0, 90);
    Arc(Vector2{HalfW, -HalfL}, 1.0f, 90, 180);
    Arc(Vector2{HalfW, HalfL}, 1.0f, 180, 270);
    Arc(Vector2{-HalfW, HalfL}, 1.0f, 270, 360);
}

void Match::DrawGoal(float s, bool front) const
{
    float gy = s * HalfL;
    float hw = GoalWidth * 0.5f;
    float back = gy + s * GoalDepth;
    if (!front) {
        float y0 = fminf(gy, back);
        DrawRectangleRec(Rectangle{-hw, y0, GoalWidth, GoalDepth}, Color{255, 255, 255, 40});
        for (float x = -hw; x <= hw + 0.01f; x += 0.35f) DrawLineEx(Vector2{x, gy}, Vector2{x, back}, 0.03f, Color{255, 255, 255, 110});
        for (float d = 0; d <= GoalDepth + 0.01f; d += 0.35f) DrawLineEx(Vector2{-hw, gy + s * d}, Vector2{hw, gy + s * d}, 0.03f, Color{255, 255, 255, 110});
        DrawLineEx(Vector2{-hw, back}, Vector2{hw, back}, 0.08f, Color{220, 220, 220, 255});
        DrawLineEx(Vector2{-hw, gy}, Vector2{-hw, back}, 0.08f, Color{220, 220, 220, 255});
        DrawLineEx(Vector2{hw, gy}, Vector2{hw, back}, 0.08f, Color{220, 220, 220, 255});
    } else {
        // crossbar is above everyone's head, drawn last; slight offset sells the height
        Vector2 off{0.3f, 0.45f};
        DrawLineEx(Vector2Add(Vector2{-hw, gy}, Vector2Scale(off, 0.8f)), Vector2Add(Vector2{hw, gy}, Vector2Scale(off, 0.8f)), 0.12f, Color{0, 0, 0, 50});
        DrawLineEx(Vector2{-hw, gy}, Vector2{hw, gy}, 0.16f, WHITE);
        DrawCircleV(Vector2{-hw, gy}, 0.13f, WHITE);
        DrawCircleV(Vector2{hw, gy}, 0.13f, WHITE);
    }
}

void Match::DrawPlayer(const Player& p) const
{
    rlPushMatrix();
    rlTranslatef(p.pos.x, p.pos.y, 0);
    float jump = p.jumpTimer > 0 ? 1.0f + 0.25f * sinf(PI * Clamp(1.0f - p.jumpTimer / 0.4f, 0.0f, 1.0f)) : 1.0f;
    rlScalef(SpriteScale() * jump, SpriteScale() * jump, 1);
    rlTranslatef(-p.pos.x, -p.pos.y, 0);
    DrawPlayerSprite(p);
    rlPopMatrix();
}

void Match::DrawPlayerSprite(const Player& p) const
{
    const Team& T = teams[p.team];
    Color shirt = p.role == Role::GK ? T.gkShirt : T.shirt;
    Color shorts = T.shorts;
    Vector2 f = p.facing;
    Vector2 r = Perp(f);
    float ang = atan2f(f.y, f.x) * RAD2DEG;
    float speed = Len(p.vel);

    if (p.human >= 0) {
        Color hc = humans[p.human].color;
        DrawRing(p.pos, 0.62f, 0.76f, 0, 360, 32, Fade(hc, 0.9f));
    }

    bool lying = p.slideTimer > 0 || p.diveTimer > 0 || (p.stunTimer > 0.3f);
    if (lying) {
        // stretched out on the grass
        Vector2 feet = Vector2Add(p.pos, Vector2Scale(f, 0.55f));
        DrawCircleV(Vector2Add(feet, Vector2Scale(r, 0.15f)), 0.13f, BLACK);
        DrawCircleV(Vector2Subtract(feet, Vector2Scale(r, 0.15f)), 0.13f, BLACK);
        DrawRectanglePro(Rectangle{p.pos.x, p.pos.y, 0.75f, 0.42f}, Vector2{0.05f, 0.21f}, ang, T.socks);
        DrawRectanglePro(Rectangle{p.pos.x, p.pos.y, 0.4f, 0.5f}, Vector2{0.3f, 0.25f}, ang, shorts);
        DrawRectanglePro(Rectangle{p.pos.x, p.pos.y, 0.7f, 0.72f}, Vector2{0.95f, 0.36f}, ang, shirt);
        Vector2 head = Vector2Subtract(p.pos, Vector2Scale(f, 1.05f));
        DrawCircleV(head, 0.22f, p.hair);
        if (p.diveTimer > 0) {   // keeper arms stretched forward
            DrawCircleV(Vector2Add(p.pos, Vector2Add(Vector2Scale(f, 0.2f), Vector2Scale(r, 0.45f))), 0.12f, p.skin);
            DrawCircleV(Vector2Add(p.pos, Vector2Subtract(Vector2Scale(f, 0.2f), Vector2Scale(r, 0.45f))), 0.12f, p.skin);
        }
        return;
    }

    float swing = sinf(p.anim) * 0.34f * fminf(1.0f, speed / 3.0f);
    if (p.lunge > 0) swing = 0.55f;
    Vector2 foot1 = Vector2Add(p.pos, Vector2Add(Vector2Scale(r, 0.16f), Vector2Scale(f, swing)));
    Vector2 foot2 = Vector2Add(p.pos, Vector2Subtract(Vector2Scale(f, p.lunge > 0 ? 0.0f : -swing), Vector2Scale(r, 0.16f)));
    DrawCircleV(foot1, 0.14f, T.socks);
    DrawCircleV(foot2, 0.14f, T.socks);
    DrawCircleV(Vector2Add(foot1, Vector2Scale(f, 0.1f)), 0.09f, BLACK);
    DrawCircleV(Vector2Add(foot2, Vector2Scale(f, 0.1f)), 0.09f, BLACK);

    // arms swing opposite to legs
    Vector2 arm1 = Vector2Add(p.pos, Vector2Subtract(Vector2Scale(r, 0.46f), Vector2Scale(f, swing * 0.6f)));
    Vector2 arm2 = Vector2Add(p.pos, Vector2Add(Vector2Scale(r, -0.46f), Vector2Scale(f, swing * 0.6f)));
    if (ball.inHands && ball.owner == p.id) {
        arm1 = Vector2Add(p.pos, Vector2Add(Vector2Scale(r, 0.3f), Vector2Scale(f, 0.3f)));
        arm2 = Vector2Add(p.pos, Vector2Add(Vector2Scale(r, -0.3f), Vector2Scale(f, 0.3f)));
    }
    DrawCircleV(arm1, 0.11f, p.skin);
    DrawCircleV(arm2, 0.11f, p.skin);

    // torso + shoulders
    DrawRectanglePro(Rectangle{p.pos.x, p.pos.y, 0.4f, 0.78f}, Vector2{0.2f, 0.39f}, ang, shirt);
    DrawCircleV(Vector2Add(p.pos, Vector2Scale(r, 0.37f)), 0.19f, shirt);
    DrawCircleV(Vector2Subtract(p.pos, Vector2Scale(r, 0.37f)), 0.19f, shirt);
    // head
    DrawCircleV(Vector2Add(p.pos, Vector2Scale(f, 0.06f)), 0.23f, p.skin);
    DrawCircleV(Vector2Subtract(p.pos, Vector2Scale(f, 0.03f)), 0.2f, p.hair);
}

void Match::DrawBall() const
{
    if (unstoppable && ball.owner < 0) {
        // rocket trail
        Vector2 back = Vector2Scale(Norm(ball.vel), -1.0f);
        for (int i = 8; i >= 1; --i) {
            Vector2 p = Vector2Add(ball.pos, Vector2Scale(back, i * 0.4f));
            Color c = ColorLerp(Color{255, 245, 140, 255}, Color{255, 50, 10, 255}, i / 8.0f);
            c.a = (unsigned char)(255 - i * 22);
            DrawCircleV(p, BallRadius * (2.4f - i * 0.18f), c);
        }
    }
    float r = BallRadius * SpriteScale() * 0.96f * (1.0f + ball.z * 0.12f);
    Vector2 c = ball.pos;
    if (ball.z > 0.0f) c.y -= ball.z * 0.15f;   // tiny lift for the camera perspective
    DrawCircleV(c, r, WHITE);
    float a = ball.roll / BallRadius;
    for (int i = 0; i < 3; ++i) {
        float t = a + i * 2.094f;
        Vector2 o{cosf(t) * r * 0.5f, sinf(t * 0.7f) * r * 0.5f};
        DrawCircleV(Vector2Add(c, o), r * 0.26f, Color{30, 30, 30, 255});
    }
    DrawRing(c, r * 0.9f, r, 0, 360, 24, Color{0, 0, 0, 90});
}

void Match::DrawOverlays() const
{
    float sw = (float)GetScreenWidth();
    float sh = (float)GetScreenHeight();
    int u = (int)(sh / 720.0f * 20.0f);   // UI unit

    for (const Human& h : humans) {
        const Player& p = players[h.active];
        Vector2 s = GetWorldToScreen2D(p.pos, cam);
        float top = s.y - cam.zoom * 1.0f;
        // label + arrow
        DrawTriangle(Vector2{s.x - u * 0.4f, top - u * 0.7f}, Vector2{s.x, top - u * 0.1f}, Vector2{s.x + u * 0.4f, top - u * 0.7f}, h.color);
        TextCentered(h.label.c_str(), s.x, top - u * 1.8f, u, h.color);
        if (p.callTimer > 0 && ((int)(elapsed * 8) % 2 == 0)) TextCentered("!", s.x + u * 1.3f, top - u * 1.8f, (int)(u * 1.4f), WHITE);

        // where a cross will arrive (at head height)
        if ((h.chargeKind == 2 || h.chargeKind == 3) && ball.owner == p.id) {
            Vector2 mv = h.pad.move;
            Vector2 aim = Len(mv) > 0.3f ? Norm(mv) : p.facing;
            Vector2 tgt = h.chargeKind == 2 ? CrossTarget(p.id, aim, h.charge) : PassTarget(p.id, aim, h.charge);
            Vector2 spot = GetWorldToScreen2D(tgt, cam);
            float r = cam.zoom * 1.1f;
            Color mc{255, 230, 80, 230};
            DrawRing(spot, r - 2.0f, r, 0, 360, 32, mc);
            DrawLineEx(Vector2{spot.x - r * 0.6f, spot.y}, Vector2{spot.x + r * 0.6f, spot.y}, 2.0f, mc);
            DrawLineEx(Vector2{spot.x, spot.y - r * 0.6f}, Vector2{spot.x, spot.y + r * 0.6f}, 2.0f, mc);
        }
        // shot / lob power bar
        if (h.chargeKind != 0) {
            float w = u * 3.2f, bh = u * 0.45f;
            float x = s.x - w * 0.5f, y = s.y + cam.zoom * 0.9f;
            DrawRectangleRec(Rectangle{x - 2, y - 2, w + 4, bh + 4}, Color{0, 0, 0, 180});
            Color fc = ColorLerp(Color{80, 220, 80, 255}, Color{240, 60, 40, 255}, h.charge);
            DrawRectangleRec(Rectangle{x, y, w * h.charge, bh}, fc);
            TextCentered(h.chargeKind == 1 ? "SHOT" : (h.chargeKind == 2 ? "CROSS" : "PASS"), s.x, y + bh + 3, (int)(u * 0.7f), WHITE);
        }
        // set-piece hint when it's the human's turn
        if (IsLockedTaker(p.id) && restartTimer > 0.3f) {
            TextCentered("A PASS    B CROSS    Y SHOT", sw * 0.5f, sh * 0.82f, (int)(u * 1.1f), Color{255, 240, 120, 255});
        }
        // stamina, only when not full
        if (p.stamina < 0.99f) {
            float w = u * 2.4f, y = s.y + cam.zoom * 0.9f + (h.chargeKind ? u * 1.6f : 0.0f);
            DrawRectangleRec(Rectangle{s.x - w * 0.5f, y, w, 3}, Color{0, 0, 0, 140});
            DrawRectangleRec(Rectangle{s.x - w * 0.5f, y, w * p.stamina, 3}, Color{120, 200, 255, 220});
        }
    }

    if (toastTimer > 0 && state == MatchState::Restart) {
        TextCentered(toast.c_str(), sw * 0.5f, sh * 0.16f, (int)(u * 1.6f), Color{255, 240, 120, 255});
    }

    if (state == MatchState::Goal) {
        float t = 3.5f - stateTimer;
        float pulse = 1.0f + 0.15f * sinf(t * 10.0f) * expf(-t * 1.5f);
        int size = (int)(u * 5.0f * pulse * fminf(1.0f, t * 6.0f));
        Color c = ((int)(t * 6) % 2) ? Color{255, 230, 60, 255} : WHITE;
        TextCentered(lastGoalOwn ? "OWN GOAL!" : "GOAL!", sw * 0.5f, sh * 0.32f, size, c);
        std::string sub;
        if (lastScorer >= 0 && !lastGoalOwn) sub = std::string(players[lastScorer].name) + " SCORES FOR " + teams[lastGoalTeam].name;
        else if (lastScorer >= 0) sub = std::string(players[lastScorer].name) + " PUTS IT IN HIS OWN NET";
        else sub = teams[lastGoalTeam].name + " SCORE";
        TextCentered(sub.c_str(), sw * 0.5f, sh * 0.32f + size + u * 0.5f, (int)(u * 1.4f), WHITE);
    } else if (state == MatchState::HalfTime) {
        TextCentered("HALF TIME", sw * 0.5f, sh * 0.35f, u * 4, WHITE);
        TextCentered("switching ends...", sw * 0.5f, sh * 0.35f + u * 5, u, Color{220, 220, 220, 255});
    } else if (state == MatchState::KickOff && restartTimer < 1.0f) {
        TextCentered("KICK OFF", sw * 0.5f, sh * 0.16f, (int)(u * 1.6f), Color{255, 240, 120, 255});
    }
}

void Match::DrawHud() const
{
    float sh = (float)GetScreenHeight();
    int u = (int)(sh / 720.0f * 20.0f);
    int fs = (int)(u * 1.2f);

    char score[32];
    snprintf(score, sizeof(score), "%d - %d", teams[0].score, teams[1].score);
    int nameW0 = MeasureText(teams[0].name.c_str(), fs);
    int nameW1 = MeasureText(teams[1].name.c_str(), fs);
    int scoreW = MeasureText(score, (int)(fs * 1.3f));
    int pad = u / 2;
    int chip = fs;
    int w = pad * 8 + chip * 2 + nameW0 + nameW1 + scoreW + u * 4;
    int x = u, y = u;
    DrawRectangleRounded(Rectangle{(float)x, (float)y, (float)w, (float)(fs * 2)}, 0.3f, 6, Color{0, 0, 0, 170});

    int cx = x + pad * 2;
    int cy = y + fs / 2;
    DrawRectangle(cx, cy, chip, fs, teams[0].shirt);
    cx += chip + pad;
    DrawText(teams[0].name.c_str(), cx, cy, fs, WHITE);
    cx += nameW0 + pad * 2;
    DrawText(score, cx, cy - fs / 8, (int)(fs * 1.3f), Color{255, 230, 80, 255});
    cx += scoreW + pad * 2;
    DrawText(teams[1].name.c_str(), cx, cy, fs, WHITE);
    cx += nameW1 + pad;
    DrawRectangle(cx, cy, chip, fs, teams[1].shirt);

    // clock
    float frac = Clamp(clock / settings.halfSeconds, 0.0f, 1.0f);
    int minute = (half - 1) * 45 + (int)(frac * 45.0f);
    int second = (int)(fmodf(frac * 45.0f, 1.0f) * 60.0f);
    char tbuf[32];
    snprintf(tbuf, sizeof(tbuf), "%02d:%02d", minute, second);
    int tx = x + w + u / 2;
    DrawRectangleRounded(Rectangle{(float)tx, (float)y, (float)(MeasureText(tbuf, fs) + pad * 4), (float)(fs * 2)}, 0.3f, 6, Color{0, 0, 0, 170});
    DrawText(tbuf, tx + pad * 2, cy, fs, WHITE);

    // who am I?
    for (const Human& h : humans) {
        const Player& p = players[h.active];
        char buf[64];
        snprintf(buf, sizeof(buf), "%s  #%d %s - %s", h.label.c_str(), p.number, p.name, RoleName(p.role));
        DrawText(buf, x, y + fs * 2 + u / 2, (int)(u * 0.8f), h.color);
    }
}

void Match::DrawMinimap() const
{
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    float s = sh * 0.0021f;
    float w = PitchWidth * s, h = PitchLength * s;
    float x0 = sw - w - sh * 0.025f, y0 = sh - h - sh * 0.025f;
    auto map = [&](Vector2 p) { return Vector2{x0 + (p.x + HalfW) * s, y0 + (p.y + HalfL) * s}; };

    DrawRectangleRec(Rectangle{x0 - 3, y0 - 3, w + 6, h + 6}, Color{0, 0, 0, 150});
    DrawRectangleRec(Rectangle{x0, y0, w, h}, Color{40, 110, 45, 200});
    DrawRectangleLinesEx(Rectangle{x0, y0, w, h}, 1, Color{255, 255, 255, 140});
    DrawLineV(map(Vector2{-HalfW, 0}), map(Vector2{HalfW, 0}), Color{255, 255, 255, 140});
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        Vector2 a = map(Vector2{-PenaltyAreaW * 0.5f, sgn * HalfL});
        Vector2 b = map(Vector2{PenaltyAreaW * 0.5f, sgn * (HalfL - PenaltyAreaD)});
        DrawRectangleLinesEx(Rectangle{fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y)}, 1, Color{255, 255, 255, 110});
    }

    // camera view
    Vector2 tl = GetScreenToWorld2D(Vector2{0, 0}, cam);
    Vector2 br = GetScreenToWorld2D(Vector2{sw, sh}, cam);
    Vector2 a = map(tl), b = map(br);
    a.x = fmaxf(a.x, x0); a.y = fmaxf(a.y, y0);
    b.x = fminf(b.x, x0 + w); b.y = fminf(b.y, y0 + h);
    DrawRectangleLinesEx(Rectangle{a.x, a.y, b.x - a.x, b.y - a.y}, 1, Color{255, 255, 255, 60});

    float dot = fmaxf(2.0f, sh * 0.0032f);
    for (const Player& p : players) {
        Vector2 m = map(p.pos);
        Color c = p.role == Role::GK ? teams[p.team].gkShirt : teams[p.team].shirt;
        DrawCircleV(m, dot, c);
        if (p.human >= 0) DrawCircleLinesV(m, dot + 2, humans[p.human].color);
    }
    DrawCircleV(map(ball.pos), dot * 0.8f, WHITE);
}
