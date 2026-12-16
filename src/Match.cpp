#include "Match.h"
#include <algorithm>
#include <cmath>
#include "Audio.h"
#include "Util.h"

using namespace cfg;

// ---------------------------------------------------------------------------
// Static data
// ---------------------------------------------------------------------------

// 4-4-2. Own goal at +y, attacking towards -y. Left side of the screen = -x.
const FormationSlot kFormation[TeamSize] = {
    {Role::GK, {0.0f, 50.0f}, 1},
    {Role::LB, {-22.0f, 30.0f}, 3},
    {Role::CB, {-8.0f, 35.0f}, 4},
    {Role::CB, {8.0f, 35.0f}, 5},
    {Role::RB, {22.0f, 30.0f}, 2},
    {Role::LM, {-24.0f, 14.0f}, 11},
    {Role::CM, {-8.0f, 18.0f}, 6},
    {Role::CM, {8.0f, 18.0f}, 8},
    {Role::RM, {24.0f, 14.0f}, 7},
    {Role::ST, {-7.0f, 3.0f}, 10},
    {Role::ST, {7.0f, 3.0f}, 9},
};

// Slot order: GK, LB, CB, CB, RB, LM, CM, CM, RM, ST, ST
const char* const kTeamNames[2] = {"PORK PIE ROVERS", "REAL MEDIOCRE"};
const char* const kPlayerNames[2][TeamSize] = {
    {"JUSTIN CASE", "BARRY CADE", "WALLY BRICK", "IVOR TACKLE", "ROB BANKS", "WILL POWER",
     "PHIL SPACE", "RUSSELL SPROUT", "MILES AHEAD", "HUGO FIRST", "SEYMOUR GOALS"},
    {"DUSTY GLOVES", "AL MOST", "TERRY BULL", "MOE LAWN", "RUSTY KNEES", "SONNY DAY",
     "DOUG OUT", "BILL BOARD", "MO MENTUM", "IVAN OFFSYDE", "OWEN GOAL"},
};

const char* RoleName(Role r)
{
    switch (r) {
    case Role::GK: return "GOALKEEPER";
    case Role::LB: return "LEFT BACK";
    case Role::CB: return "CENTRE BACK";
    case Role::RB: return "RIGHT BACK";
    case Role::LM: return "LEFT WINGER";
    case Role::CM: return "CENTRE MIDFIELD";
    case Role::RM: return "RIGHT WINGER";
    case Role::ST: return "STRIKER";
    }
    return "";
}

const char* RoleShort(Role r)
{
    switch (r) {
    case Role::GK: return "GK";
    case Role::LB: return "LB";
    case Role::CB: return "CB";
    case Role::RB: return "RB";
    case Role::LM: return "LM";
    case Role::CM: return "CM";
    case Role::RM: return "RM";
    case Role::ST: return "ST";
    }
    return "";
}

const char* RoleBlurb(Role r)
{
    switch (r) {
    case Role::GK: return "Guard the net. Catches are automatic,\nX dives, A / B distribute the ball.";
    case Role::LB:
    case Role::RB: return "Full-back. Lock down the flank and\noverlap when your team attacks.";
    case Role::CB: return "Centre-back. Stop their strikers,\nwin the ball, start the attack.";
    case Role::LM:
    case Role::RM: return "Winger. Pace on the touchline -\nbeat your man and whip in crosses.";
    case Role::CM: return "Midfield engine. Link defence and\nattack, press hard, spray passes.";
    case Role::ST: return "Striker. Lurk up front, call for the\nball with A and finish the chances.";
    }
    return "";
}

namespace {

struct DiffParams {
    float think;      // seconds between decisions of the ball carrier
    float shotError;  // radians
    float tackle;     // tackle aggressiveness / success multiplier
    float gkSave;     // chance a keeper holds a hard shot
    float speed;      // AI team speed multiplier
};
const DiffParams kDiff[3] = {
    {0.42f, 0.10f, 0.6f, 0.40f, 0.92f},
    {0.26f, 0.065f, 1.0f, 0.58f, 1.00f},
    {0.15f, 0.035f, 1.5f, 0.72f, 1.05f},
};

const Color kSkins[] = {{241, 200, 160, 255}, {224, 172, 125, 255}, {176, 120, 80, 255}, {110, 70, 45, 255}};
const Color kHair[] = {{30, 22, 15, 255}, {90, 60, 30, 255}, {200, 160, 80, 255}, {15, 15, 15, 255}, {150, 60, 30, 255}};

constexpr float kStep = 1.0f / 120.0f;

} // namespace

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void Match::Init(const MatchSettings& s, const std::vector<Human>& hs)
{
    settings = s;
    humans = hs;

    teams[0] = Team{kTeamNames[0], {245, 120, 165, 255}, {250, 250, 250, 255}, {245, 120, 165, 255}, {40, 40, 40, 255}, 0, -1};
    teams[1] = Team{kTeamNames[1], {40, 95, 210, 255}, {20, 30, 70, 255}, {250, 250, 250, 255}, {230, 205, 40, 255}, 0, 1};

    bool teamHasHuman[2] = {false, false};
    for (const Human& h : humans) teamHasHuman[h.team] = true;

    const DiffParams& d = kDiff[settings.difficulty];
    for (int i = 0; i < NumPlayers; ++i) {
        Player& p = players[i];
        p = Player{};
        p.id = i;
        p.team = i / TeamSize;
        p.slot = i % TeamSize;
        p.role = kFormation[p.slot].role;
        p.number = kFormation[p.slot].number;
        p.name = kPlayerNames[p.team][p.slot];
        p.speedMul = Frand(0.96f, 1.04f) * (teamHasHuman[p.team] ? 1.0f : d.speed);
        p.skin = kSkins[rand() % 4];
        p.hair = kHair[rand() % 5];
    }

    for (int hi = 0; hi < (int)humans.size(); ++hi) {
        Human& h = humans[hi];
        int slot = h.fixedSlot >= 0 ? h.fixedSlot : 10;
        h.active = h.team * TeamSize + slot;
        players[h.active].human = hi;
    }

    // Crowd in the stands around the pitch
    crowd.clear();
    const Color shirtA = teams[0].shirt, shirtB = teams[1].shirt;
    for (float y = -HalfL - 16.0f; y <= HalfL + 16.0f; y += 0.75f) {
        for (float x = -HalfW - 16.0f; x <= HalfW + 16.0f; x += 0.75f) {
            bool inside = fabsf(x) < HalfW + 7.0f && fabsf(y) < HalfL + 7.0f;
            if (inside) continue;
            CrowdDot c;
            c.pos = Vector2{x + Frand(-0.15f, 0.15f), y + Frand(-0.15f, 0.15f)};
            int r = rand() % 10;
            Color base = r < 3 ? (y < 0 ? shirtB : shirtA) : (r < 4 ? Color{230, 230, 230, 255} : kSkins[rand() % 4]);
            if (r >= 4) base = Color{(unsigned char)(base.r * 0.6f), (unsigned char)(base.g * 0.55f), (unsigned char)(base.b * 0.6f), 255};
            c.color = base;
            c.phase = Frand(0, 6.28f);
            crowd.push_back(c);
        }
    }

    half = 1;
    clock = 0;
    firstKickoffTeam = rand() % 2;
    camPos = Vector2{0, 0};
    accumulator = 0;
    sfx::SetCrowd(true);
    sfx::Anthem(1.5f);   // the home end greets the teams with the thunderclap
    SetupKickOff(firstKickoffTeam);
}

Vector2 Match::OwnGoal(int team) const { return Vector2{0, -teams[team].dir * HalfL}; }
Vector2 Match::OppGoal(int team) const { return Vector2{0, teams[team].dir * HalfL}; }
Vector2 Match::ToWorld(int team, Vector2 n) const { return Vector2Scale(n, (float)-teams[team].dir); }

bool Match::InOwnBox(int team, Vector2 pt) const
{
    float gy = OwnGoal(team).y;
    return fabsf(pt.x) < PenaltyAreaW * 0.5f && pt.y * Sgn(gy) > HalfL - PenaltyAreaD && fabsf(pt.y) < HalfL + 1.0f;
}

bool Match::IsLockedTaker(int id) const
{
    return (state == MatchState::KickOff || state == MatchState::Restart) && id == restartTaker && ball.owner == id;
}

void Match::SetupKickOff(int team)
{
    state = MatchState::KickOff;
    restartType = RestartType::KickOff;
    restartTeam = team;
    restartTimer = 0;
    restartSpot = Vector2{0, 0};
    intendedReceiver = -1;
    ball.Reset(Vector2{0, 0});

    for (Player& p : players) {
        Vector2 b = kFormation[p.slot].base;
        if (p.team != team) b.y = fmaxf(b.y, fabsf(b.x) < 12.0f ? 11.0f : 2.0f);
        else b.y = fmaxf(b.y, 2.0f);
        p.pos = ToWorld(p.team, b);
        p.vel = p.desired = Vector2{0, 0};
        p.facing = Vector2{0, (float)teams[p.team].dir};
        p.kickCooldown = p.stunTimer = p.slideTimer = p.diveTimer = p.tackleCooldown = p.callTimer = 0;
    }

    // Who kicks off? A human centre player if there is one, otherwise the number 9.
    int taker = team * TeamSize + 10;
    for (const Human& h : humans) {
        if (h.team == team && h.fixedSlot >= 6) taker = team * TeamSize + h.fixedSlot;
        else if (h.team == team && h.AutoSwitch()) taker = team * TeamSize + 10;
    }
    int partner = team * TeamSize + (taker % TeamSize == 9 ? 10 : 9);
    players[taker].pos = ToWorld(team, Vector2{0.0f, 0.8f});
    players[partner].pos = ToWorld(team, Vector2{-4.0f, 0.6f});
    ball.owner = taker;
    restartTaker = taker;

    for (int hi = 0; hi < (int)humans.size(); ++hi) {
        if (humans[hi].AutoSwitch()) SetActive(hi, humans[hi].team == team ? taker : humans[hi].team * TeamSize + 10);
    }
    sfx::Whistle(1);
}

void Match::StartRestart(RestartType type, int team, Vector2 spot)
{
    unstoppable = false;
    state = MatchState::Restart;
    restartType = type;
    restartTeam = team;
    restartSpot = spot;
    restartTimer = 0;
    intendedReceiver = -1;
    ball.Reset(spot);
    ball.inHands = (type == RestartType::ThrowIn);

    int taker = -1;
    if (type == RestartType::GoalKick) {
        taker = team * TeamSize;
    } else {
        float best = 1e9f;
        for (int i = team * TeamSize + 1; i < (team + 1) * TeamSize; ++i) {
            float d = Dist(players[i].pos, spot) - (players[i].human >= 0 ? 8.0f : 0.0f);
            if (d < best) { best = d; taker = i; }
        }
    }

    Vector2 inward{0, 0};
    if (type == RestartType::ThrowIn) inward = Vector2{-Sgn(spot.x), 0};
    else if (type == RestartType::Corner) inward = Norm(Vector2{-spot.x, -Sgn(spot.y) * 11.0f});
    else inward = Vector2{0, (float)teams[team].dir};

    Player& t = players[taker];
    t.pos = Vector2Subtract(spot, Vector2Scale(inward, 0.75f));
    t.vel = t.desired = Vector2{0, 0};
    t.facing = inward;
    t.stunTimer = t.slideTimer = t.diveTimer = 0;
    ball.owner = taker;
    ball.lastTouch = taker;
    restartTaker = taker;

    for (int hi = 0; hi < (int)humans.size(); ++hi) {
        if (humans[hi].AutoSwitch() && humans[hi].team == team) SetActive(hi, taker);
    }

    stats.restarts[(int)type]++;
    toast = type == RestartType::ThrowIn ? "THROW-IN" : (type == RestartType::Corner ? "CORNER" : "GOAL KICK");
    toastTimer = 1.4f;
    sfx::Whistle(1);
}

void Match::OnGoal(int scoringTeam)
{
    unstoppable = false;
    teams[scoringTeam].score++;
    lastGoalTeam = scoringTeam;
    lastScorer = ball.lastTouch;
    lastGoalOwn = ball.lastTouchTeam >= 0 && ball.lastTouchTeam != scoringTeam;
    state = MatchState::Goal;
    stateTimer = 3.5f;
    goalFlash = 3.5f;
    ball.inNet = true;
    ball.owner = -1;
    ball.inHands = false;
    intendedReceiver = -1;
    for (Human& h : humans) h.chargeKind = 0, h.aftertouch = 0;
    if (scoringTeam == HomeTeam()) {
        sfx::Goal();
        sfx::Anthem(4.0f);   // the roar turns into the thunderclap
    }
    else sfx::AwayGoal();
    dangerMem = 0;
    reactCooldown = 4.0f;
    sfx::Whistle(1);
}

void Match::EndHalf()
{
    ball.owner = -1;
    if (half == 1) {
        state = MatchState::HalfTime;
        stateTimer = 3.5f;
        sfx::Whistle(2, true);
    } else {
        state = MatchState::FullTime;
        stateTimer = 1.5f;
        sfx::Whistle(3, true);
        int home = HomeTeam();
        if (teams[home].score > teams[1 - home].score) sfx::Anthem(2.0f);   // victory thunderclap
    }
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------

void Match::Update(float frameDt)
{
    for (Human& h : humans) LatchPad(h.pad, h.device.Read());

    accumulator += fminf(frameDt, 0.1f);
    bool consumed = false;
    while (accumulator >= kStep) {
        Step(kStep);
        accumulator -= kStep;
        if (!consumed) {
            for (Human& h : humans) ClearEdges(h.pad);
            consumed = true;
        }
    }

    elapsed += frameDt;
    toastTimer -= frameDt;
    goalFlash -= frameDt;
    UpdateCamera(frameDt);
    UpdateCrowd(frameDt);
}

void Match::Step(float realDt)
{
    float dt = realDt * GameSpeed;
    stateTimer -= realDt;

    switch (state) {
    case MatchState::FullTime:
        return;
    case MatchState::HalfTime:
        if (stateTimer <= 0) {
            half = 2;
            clock = 0;
            teams[0].dir = -teams[0].dir;
            teams[1].dir = -teams[1].dir;
            SetupKickOff(1 - firstKickoffTeam);
        }
        return;
    case MatchState::Goal:
        UpdateAI(dt);
        MovePlayers(dt);
        UpdateBall(dt);
        if (stateTimer <= 0) {
            if (clock >= settings.halfSeconds) EndHalf();
            else SetupKickOff(1 - lastGoalTeam);
        }
        return;
    default:
        break;
    }

    if (state == MatchState::KickOff || state == MatchState::Restart) restartTimer += realDt;

    UpdateHumans(dt);
    UpdateAI(dt);
    MovePlayers(dt);
    UpdateBall(dt);
    for (int hi = 0; hi < (int)humans.size(); ++hi)
        if (humans[hi].AutoSwitch()) ClassicSwitch(hi, false);
    if (ball.owner >= 0 && state == MatchState::Live) stats.possession[players[ball.owner].team] += realDt;
    if (receiverTimer > 0) receiverTimer -= dt;
    else intendedReceiver = -1;
    strikeGrace -= dt;
    if (unstoppable) {
        unstoppableTimer -= dt;
        if (unstoppableTimer <= 0 || ball.owner >= 0 || Len(ball.vel) < 6.0f) unstoppable = false;
    }

    if (state == MatchState::Live || state == MatchState::Restart) {
        clock += realDt;
        if (clock >= settings.halfSeconds) EndHalf();
    }
}

void Match::UpdateCamera(float dt)
{
    Vector2 focus = ball.owner >= 0 ? ball.pos : Vector2Add(ball.pos, Vector2Scale(ball.vel, 0.25f));
    camPos = Vector2Lerp(camPos, focus, fminf(1.0f, 6.0f * dt));

    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    cam.zoom = sh / VisibleHeight;
    cam.offset = Vector2{sw * 0.5f, sh * 0.5f};
    cam.rotation = 0;
    float hw = sw / cam.zoom * 0.5f, hh = sh / cam.zoom * 0.5f;
    float mx = HalfW + 8.0f, my = HalfL + 8.0f;
    Vector2 c = camPos;
    c.x = hw >= mx ? 0.0f : Clamp(c.x, -mx + hw, mx - hw);
    c.y = hh >= my ? 0.0f : Clamp(c.y, -my + hh, my - hh);
    cam.target = c;
}

// ---------------------------------------------------------------------------
// Crowd: the home fans react to what happens
// ---------------------------------------------------------------------------

void Match::CrowdReact(int favourTeam)
{
    // favourTeam = the team that just "got away with it" (e.g. the keeper's team after a save)
    if (reactCooldown > 0) return;
    reactCooldown = 2.5f;
    lastShotTimer = 0;
    if (favourTeam == HomeTeam()) {
        sfx::Relief();
        dangerMem = 0;
    } else {
        sfx::Groan();
    }
}

void Match::UpdateCrowd(float dt)
{
    reactCooldown -= dt;
    lastShotTimer -= dt;
    if (state != MatchState::Live && state != MatchState::Restart && state != MatchState::KickOff) {
        sfx::SetCrowdMood(0, 0);
        return;
    }
    int home = HomeTeam();
    int ownerTeam = ball.owner >= 0 ? players[ball.owner].team : -1;
    float dOpp = Dist(ball.pos, OppGoal(home));
    float dOwn = Dist(ball.pos, OwnGoal(home));

    // attack: home team getting close to the opponent's goal
    float attack = Clamp((48.0f - dOpp) / 36.0f, 0.0f, 1.0f);
    if (ownerTeam == 1 - home) attack *= 0.3f;
    if (state == MatchState::Restart && restartType == RestartType::Corner && restartTeam == home) attack = 0.9f;
    // danger: the away team closing in on our goal
    float danger = Clamp((42.0f - dOwn) / 30.0f, 0.0f, 1.0f);
    if (ownerTeam == home) danger *= 0.3f;
    sfx::SetCrowdMood(attack, danger);

    // Relief: a dangerous attack on our goal has been stopped.
    dangerMem = fmaxf(dangerMem - dt * 0.35f, danger);
    if (dangerMem > 0.6f && state == MatchState::Live) {
        bool cleared = (ownerTeam == home && dOwn > 14.0f) || dOwn > 38.0f;
        if (cleared) CrowdReact(home);
    }
}

// ---------------------------------------------------------------------------
// Humans
// ---------------------------------------------------------------------------

void Match::SetActive(int hi, int id)
{
    Human& h = humans[hi];
    if (h.active == id) return;
    if (players[id].human >= 0 && players[id].human != hi) return;
    if (h.active >= 0) players[h.active].human = -1;
    players[id].human = hi;
    h.active = id;
    h.chargeKind = 0;
}

void Match::ClassicSwitch(int hi, bool /*switchPressed*/)
{
    // Kick Off rule: the yellow circle is ALWAYS on the team-mate who has the ball,
    // otherwise on the team-mate nearest the ball (goalkeeper included).
    Human& h = humans[hi];
    if (ball.owner >= 0 && players[ball.owner].team == h.team) {
        SetActive(hi, ball.owner);
        return;
    }
    int best = -1;
    float bestD = 1e9f;
    for (int i = h.team * TeamSize; i < (h.team + 1) * TeamSize; ++i) {
        if (players[i].human >= 0 && players[i].human != hi) continue;
        float d = Dist(players[i].pos, ball.pos);
        if (d < bestD) { bestD = d; best = i; }
    }
    if (best >= 0) SetActive(hi, best);
}

void Match::UpdateHumans(float dt)
{
    for (int hi = 0; hi < (int)humans.size(); ++hi) {
        Human& h = humans[hi];
        h.switchCooldown -= dt;
        if (h.AutoSwitch()) ClassicSwitch(hi, h.pad.rb.pressed);

        Player& p = players[h.active];
        const PadState& pad = h.pad;
        Vector2 mv = pad.move;
        float mag = Len(mv);
        bool locked = IsLockedTaker(p.id);
        bool hasBall = ball.owner == p.id;

        // movement
        p.wantSprint = false;
        if (p.slideTimer <= 0 && p.diveTimer <= 0) {
            if (locked) {
                p.desired = Vector2{0, 0};
                if (mag > 0.3f) p.facing = TurnTowards(p.facing, Vector2Scale(mv, 1.0f / mag), 12.0f * dt);
            } else {
                bool sprint = pad.sprint && p.stamina > 0.05f;
                float spd = (sprint ? SprintSpeed : PlayerSpeed) * p.speedMul * (hasBall ? DribbleSpeedFactor : 1.0f);
                p.desired = Vector2Scale(mv, spd);
                p.wantSprint = sprint && mag > 0.2f;
                if (mag > 0.2f) p.facing = TurnTowards(p.facing, Vector2Scale(mv, 1.0f / mag), (hasBall ? 14.0f : 20.0f) * dt);
            }
        }

        Vector2 aim = mag > 0.3f ? Vector2Scale(mv, 1.0f / mag) : p.facing;
        bool canAct = !locked || restartTimer > 0.3f;

        if (hasBall) {
            {
                // A = ground pass, B = cross, Y = sharp shot. Hold for more distance / power.
                if (pad.a.pressed && h.chargeKind == 0) { h.chargeKind = 3; h.charge = 0; }
                if (pad.y.pressed && h.chargeKind == 0) { h.chargeKind = 1; h.charge = 0; }
                if (pad.b.pressed && h.chargeKind == 0) { h.chargeKind = 2; h.charge = 0; }
                if (h.chargeKind != 0) {
                    h.charge = fminf(1.0f, h.charge + dt / (h.chargeKind == 3 ? 0.7f : 0.8f));
                    const ButtonState& btn = h.chargeKind == 1 ? pad.y : (h.chargeKind == 2 ? pad.b : pad.a);
                    bool release = btn.released || !btn.down || h.charge >= 1.0f;
                    if (release && canAct) {
                        bool throwIn = locked && restartType == RestartType::ThrowIn;
                        if (h.chargeKind == 3) {
                            DoGroundPass(p.id, aim, h.charge);
                        } else {
                            if (h.chargeKind == 1 && !throwIn) DoShoot(p.id, aim, h.charge, true);
                            else DoCross(p.id, aim, h.charge);
                            h.aftertouch = 0.5f;
                            h.aftertouchPlayer = p.id;
                        }
                        h.chargeKind = 0;
                    }
                }
            }
        } else {
            h.chargeKind = 0;
            if (PlayOn()) {
                if (pad.a.pressed) {
                    bool mateHasBall = ball.owner >= 0 && players[ball.owner].team == p.team;
                    if (mateHasBall) p.callTimer = 1.5f;
                }
                // X = attack: dash at the ball (carrier) and steal it
                if (pad.x.pressed) {
                    bool oppHasBall = ball.owner >= 0 && players[ball.owner].team != p.team;
                    if (p.role == Role::GK && !oppHasBall) StartDive(p.id, aim);
                    else StartAttack(p.id);
                }
            }
        }

        // aftertouch: bend / lift the ball right after the kick, Kick Off style
        // (keeps working even though control has already jumped to another player)
        if (h.aftertouch > 0) {
            h.aftertouch -= dt;
            if (ball.owner < 0 && ball.lastTouch == h.aftertouchPlayer) ApplyAftertouch(mv, dt);
            else h.aftertouch = 0;
        }
    }
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------

void Match::Kick(int id, Vector2 vel, float vz, float cooldown)
{
    Player& p = players[id];
    unstoppable = false;
    lastShotAerial = false;
    strikeGrace = 0;
    ball.owner = -1;
    if (ball.inHands) ball.z = fmaxf(ball.z, 1.0f);
    ball.inHands = false;
    ball.vel = vel;
    ball.vz = vz;
    if (vz > 0 && ball.z <= 0) ball.z = 0.02f;
    ball.lastTouch = id;
    ball.lastTouchTeam = p.team;
    p.kickCooldown = cooldown;
    p.callTimer = 0;
    intendedReceiver = -1;
    sfx::Kick(fminf(1.0f, Len(vel) / 30.0f));
    if (state == MatchState::KickOff || state == MatchState::Restart) {
        state = MatchState::Live;
        restartTaker = -1;
    }
}

int Match::FindTeammateInCone(int id, Vector2 dir, float maxAngleDeg, float minD, float maxD) const
{
    const Player& p = players[id];
    float maxA = maxAngleDeg * DEG2RAD;
    int best = -1;
    float bestScore = 1e9f;
    for (int i = p.team * TeamSize; i < (p.team + 1) * TeamSize; ++i) {
        if (i == id) continue;
        Vector2 v = Vector2Subtract(players[i].pos, p.pos);
        float d = Len(v);
        if (d < minD || d > maxD) continue;
        float a = AngleBetween(v, dir);
        if (a > maxA) continue;
        float score = a / maxA + d / maxD * 0.6f;
        if (score < bestScore) { bestScore = score; best = i; }
    }
    return best;
}

static Vector2 ClampToPitch(Vector2 v, float margin)
{
    return Vector2{Clamp(v.x, -HalfW + margin, HalfW - margin), Clamp(v.y, -HalfL + margin, HalfL - margin)};
}

void Match::DoPass(int id, Vector2 dir, int forcedTarget)
{
    int target = forcedTarget >= 0 ? forcedTarget : FindTeammateInCone(id, dir, 50.0f, 4.0f, 45.0f);
    bool throwIn = IsLockedTaker(id) && restartType == RestartType::ThrowIn;
    Vector2 v;
    float travel = 1.0f;
    if (target >= 0) {
        const Player& q = players[target];
        float d0 = Dist(ball.pos, q.pos);
        Vector2 lead = ClampToPitch(Vector2Add(q.pos, Vector2Scale(q.vel, d0 / 16.0f * 0.8f)), 1.0f);
        float d = Dist(ball.pos, lead);
        float speed = Clamp(sqrtf(7.0f * 7.0f + 2.0f * GroundFriction * d), 8.0f, 27.0f);
        if (throwIn) speed = fminf(speed, 16.0f);
        v = Vector2Scale(Norm(Vector2Subtract(lead, ball.pos), dir), speed);
        travel = d / speed;
    } else {
        v = Vector2Scale(dir, throwIn ? 12.0f : 15.0f);
    }
    Kick(id, v, 0.0f, 0.3f);
    stats.passes[players[id].team]++;
    if (target >= 0) {
        intendedReceiver = target;
        receiverTimer = travel * 1.6f + 0.6f;
    }
}

// Human A: distance from how long the button was held: a tap is a short 6 m pass,
// a full bar a hard 42 m ball along the ground. It arrives at the target still rolling.
static float PassDistance(float power) { return 6.0f + 36.0f * power; }

Vector2 Match::PassTarget(int id, Vector2 dir, float power) const
{
    float d = PassDistance(power);
    if (IsLockedTaker(id) && restartType == RestartType::ThrowIn) d = fminf(d, 18.0f);
    return ClampToPitch(Vector2Add(ball.pos, Vector2Scale(dir, d)), 0.5f);
}

void Match::DoGroundPass(int id, Vector2 dir, float power)
{
    const Player& p = players[id];
    Vector2 spot = PassTarget(id, dir, power);
    float dist = Dist(ball.pos, spot);

    // a team-mate getting to that spot gets it played into his path
    int target = -1;
    float best = 6.0f;
    float tArrive = dist / 16.0f;
    for (int i = p.team * TeamSize; i < (p.team + 1) * TeamSize; ++i) {
        if (i == id) continue;
        Vector2 future = Vector2Add(players[i].pos, Vector2Scale(players[i].vel, tArrive));
        float d = Dist(future, spot);
        if (d < best) { best = d; target = i; }
    }
    if (target >= 0) {
        Vector2 future = ClampToPitch(Vector2Add(players[target].pos, Vector2Scale(players[target].vel, tArrive)), 1.0f);
        spot = Vector2Lerp(spot, future, 0.7f);
        dist = Dist(ball.pos, spot);
    }
    float speed = Clamp(sqrtf(5.0f * 5.0f + 2.0f * GroundFriction * dist), 7.0f, 28.0f);
    if (IsLockedTaker(id) && restartType == RestartType::ThrowIn) speed = fminf(speed, 16.0f);
    Kick(id, Vector2Scale(Norm(Vector2Subtract(spot, ball.pos), dir), speed), 0.0f, 0.3f);
    stats.passes[p.team]++;
    if (target >= 0) {
        intendedReceiver = target;
        receiverTimer = dist / speed * 1.6f + 0.6f;
    }
}

void Match::DoShoot(int id, Vector2 dir, float power, bool assist)
{
    const Player& p = players[id];
    Vector2 G = OppGoal(p.team);
    Vector2 toG = Vector2Subtract(G, ball.pos);
    if (assist && Len(toG) < 40.0f && AngleBetween(dir, toG) < 32.0f * DEG2RAD && fabsf(dir.y) > 0.05f) {
        // Where would this shot cross the goal line? Pull it gently inside the posts.
        float t = (G.y - ball.pos.y) / dir.y;
        float x = Clamp(ball.pos.x + dir.x * t, -GoalWidth * 0.5f + 0.35f, GoalWidth * 0.5f - 0.35f);
        Vector2 aimed = Norm(Vector2Subtract(Vector2{x, G.y}, ball.pos));
        dir = Norm(Vector2Lerp(dir, aimed, 0.7f), dir);
    }
    stats.shots[p.team]++;
    lastShotTeam = p.team;
    lastShotTimer = 3.0f;
    // a sharp, driven shot: fast and low even on a quick tap
    float speed = 25.0f + 11.0f * power;
    float vz = 0.3f + 2.8f * power * power + Frand(0.0f, 0.4f);

    // Full power, between the posts and not straight at the keeper = guaranteed goal.
    bool sure = false;
    if (p.human >= 0 && power >= 0.95f && dir.y * (G.y - ball.pos.y) > 0.0f) {
        float t = (G.y - ball.pos.y) / dir.y;
        Vector2 cross{ball.pos.x + dir.x * t, G.y};
        bool onTarget = fabsf(cross.x) < GoalWidth * 0.5f - 0.4f;   // clear of the posts
        // distance from the keeper to the ball's path
        const Player& gk = players[(1 - p.team) * TeamSize];
        Vector2 seg = Vector2Subtract(cross, ball.pos);
        float u = Clamp(Dot(Vector2Subtract(gk.pos, ball.pos), seg) / fmaxf(Dot(seg, seg), 1e-4f), 0.0f, 1.0f);
        float gkDist = Dist(gk.pos, Vector2Add(ball.pos, Vector2Scale(seg, u)));
        sure = onTarget && gkDist > 1.1f;
        if (sure) vz = fminf(vz, 3.0f);   // keep it under the bar
    }
    Kick(id, Vector2Scale(dir, speed), vz, 0.35f);
    unstoppable = sure;
    unstoppableTimer = sure ? 3.0f : 0.0f;
}

void Match::DoLob(int id, Vector2 dir, float power, int forcedTarget)
{
    int target = forcedTarget >= 0 ? forcedTarget : FindTeammateInCone(id, dir, 35.0f, 8.0f, 60.0f);
    float d;
    Vector2 aim = dir;
    if (target >= 0) {
        const Player& q = players[target];
        Vector2 lead = ClampToPitch(Vector2Add(q.pos, Vector2Scale(q.vel, 1.1f)), 1.0f);
        d = Dist(ball.pos, lead);
        aim = Norm(Vector2Subtract(lead, ball.pos), dir);
    } else {
        d = 10.0f + 35.0f * power;
    }
    if (IsLockedTaker(id) && restartType == RestartType::ThrowIn) d = fminf(d, 22.0f);
    float vz = Clamp(5.5f + d * 0.13f, 6.0f, 13.0f);
    float t = 2.0f * vz / Gravity;
    float hs = d / t * (1.0f + AirDrag * t * 0.5f);
    Kick(id, Vector2Scale(aim, hs), vz, 0.4f);
    if (target >= 0) {
        intendedReceiver = target;
        receiverTimer = t + 1.0f;
    }
}

// Head-height flight: the ball comes down through ~1.7 m exactly at the target distance.
static void CrossFlight(float d, float& vz, float& hs, float& tHead)
{
    vz = Clamp(6.0f + d * 0.15f, 7.0f, 13.0f);   // a proper arc: ~2.6 m apex at 15 m, ~4 m at 30 m, ~6 m at 45 m
    const float head = 1.7f;
    tHead = (vz + sqrtf(fmaxf(0.0f, vz * vz - 2.0f * Gravity * head))) / Gravity;
    hs = d / tHead * (1.0f + AirDrag * tHead * 0.5f);
}

static float CrossDistance(float power) { return 8.0f + 42.0f * power; }

Vector2 Match::CrossTarget(int id, Vector2 dir, float power) const
{
    (void)id;
    float d = CrossDistance(power);
    if (IsLockedTaker(id) && restartType == RestartType::ThrowIn) d = fminf(d, 22.0f);
    return Vector2Add(ball.pos, Vector2Scale(dir, d));
}

void Match::DoCross(int id, Vector2 dir, float power)
{
    const Player& p = players[id];
    Vector2 spot = CrossTarget(id, dir, power);

    // A team-mate arriving near the spot gets it played onto his head (small correction only).
    int target = -1;
    float best = 7.0f;
    for (int i = p.team * TeamSize + 1; i < (p.team + 1) * TeamSize; ++i) {
        if (i == id) continue;
        float tArrive = Dist(ball.pos, spot) / 20.0f;
        Vector2 future = Vector2Add(players[i].pos, Vector2Scale(players[i].vel, tArrive));
        float d = Dist(future, spot);
        if (d < best) { best = d; target = i; }
    }
    if (target >= 0) {
        float tArrive = Dist(ball.pos, spot) / 20.0f;
        Vector2 future = ClampToPitch(Vector2Add(players[target].pos, Vector2Scale(players[target].vel, tArrive)), 1.0f);
        spot = Vector2Lerp(spot, future, 0.6f);
    }
    Vector2 v = Vector2Subtract(spot, ball.pos);
    float d = fmaxf(4.0f, Len(v));
    Vector2 aim = Norm(v, dir);
    float vz, hs, tHead;
    CrossFlight(d, vz, hs, tHead);
    Kick(id, Vector2Scale(aim, hs), vz, 0.4f);
    stats.passes[p.team]++;
    if (target >= 0) {
        intendedReceiver = target;
        receiverTimer = tHead + 1.0f;
    }
}

void Match::StartSlide(int id)
{
    Player& p = players[id];
    if (p.tackleCooldown > 0 || p.slideTimer > 0 || p.stunTimer > 0) return;
    if (ball.owner == id) return;
    p.slideTimer = 0.45f;
    p.vel = Vector2Scale(p.facing, 11.5f * p.speedMul);
    p.tackleCooldown = 1.2f;
}

void Match::StartDive(int id, Vector2 dir)
{
    Player& p = players[id];
    if (p.tackleCooldown > 0 || p.diveTimer > 0 || p.stunTimer > 0) return;
    p.facing = Norm(dir, p.facing);
    p.diveTimer = 0.5f;
    p.vel = Vector2Scale(p.facing, 9.5f);
    p.tackleCooldown = 1.0f;
}

void Match::StandingTackle(int id)
{
    Player& p = players[id];
    if (p.tackleCooldown > 0 || p.stunTimer > 0 || !PlayOn()) return;
    p.tackleCooldown = 0.6f;
    p.lunge = 0.25f;
    if (ball.owner < 0 || ball.inHands) return;
    Player& o = players[ball.owner];
    if (o.team == p.team || Dist(p.pos, ball.pos) > 1.6f) return;

    float chance = p.human >= 0 ? 0.65f : Clamp(0.35f * kDiff[settings.difficulty].tackle, 0.1f, 0.85f);
    if (Frand(0, 1) < chance) {
        o.stunTimer = 0.4f;
        o.kickCooldown = 0.5f;
        ball.owner = -1;
        ball.vel = Vector2Add(Vector2Scale(p.facing, 3.0f), Vector2Scale(o.vel, 0.3f));
        ball.lastTouch = p.id;
        ball.lastTouchTeam = p.team;
        p.kickCooldown = 0;
        stats.tackles[p.team]++;
        sfx::Kick(0.25f);
    } else {
        p.stunTimer = 0.3f;
    }
}

void Match::StartAttack(int id)
{
    Player& p = players[id];
    if (!PlayOn() || p.tackleCooldown > 0 || p.stunTimer > 0 || p.attackTimer > 0 || ball.owner == id) return;
    p.facing = Norm(Vector2Subtract(ball.pos, p.pos), p.facing);
    p.attackTimer = 0.35f;
    p.attackResolved = false;
    p.tackleCooldown = 0.55f;
    TrySteal(p);   // already on top of him? take it right away
}

void Match::TrySteal(Player& p)
{
    if (p.attackResolved || !PlayOn() || ball.inHands) return;
    if (Dist(p.pos, ball.pos) > 1.35f) return;
    if (ball.owner < 0) return;   // loose ball: normal pick-up takes care of it
    Player& o = players[ball.owner];
    if (o.team == p.team) return;

    p.attackResolved = true;
    p.attackTimer = 0;
    float chance = p.human >= 0 ? 0.8f : Clamp(0.4f * kDiff[settings.difficulty].tackle, 0.1f, 0.85f);
    if (Frand(0, 1) < chance) {
        o.stunTimer = 0.5f;
        o.kickCooldown = 0.6f;
        ball.owner = p.id;   // the ball is yours
        ball.inHands = false;
        ball.lastTouch = p.id;
        ball.lastTouchTeam = p.team;
        intendedReceiver = -1;
        p.kickCooldown = 0;
        p.aiThink = Frand(0.2f, 0.4f);
        stats.tackles[p.team]++;
        sfx::Kick(0.3f);
    } else {
        p.stunTimer = 0.35f;   // missed, stumble
    }
}

void Match::SlideContact(Player& p)
{
    if (unstoppable) return;
    if (!PlayOn() || ball.inHands || ball.z > 0.8f) return;
    if (Dist(p.pos, ball.pos) > 1.15f) return;
    if (ball.owner >= 0) {
        Player& o = players[ball.owner];
        if (o.team == p.team) return;
        o.stunTimer = 0.9f;
        o.kickCooldown = 0.6f;
    }
    ball.owner = -1;
    ball.vel = Vector2Add(Vector2Scale(p.vel, 0.85f), Vector2{Frand(-1.5f, 1.5f), Frand(-1.5f, 1.5f)});
    ball.lastTouch = p.id;
    ball.lastTouchTeam = p.team;
    p.kickCooldown = 0.25f;
    intendedReceiver = -1;
    sfx::Kick(0.4f);
}

void Match::ApplyAftertouch(Vector2 stick, float dt)
{
    float s = Len(ball.vel);
    if (s < 3.0f || Len(stick) < 0.2f) return;
    Vector2 d = Vector2Scale(ball.vel, 1.0f / s);
    Vector2 side = Perp(d);
    float lat = Dot(stick, side);
    float fwd = Dot(stick, d);
    ball.vel = Vector2Add(ball.vel, Vector2Scale(side, lat * 16.0f * dt));   // bend
    if (ball.z > 0.05f) ball.vz += -fwd * 9.0f * dt;                        // pull back = lift, push = dip
}

// ---------------------------------------------------------------------------
// Movement & ball
// ---------------------------------------------------------------------------

void Match::MovePlayers(float dt)
{
    for (Player& p : players) {
        p.kickCooldown -= dt;
        p.stunTimer -= dt;
        p.tackleCooldown -= dt;
        p.callTimer -= dt;
        p.lunge -= dt;
        p.jumpTimer -= dt;

        float sp;
        if (p.attackTimer > 0) {
            // homing dash at the ball
            p.attackTimer -= dt;
            p.facing = TurnTowards(p.facing, Norm(Vector2Subtract(ball.pos, p.pos), p.facing), 14.0f * dt);
            p.vel = Vector2Scale(p.facing, 11.5f * p.speedMul);
            p.pos = Vector2Add(p.pos, Vector2Scale(p.vel, dt));
            p.lunge = 0.1f;
            TrySteal(p);
        } else if (p.slideTimer > 0) {
            p.slideTimer -= dt;
            p.pos = Vector2Add(p.pos, Vector2Scale(p.vel, dt));
            p.vel = Vector2Scale(p.vel, 1.0f - 2.2f * dt);
            SlideContact(p);
            if (p.slideTimer <= 0) p.stunTimer = 0.45f;
        } else if (p.diveTimer > 0) {
            p.diveTimer -= dt;
            p.pos = Vector2Add(p.pos, Vector2Scale(p.vel, dt));
            p.vel = Vector2Scale(p.vel, 1.0f - 3.0f * dt);
            if (p.diveTimer <= 0) p.stunTimer = 0.35f;
        } else {
            Vector2 desired = p.stunTimer > 0 ? Vector2{0, 0} : p.desired;
            Vector2 dv = Vector2Subtract(desired, p.vel);
            float m = Len(dv), maxDv = PlayerAccel * dt;
            if (m > maxDv) dv = Vector2Scale(dv, maxDv / m);
            p.vel = Vector2Add(p.vel, dv);
            p.pos = Vector2Add(p.pos, Vector2Scale(p.vel, dt));
            sp = Len(p.vel);
            if (sp > 0.6f && p.human < 0 && ball.owner != p.id)
                p.facing = TurnTowards(p.facing, Vector2Scale(p.vel, 1.0f / sp), 10.0f * dt);
        }

        sp = Len(p.vel);
        if (p.wantSprint && sp > PlayerSpeed * 0.9f) p.stamina = fmaxf(0.0f, p.stamina - dt * 0.16f);
        else p.stamina = fminf(1.0f, p.stamina + dt * 0.09f);
        p.anim += sp * dt * 2.4f;
        p.pos.x = Clamp(p.pos.x, -HalfW - 3.0f, HalfW + 3.0f);
        p.pos.y = Clamp(p.pos.y, -HalfL - 3.0f, HalfL + 3.0f);
    }

    // simple body collisions
    const float minD = PlayerRadius * 1.8f;
    for (int i = 0; i < NumPlayers; ++i) {
        for (int j = i + 1; j < NumPlayers; ++j) {
            Vector2 d = Vector2Subtract(players[j].pos, players[i].pos);
            float l = Len(d);
            if (l < minD && l > 1e-4f) {
                Vector2 push = Vector2Scale(d, (minD - l) * 0.5f / l);
                players[i].pos = Vector2Subtract(players[i].pos, push);
                players[j].pos = Vector2Add(players[j].pos, push);
            }
        }
    }
}

void Match::UpdateBall(float dt)
{
    Vector2 prev = ball.pos;

    if (ball.owner >= 0) {
        Player& o = players[ball.owner];
        if (IsLockedTaker(o.id)) {
            ball.pos = restartSpot;
            ball.z = ball.inHands ? 1.6f : 0.0f;
        } else if (ball.inHands) {
            ball.pos = Vector2Add(o.pos, Vector2Scale(o.facing, 0.45f));
            ball.z = 1.0f;
        } else {
            float sp = Len(o.vel);
            Vector2 target = Vector2Add(o.pos, Vector2Scale(o.facing, 0.62f + 0.035f * sp));
            ball.pos = Vector2Lerp(ball.pos, target, fminf(1.0f, 22.0f * dt));
            ball.z = 0;
            ball.roll += sp * dt;
        }
        ball.vel = o.vel;
        ball.vz = 0;
        if (o.stunTimer > 0 && !ball.inHands) ball.owner = -1;
    } else {
        float impact = ball.Update(dt);
        if (impact > 2.0f) sfx::Bounce(fminf(1.0f, impact / 12.0f));
    }

    handsTimer = (ball.owner >= 0 && ball.inHands) ? handsTimer + dt : 0.0f;

    if (state == MatchState::Goal) {
        ConstrainNet();
        return;
    }
    if (!PlayOn()) return;

    if (ball.owner < 0) CheckPostsAndBar(prev);
    if (CheckGoal(prev)) return;
    if (CheckOut()) return;
    if (ball.owner < 0) TryPickup();
}

void Match::CheckPostsAndBar(Vector2 prev)
{
    for (int s = -1; s <= 1; s += 2) {
        for (int k = -1; k <= 1; k += 2) {
            Vector2 post{k * GoalWidth * 0.5f, s * HalfL};
            Vector2 d = Vector2Subtract(ball.pos, post);
            float l = Len(d);
            if (ball.z < GoalHeight && l < BallRadius + 0.12f && l > 1e-4f) {
                Vector2 n = Vector2Scale(d, 1.0f / l);
                float vn = Dot(ball.vel, n);
                if (vn < 0) {
                    ball.vel = Vector2Scale(Vector2Subtract(ball.vel, Vector2Scale(n, 1.7f * vn)), 0.8f);
                    ball.pos = Vector2Add(post, Vector2Scale(n, BallRadius + 0.12f));
                    sfx::Post();
                    CrowdReact(1 - ball.lastTouchTeam);
                }
            }
        }
        // crossbar
        bool crossing = prev.y * s <= HalfL && ball.pos.y * s > HalfL;
        if (crossing && fabsf(ball.pos.x) < GoalWidth * 0.5f && ball.z > GoalHeight - 0.15f && ball.z < GoalHeight + 0.25f) {
            ball.vel.y = -ball.vel.y * 0.5f;
            ball.pos.y = prev.y;
            ball.vz = fabsf(ball.vz) * 0.5f + 1.0f;
            sfx::Post();
            CrowdReact(1 - ball.lastTouchTeam);
        }
    }
}

bool Match::CheckGoal(Vector2 prev)
{
    for (int s = -1; s <= 1; s += 2) {
        float line = s * HalfL;
        if (prev.y * s <= HalfL && ball.pos.y * s > HalfL) {
            float t = (line - prev.y) / (ball.pos.y - prev.y);
            float x = prev.x + (ball.pos.x - prev.x) * t;
            if (fabsf(x) < GoalWidth * 0.5f - BallRadius * 0.5f && ball.z < GoalHeight) {
                int scorer = teams[0].dir == s ? 0 : 1;
                OnGoal(scorer);
                return true;
            }
        }
    }
    return false;
}

void Match::ConstrainNet()
{
    if (!ball.inNet || fabsf(ball.pos.y) < HalfL) return;
    float s = Sgn(ball.pos.y);
    float back = HalfL + GoalDepth - BallRadius;
    if (fabsf(ball.pos.y) > back) {
        ball.pos.y = s * back;
        ball.vel.y *= -0.15f;
        ball.vel.x *= 0.5f;
    }
    float side = GoalWidth * 0.5f - BallRadius;
    if (fabsf(ball.pos.x) > side) {
        ball.pos.x = Sgn(ball.pos.x) * side;
        ball.vel.x *= -0.2f;
    }
    if (ball.z > GoalHeight - BallRadius) {
        ball.z = GoalHeight - BallRadius;
        ball.vz = fminf(ball.vz, 0.0f);
    }
}

bool Match::CheckOut()
{
    int lastTeam = ball.lastTouchTeam < 0 ? 0 : ball.lastTouchTeam;
    if (fabsf(ball.pos.x) > HalfW + BallRadius) {
        Vector2 spot{Sgn(ball.pos.x) * HalfW, Clamp(ball.pos.y, -HalfL + 1.0f, HalfL - 1.0f)};
        StartRestart(RestartType::ThrowIn, 1 - lastTeam, spot);
        return true;
    }
    if (fabsf(ball.pos.y) > HalfL + BallRadius) {
        if (lastShotTimer > 0) CrowdReact(1 - lastShotTeam);   // shot went wide
        float s = Sgn(ball.pos.y);
        int defTeam = (float)teams[0].dir == -s ? 0 : 1;
        if (lastTeam == defTeam) {
            Vector2 spot{Sgn(ball.pos.x) * (HalfW - 0.5f), s * (HalfL - 0.5f)};
            StartRestart(RestartType::Corner, 1 - defTeam, spot);
        } else {
            Vector2 spot{Sgn(ball.pos.x) * 5.0f, s * (HalfL - GoalAreaD)};
            StartRestart(RestartType::GoalKick, defTeam, spot);
        }
        return true;
    }
    return false;
}

void Match::TryPickup()
{
    if (unstoppable) return;
    int best = -1;
    float bestD = 1e9f;
    bool bestHeader = false, bestGK = false;
    for (Player& p : players) {
        if (p.kickCooldown > 0 || p.stunTimer > 0 || p.slideTimer > 0) continue;
        float d = Dist(p.pos, ball.pos);
        bool gk = p.role == Role::GK && InOwnBox(p.team, ball.pos);
        if (strikeGrace > 0 && !gk) continue;
        float reach = gk ? (p.diveTimer > 0 ? 2.1f : 1.3f) : ControlRadius;
        bool header = false;   // here: "meets the ball in the air"
        bool airborne = ball.z > 0.25f;
        if (gk) {
            if (ball.z > 2.7f) continue;
        } else if (p.diveTimer > 0) {
            continue;
        } else if (airborne) {
            if (ball.z > 2.5f) continue;
            if (ball.vz > 1.0f && ball.z > 1.0f) continue;   // still climbing: nobody gets up to it
            // the player the ball is meant for has timed his jump; everyone else is guessing
            reach = p.id == intendedReceiver ? 1.4f : (p.team == ball.lastTouchTeam ? 1.1f : 0.95f);
            if (p.id == intendedReceiver) d -= 0.5f;          // wins a duel when he's there
            header = true;
        }
        if (d < reach && d < bestD) {
            best = p.id;
            bestD = d;
            bestHeader = header;
            bestGK = gk;
        }
    }
    if (best < 0) return;

    Player& p = players[best];
    int prevTeam = ball.lastTouchTeam;
    int prevTouch = ball.lastTouch;
    ball.lastTouch = best;
    ball.lastTouchTeam = p.team;

    if (bestGK) {
        float sp = Len(ball.vel);
        bool shot = (sp > 17.0f || (lastShotTimer > 0 && lastShotTeam != p.team)) && prevTeam != p.team;
        float save = p.human >= 0 ? 0.85f : kDiff[settings.difficulty].gkSave;
        if (p.diveTimer <= 0) save += 0.15f;
        if (lastShotAerial && p.human < 0) save *= 0.55f;   // headers and volleys are hard to read
        if (!shot || Frand(0, 1) < save) {
            ball.owner = best;
            ball.inHands = true;
            ball.vel = Vector2{0, 0};
            p.aiThink = 1.0f;
            intendedReceiver = -1;
            if (shot) {
                stats.saves[p.team]++;
                CrowdReact(p.team);
            }
            sfx::Catch();
        } else if (Frand(0, 1) < (lastShotAerial ? 0.7f : 0.35f)) {
            // beaten: the ball is past him before he gets a hand to it
            p.kickCooldown = 0.6f;
            ball.lastTouch = prevTouch;
            ball.lastTouchTeam = prevTeam;
        } else {
            ball.vel = Vector2{ball.vel.x * 0.3f + Frand(-7.0f, 7.0f), -ball.vel.y * 0.35f};
            ball.vz = 3.0f;
            ball.z = fmaxf(ball.z, 0.1f);
            p.kickCooldown = 0.5f;
            stats.saves[p.team]++;
            CrowdReact(p.team);
            sfx::Kick(0.5f);
        }
        return;
    }

    if (bestHeader) {
        AerialTouch(p, prevTeam, ball.z >= 1.0f);
        return;
    }

    float rel = Dist(ball.vel, p.vel);
    if (rel < 19.0f || p.id == intendedReceiver) {
        ball.owner = best;
        ball.inHands = false;
        intendedReceiver = -1;
        p.aiThink = Frand(0.2f, 0.4f);   // take a touch before deciding
    } else {
        ball.vel = Vector2Add(Vector2Scale(ball.vel, 0.3f), Vector2Scale(p.facing, 3.0f));
        p.kickCooldown = 0.25f;
        sfx::Kick(0.3f);
    }
}

// A player meets a ball in the air. What he does depends on where he is and how high it is:
//   near the opponent's goal: header (high ball) or volley (waist height) at goal
//   near his own goal and the ball came from them: head / hook it clear
//   elsewhere: a high ball is headed on, a lower one is chested down and controlled
void Match::AerialTouch(Player& p, int prevTeam, bool high)
{
    Vector2 G = OppGoal(p.team);
    Vector2 stick{0, 0};
    if (p.human >= 0) stick = humans[p.human].pad.move;
    bool stickAway = Len(stick) > 0.3f && AngleBetween(stick, Vector2Subtract(G, p.pos)) > 1.6f;   // pushing away from goal

    bool finishing = Dist(p.pos, G) < 24.0f && fabsf(p.pos.x) < 20.0f && !stickAway;
    bool defending = Dist(p.pos, OwnGoal(p.team)) < 26.0f && prevTeam != p.team;

    if (finishing) {
        FinishAtGoal(p, high);
        return;
    }
    if (defending && (high || p.human < 0)) {
        // clear it: away from goal and towards the touchline
        Vector2 away = Norm(Vector2Subtract(p.pos, OwnGoal(p.team)), Vector2{0, (float)teams[p.team].dir});
        away = Norm(Vector2Add(away, Vector2{Sgn(p.pos.x) * 0.6f, 0}), away);
        if (Len(stick) > 0.3f) away = Norm(stick);
        Kick(p.id, Vector2Scale(away, high ? 15.0f : 20.0f), high ? 5.0f : 7.0f, 0.35f);
        if (high) p.jumpTimer = 0.35f;
        else p.lunge = 0.3f;
        return;
    }
    if (high && ball.z > 1.8f) {
        // header on to the stick direction or a team-mate ahead
        Vector2 dir = Len(stick) > 0.3f ? Norm(stick) : p.facing;
        if (p.human < 0) dir = Norm(Vector2Lerp(p.facing, Norm(Vector2Subtract(G, p.pos)), 0.5f), p.facing);
        Kick(p.id, Vector2Scale(dir, 12.0f), 2.5f, 0.35f);
        p.jumpTimer = 0.35f;
        return;
    }
    // chest / thigh control
    ball.owner = p.id;
    ball.inHands = false;
    ball.z = 0;
    ball.vz = 0;
    intendedReceiver = -1;
    p.aiThink = Frand(0.15f, 0.3f);
    sfx::Kick(0.15f);
}

void Match::FinishAtGoal(Player& p, bool header)
{
    Vector2 G = OppGoal(p.team);
    const Player& keeper = players[(1 - p.team) * TeamSize];
    float side = keeper.pos.x > G.x ? -1.0f : 1.0f;    // corner away from the keeper
    if (p.human < 0 && Frand(0, 1) < 0.25f) side = -side;
    Vector2 target{side * (GoalWidth * 0.5f - 0.5f), G.y};
    Vector2 dir = Norm(Vector2Subtract(target, ball.pos));
    if (p.human >= 0) {
        // the stick picks the corner, roughly
        Vector2 mv = humans[p.human].pad.move;
        if (Len(mv) > 0.3f && fabsf(mv.x) > 0.3f) {
            target.x = Sgn(mv.x) * (GoalWidth * 0.5f - 0.5f);
            dir = Norm(Vector2Subtract(target, ball.pos));
        }
    }
    float err = p.human >= 0 ? 0.04f : kDiff[settings.difficulty].shotError * 1.3f;
    dir = Vector2Rotate(dir, Frand(-1.0f, 1.0f) * err);

    stats.shots[p.team]++;
    lastShotTeam = p.team;
    lastShotTimer = 3.0f;
    p.facing = dir;
    if (header) stats.headers[p.team]++;
    else stats.volleys[p.team]++;
    lastShotAerial = true;
    // aim to cross the goal line between knee and chest height (headers like to bounce down first)
    float speed = header ? 16.0f + Frand(0.0f, 3.0f) : 25.0f + Frand(0.0f, 6.0f);
    float distToLine = fabsf((G.y - ball.pos.y) / (fabsf(dir.y) > 0.1f ? dir.y : 0.1f));
    float t = distToLine / speed;
    float wantZ = header ? Frand(0.2f, 1.6f) : Frand(0.3f, 1.8f);
    if (p.human < 0 && Frand(0, 1) < 0.15f) wantZ = Frand(2.4f, 3.2f);   // AI sometimes skies it
    float z0 = fmaxf(ball.z, 0.3f);
    float vz = (wantZ - z0 + 0.5f * Gravity * t * t) / fmaxf(t, 0.05f);
    if (header && wantZ < 0.8f) vz = -(z0 / fmaxf(t * 0.5f, 0.05f));    // bounce it into the ground halfway
    Kick(p.id, Vector2Scale(dir, speed), vz, 0.35f);
    if (header) p.jumpTimer = 0.4f;
    else p.lunge = 0.35f;
    lastShotAerial = true;    // Kick() cleared it
    strikeGrace = 0.25f;
}

// ---------------------------------------------------------------------------
// AI
// ---------------------------------------------------------------------------

float Match::BallZAt(float t) const
{
    if (ball.owner >= 0 || (ball.z <= 0.3f && ball.vz <= 0.5f)) return 0.0f;
    float land = (ball.vz + sqrtf(ball.vz * ball.vz + 2.0f * Gravity * ball.z)) / Gravity;
    if (t >= land) return 0.0f;
    return ball.z + ball.vz * t - 0.5f * Gravity * t * t;
}

Vector2 Match::BallPosAt(float t) const
{
    if (ball.owner >= 0) return Vector2Add(ball.pos, Vector2Scale(players[ball.owner].vel, t));
    Vector2 p = ball.pos, v = ball.vel;
    if (ball.z > 0.3f || ball.vz > 0.5f) {
        float land = (ball.vz + sqrtf(ball.vz * ball.vz + 2.0f * Gravity * ball.z)) / Gravity;
        if (t <= land) return Vector2Add(p, Vector2Scale(v, t));
        p = Vector2Add(p, Vector2Scale(v, land));
        v = Vector2Scale(v, 0.8f);
        t -= land;
    }
    float s = Len(v);
    if (s < 0.01f) return p;
    float tt = fminf(t, s / GroundFriction);
    float d = s * tt - 0.5f * GroundFriction * tt * tt;
    return Vector2Add(p, Vector2Scale(v, d / s));
}

float Match::InterceptTime(const Player& p, Vector2* point) const
{
    float sp = SprintSpeed * p.speedMul * 0.95f;
    for (float t = 0; t <= 3.0f; t += 0.1f) {
        if (BallZAt(t) > 2.3f) continue;   // flying over everyone's head
        Vector2 bp = BallPosAt(t);
        if (Dist(p.pos, bp) - 0.7f <= sp * t) {
            if (point) *point = bp;
            return t;
        }
    }
    Vector2 bp = BallPosAt(3.0f);
    if (point) *point = bp;
    return 3.0f + Dist(p.pos, bp) / sp;
}

float Match::NearestOpponentDist(int team, Vector2 pt) const
{
    float best = 1e9f;
    int o = 1 - team;
    for (int i = o * TeamSize; i < (o + 1) * TeamSize; ++i) best = fminf(best, Dist(players[i].pos, pt));
    return best;
}

bool Match::LaneBlocked(Vector2 a, Vector2 b, int team) const
{
    Vector2 ab = Vector2Subtract(b, a);
    float len2 = Dot(ab, ab);
    if (len2 < 1e-4f) return false;
    int o = 1 - team;
    for (int i = o * TeamSize; i < (o + 1) * TeamSize; ++i) {
        Vector2 ap = Vector2Subtract(players[i].pos, a);
        float t = Dot(ap, ab) / len2;
        if (t < 0.05f || t > 1.0f) continue;
        Vector2 closest = Vector2Add(a, Vector2Scale(ab, t));
        if (Dist(closest, players[i].pos) < 1.6f + t * 1.5f) return true;
    }
    return false;
}

int Match::BestPass(const Player& p, float& bestScore, bool& lob, float maxD) const
{
    int best = -1;
    bestScore = -1e9f;
    lob = false;
    const float dir = (float)teams[p.team].dir;
    for (int i = p.team * TeamSize; i < (p.team + 1) * TeamSize; ++i) {
        if (i == p.id) continue;
        const Player& q = players[i];
        float d = Dist(p.pos, q.pos);
        if (d < 6.0f || d > maxD) continue;
        float progress = (q.pos.y - p.pos.y) * dir;
        float open = fminf(10.0f, NearestOpponentDist(p.team, q.pos));
        float s = progress * (progress > 0 ? 0.6f : 1.0f) + open * 0.9f - (d > 28.0f ? (d - 28.0f) * 0.35f : 0.0f);
        if (q.role == Role::GK) s -= 15.0f;
        if (q.human >= 0) s += 3.0f + (q.callTimer > 0 ? 20.0f : 0.0f);
        bool useLob = false;
        if (LaneBlocked(p.pos, q.pos, p.team)) {
            if (d > 14.0f && open > 4.5f) { useLob = true; s -= 3.0f; }
            else s -= 14.0f;
        }
        if (s > bestScore) {
            bestScore = s;
            best = i;
            lob = useLob;
        }
    }
    return best;
}

float Match::SpaceAhead(const Player& p, Vector2 fwd) const
{
    float best = 12.0f;
    int o = 1 - p.team;
    for (int i = o * TeamSize; i < (o + 1) * TeamSize; ++i) {
        Vector2 d = Vector2Subtract(players[i].pos, p.pos);
        float l = Len(d);
        if (l < best && Dot(d, fwd) > l * 0.6f) best = l;
    }
    return best;
}

Vector2 Match::DribbleDir(const Player& p) const
{
    Vector2 G = OppGoal(p.team);
    Vector2 aim{Clamp(p.pos.x * 0.5f, -12.0f, 12.0f), G.y};
    Vector2 dir = Norm(Vector2Subtract(aim, p.pos), Vector2{0, (float)teams[p.team].dir});
    Vector2 avoid{0, 0};
    int o = 1 - p.team;
    for (int i = o * TeamSize; i < (o + 1) * TeamSize; ++i) {
        Vector2 d = Vector2Subtract(players[i].pos, p.pos);
        float l = Len(d);
        if (l > 7.0f || l < 0.01f) continue;
        if (Dot(Vector2Scale(d, 1.0f / l), dir) < -0.2f) continue;
        Vector2 side = Perp(dir);
        float sign = Dot(d, side) > 0 ? -1.0f : 1.0f;
        avoid = Vector2Add(avoid, Vector2Scale(side, sign * (7.0f - l) / 7.0f * 1.6f));
    }
    if (p.pos.x > HalfW - 4.0f) avoid.x -= 1.0f;
    if (p.pos.x < -HalfW + 4.0f) avoid.x += 1.0f;
    return Norm(Vector2Add(dir, avoid), dir);
}

// When the team attacks down a wing, the box gets filled like a real team would:
// strikers attack near and far post (timed with the winger reaching the byline),
// the far-side winger arrives at the back post, one centre midfielder waits at the edge of the box.
bool Match::AttackingRun(const Player& p, int ownerTeam, Vector2& target) const
{
    (void)ownerTeam;
    if (!PlayOn() || wingTimer[p.team] <= 0) return false;
    float s = (float)-teams[p.team].dir;
    float side = wingSide[p.team];
    float late = wingLate[p.team];
    float goal = -HalfL;
    Vector2 n;
    bool nearSide = Sgn(kFormation[p.slot].base.x) == side;
    switch (p.role) {
    case Role::ST:
        if (nearSide) n = {side * Lerp(8.0f, 3.5f, late), goal + Lerp(20.0f, 7.0f, late)};   // near post
        else n = {-side * Lerp(4.0f, 2.5f, late), goal + Lerp(22.0f, 10.5f, late)};          // far post / penalty spot
        break;
    case Role::LM:
    case Role::RM:
        if (nearSide) return false;   // that's (probably) the man on the ball's side: normal behaviour
        n = {-side * Lerp(18.0f, 9.0f, late), goal + Lerp(24.0f, 12.0f, late)};              // back post
        break;
    case Role::CM:
        if (nearSide) n = {side * 4.0f, goal + Lerp(26.0f, 19.0f, late)};                     // edge of the box
        else return false;
        break;
    default:
        return false;
    }
    // small personal drift so runs don't look robotic
    n.x += sinf(elapsed * 0.9f + p.id) * 0.8f;
    target = Vector2Scale(n, s);
    return true;
}

Vector2 Match::AnchorPos(const Player& p, int ownerTeam) const
{
    float s = (float)-teams[p.team].dir;
    Vector2 bn = Vector2Scale(ball.pos, s);   // ball in this team's normalised coords
    Vector2 base = kFormation[p.slot].base;
    bool attacking = ownerTeam == p.team;
    bool defending = ownerTeam == 1 - p.team;

    float y = base.y * 0.75f + bn.y * 0.42f + (attacking ? -7.0f : (defending ? 3.0f : 0.0f));
    float x = base.x * 0.9f + bn.x * 0.25f;
    switch (p.role) {
    case Role::ST:
        if (attacking) y -= 4.0f;
        y = fminf(y, 18.0f);
        x += sinf(elapsed * 0.4f + p.id) * 3.0f;
        break;
    case Role::LB:
    case Role::RB:
        if (attacking) y -= 4.0f;
        break;
    case Role::LM:
    case Role::RM:
        if (attacking) x = base.x * 1.1f;
        break;
    default:
        break;
    }
    y += sinf(elapsed * 0.7f + p.id * 1.7f) * 1.2f;
    x = Clamp(x, -HalfW + 2.0f, HalfW - 2.0f);
    y = Clamp(y, -HalfL + 4.0f, HalfL - 3.0f);
    Vector2 w = Vector2Scale(Vector2{x, y}, s);

    // during set pieces the opposition keeps its distance
    if (state != MatchState::Live && p.team != restartTeam) {
        Vector2 d = Vector2Subtract(w, ball.pos);
        float l = Len(d);
        if (l < 9.5f) w = Vector2Add(ball.pos, Vector2Scale(Norm(d, Vector2{0, -s}), 9.5f));
    }
    return w;
}

void Match::MoveTo(Player& p, Vector2 target, bool sprint)
{
    Vector2 d = Vector2Subtract(target, p.pos);
    float dist = Len(d);
    if (dist < 0.3f) {
        p.desired = Vector2{0, 0};
        p.facing = TurnTowards(p.facing, Norm(Vector2Subtract(ball.pos, p.pos), p.facing), 0.1f);
        return;
    }
    bool run = sprint && dist > 4.0f;
    float spd = (run ? SprintSpeed : PlayerSpeed) * p.speedMul;
    p.desired = Vector2Scale(d, spd * fminf(1.0f, dist / 2.5f) / dist);
    p.wantSprint = run;
}

int Match::PickChaser(int team, int ownerTeam)
{
    if (ownerTeam == team || !PlayOn()) return -1;
    if (intendedReceiver >= 0 && players[intendedReceiver].team == team)
        return players[intendedReceiver].human >= 0 ? -1 : intendedReceiver;

    float bestT = 1e9f, humanT = 1e9f;
    int best = -1;
    for (int i = team * TeamSize + 1; i < (team + 1) * TeamSize; ++i) {
        float t = InterceptTime(players[i], nullptr);
        if (players[i].human >= 0) humanT = fminf(humanT, t);
        else if (t < bestT) { bestT = t; best = i; }
    }
    if (humanT < bestT - 0.35f && humanT < 1.0f) return -1;   // let the human have it
    return best;
}

int Match::PickCover(int team, int chaser)
{
    int best = -1;
    float bestD = 1e9f;
    for (int i = team * TeamSize + 1; i < (team + 1) * TeamSize; ++i) {
        if (i == chaser || players[i].human >= 0) continue;
        float d = Dist(players[i].pos, ball.pos);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void Match::UpdateAI(float dt)
{
    int ownerTeam = ball.owner >= 0 ? players[ball.owner].team : -1;

    // Is a team attacking down a wing? (remembered for a moment while a cross is in the air)
    for (int t = 0; t < 2; ++t) {
        Vector2 bn = Vector2Scale(ball.pos, (float)-teams[t].dir);   // normalised: attacking towards -y
        if (ownerTeam == t && fabsf(bn.x) > 13.0f && bn.y < 8.0f) {
            wingSide[t] = Sgn(bn.x);
            wingLate[t] = Clamp((-bn.y - 8.0f) / 30.0f, 0.0f, 1.0f);   // 0 near halfway, 1 at the byline
            wingTimer[t] = 2.5f;
        } else if (ownerTeam == -1 && ball.lastTouchTeam == t) {
            wingTimer[t] -= dt;
        } else {
            wingTimer[t] = 0;
        }
    }
    int chaser[2], cover[2];
    for (int t = 0; t < 2; ++t) {
        chaser[t] = PickChaser(t, ownerTeam);
        cover[t] = (PlayOn() && ownerTeam == 1 - t) ? PickCover(t, chaser[t]) : -1;
    }

    for (Player& p : players) {
        // a human who just stands there with a dead ball or the ball in the keeper's hands gets help after a while
        bool humanStalling = p.human >= 0 && ((IsLockedTaker(p.id) && restartTimer > 6.0f) ||
                                              (ball.owner == p.id && ball.inHands && handsTimer > 6.0f));
        if (p.human >= 0 && !humanStalling) continue;
        p.wantSprint = false;
        if (p.slideTimer > 0 || p.diveTimer > 0) continue;

        if (state == MatchState::Goal) {
            MoveTo(p, AnchorPos(p, -1), false);
            continue;
        }
        if (state == MatchState::KickOff) {
            if (IsLockedTaker(p.id)) AISetPiece(p);
            else p.desired = Vector2{0, 0};
            continue;
        }
        if (p.role == Role::GK) { AIGoalkeeper(p, dt); continue; }
        if (ball.owner == p.id) { AIOwner(p, dt); continue; }
        if (p.id == chaser[p.team]) { AIChase(p, dt); continue; }
        if (p.id == cover[p.team]) {
            Vector2 toGoal = Norm(Vector2Subtract(OwnGoal(p.team), ball.pos));
            MoveTo(p, Vector2Add(ball.pos, Vector2Scale(toGoal, 7.0f)), true);
            continue;
        }
        Vector2 run;
        if (AttackingRun(p, ownerTeam, run)) {
            MoveTo(p, run, Dist(p.pos, run) > 3.0f);
            continue;
        }
        Vector2 a = AnchorPos(p, ownerTeam);
        MoveTo(p, a, Dist(p.pos, a) > 10.0f);
    }
}

void Match::AIChase(Player& p, float dt)
{
    Vector2 target;
    InterceptTime(p, &target);
    bool oppHasBall = ball.owner >= 0 && players[ball.owner].team != p.team;
    if (oppHasBall) {
        // approach from the goal side
        Vector2 toGoal = Norm(Vector2Subtract(OwnGoal(p.team), ball.pos));
        target = Vector2Add(ball.pos, Vector2Scale(toGoal, 0.6f));
    }
    MoveTo(p, target, true);

    if (oppHasBall && !ball.inHands && p.tackleCooldown <= 0) {
        float d = Dist(p.pos, ball.pos);
        float aggr = kDiff[settings.difficulty].tackle;
        if (d < 1.4f && Frand(0, 1) < dt * 2.5f * aggr) {
            StandingTackle(p.id);
        } else if (d > 1.6f && d < 3.0f && Frand(0, 1) < dt * 0.4f * aggr) {
            p.facing = Norm(Vector2Subtract(BallPosAt(0.2f), p.pos), p.facing);
            StartSlide(p.id);
        }
    }
}

void Match::AISetPiece(Player& p)
{
    p.desired = Vector2{0, 0};
    float wait = state == MatchState::KickOff ? 0.8f : 0.7f;
    if (restartTimer < wait) return;

    int target = -1;
    float score;
    bool lob;
    switch (restartType) {
    case RestartType::KickOff: {
        float bestD = 1e9f;
        for (int i = p.team * TeamSize + 1; i < (p.team + 1) * TeamSize; ++i) {
            if (i == p.id) continue;
            float d = Dist(players[i].pos, p.pos);
            if (d < bestD) { bestD = d; target = i; }
        }
        DoPass(p.id, Norm(Vector2Subtract(players[target].pos, p.pos)), target);
        return;
    }
    case RestartType::Corner: {
        Vector2 G = OppGoal(p.team);
        float best = -1e9f;
        for (int i = p.team * TeamSize + 1; i < (p.team + 1) * TeamSize; ++i) {
            if (i == p.id || Dist(players[i].pos, G) > 18.0f) continue;
            float s = NearestOpponentDist(p.team, players[i].pos) + Frand(0.0f, 2.0f) + (players[i].human >= 0 ? 3.0f : 0.0f);
            if (s > best) { best = s; target = i; }
        }
        if (target >= 0) {
            DoLob(p.id, Norm(Vector2Subtract(players[target].pos, p.pos)), 0.6f, target);
        } else {
            Vector2 spot{0, G.y - (float)teams[p.team].dir * PenaltySpot};
            DoLob(p.id, Norm(Vector2Subtract(spot, p.pos)), 0.45f);
        }
        return;
    }
    case RestartType::GoalKick:
        target = BestPass(p, score, lob, 50.0f);
        break;
    case RestartType::ThrowIn:
        target = BestPass(p, score, lob, 20.0f);
        break;
    }
    if (target >= 0) {
        Vector2 dir = Norm(Vector2Subtract(players[target].pos, p.pos));
        if (lob || restartType == RestartType::GoalKick) DoLob(p.id, dir, 0.6f, target);
        else DoPass(p.id, dir, target);
    } else {
        DoLob(p.id, p.facing, 0.5f);
    }
}

void Match::AIShoot(Player& p)
{
    Vector2 G = OppGoal(p.team);
    const Player& keeper = players[(1 - p.team) * TeamSize];
    float side = keeper.pos.x > 0 ? -1.0f : 1.0f;
    if (Frand(0, 1) < 0.25f) side = -side;
    Vector2 target{side * (GoalWidth * 0.5f - 0.45f), G.y};
    Vector2 dir = Norm(Vector2Subtract(target, ball.pos));
    dir = Vector2Rotate(dir, Frand(-1.0f, 1.0f) * kDiff[settings.difficulty].shotError);
    float d = Dist(p.pos, G);
    float power = d < 12.0f ? Frand(0.35f, 0.6f) : Frand(0.55f, 0.95f);
    DoShoot(p.id, dir, power, false);
}

void Match::AIOwner(Player& p, float dt)
{
    if (IsLockedTaker(p.id)) {
        AISetPiece(p);
        return;
    }
    const Team& T = teams[p.team];
    Vector2 G = OppGoal(p.team);

    p.aiThink -= dt;
    if (p.aiThink <= 0) {
        p.aiThink = kDiff[settings.difficulty].think * Frand(0.8f, 1.25f);
        float dG = Dist(p.pos, G);
        float pressure = NearestOpponentDist(p.team, p.pos);

        if (dG < 30.0f && fabsf(p.pos.x) < 22.0f) {
            float pShoot = dG < 18.0f ? 1.0f : (pressure < 3.0f ? 0.7f : 0.3f);
            if (Frand(0, 1) < pShoot) {
                AIShoot(p);
                return;
            }
        }

        // Wingers near the byline cross it in
        float toLine = (G.y - p.pos.y) * (float)T.dir;
        if (fabsf(p.pos.x) > 18.0f && toLine < 18.0f) {
            int target = -1;
            float best = -1e9f;
            for (int i = p.team * TeamSize + 1; i < (p.team + 1) * TeamSize; ++i) {
                if (i == p.id || Dist(players[i].pos, G) > 17.0f) continue;
                float s = NearestOpponentDist(p.team, players[i].pos) + (players[i].human >= 0 ? 3.0f : 0.0f);
                if (s > best) { best = s; target = i; }
            }
            if (target >= 0) {
                // whip it towards where the runner will be, at head height
                const Player& q = players[target];
                Vector2 spot = Vector2Add(q.pos, Vector2Scale(q.vel, 1.0f));
                Vector2 v = Vector2Subtract(spot, ball.pos);
                float vz, hs, tHead;
                CrossFlight(Len(v), vz, hs, tHead);
                Kick(p.id, Vector2Scale(Norm(v), hs), vz, 0.4f);
                intendedReceiver = target;
                receiverTimer = tHead + 1.0f;
                return;
            }
        }

        float score;
        bool lob;
        int target = BestPass(p, score, lob);
        bool humanCall = target >= 0 && players[target].human >= 0 && players[target].callTimer > 0;
        Vector2 fwd = Norm(Vector2Subtract(G, p.pos), Vector2{0, (float)T.dir});
        float space = SpaceAhead(p, fwd);
        float progress = target >= 0 ? (players[target].pos.y - p.pos.y) * (float)T.dir : 0.0f;
        bool pass = false;
        if (target >= 0) {
            if (humanCall) pass = true;
            else if (pressure < 1.6f) pass = score > -2.0f;                         // get rid of it
            else if (space > 6.0f) pass = progress > 12.0f && score > 10.0f && Frand(0, 1) < 0.3f;   // run!
            else pass = score > 4.0f && progress > -3.0f && Frand(0, 1) < 0.6f;
        }
        if (pass) {
            Vector2 dir = Norm(Vector2Subtract(players[target].pos, p.pos));
            if (lob) DoLob(p.id, dir, 0.5f, target);
            else DoPass(p.id, dir, target);
            return;
        }
        p.aiDir = DribbleDir(p);
        p.wantSprint = true;
    }

    float spd = (p.wantSprint ? SprintSpeed : PlayerSpeed) * p.speedMul * DribbleSpeedFactor;
    p.desired = Vector2Scale(p.aiDir, spd);
    p.facing = TurnTowards(p.facing, p.aiDir, 12.0f * dt);
}

void Match::AIGoalkeeper(Player& p, float dt)
{
    Vector2 OG = OwnGoal(p.team);
    float s = Sgn(OG.y);

    if (ball.owner == p.id) {
        p.desired = Vector2{0, 0};
        if (IsLockedTaker(p.id)) { AISetPiece(p); return; }
        if (state != MatchState::Live) return;
        if (p.human < 0) p.facing = Vector2{0, -s};
        p.aiThink -= dt;
        if (p.aiThink <= 0) {
            float score;
            bool lob;
            int target = BestPass(p, score, lob, 50.0f);
            if (target >= 0 && !lob && score > 2.0f) {
                DoPass(p.id, Norm(Vector2Subtract(players[target].pos, p.pos)), target);
            } else {
                int far = -1;
                float best = -1e9f;
                for (int i = p.team * TeamSize + 5; i < (p.team + 1) * TeamSize; ++i) {
                    float sc = NearestOpponentDist(p.team, players[i].pos) + Frand(0.0f, 3.0f);
                    if (sc > best) { best = sc; far = i; }
                }
                DoLob(p.id, Norm(Vector2Subtract(players[far].pos, p.pos)), 0.8f, far);
            }
        }
        return;
    }

    if (!PlayOn()) {
        MoveTo(p, Vector2Add(OG, Vector2{0, -s * 1.5f}), false);
        return;
    }

    // Incoming shot?
    if (ball.owner < 0 && ball.vel.y * s > 6.0f) {
        float t = (OG.y - ball.pos.y) / ball.vel.y;
        if (t > 0 && t < 1.3f) {
            float cx = ball.pos.x + ball.vel.x * t;
            if (fabsf(cx) < GoalWidth * 0.5f + 1.2f) {
                Vector2 tgt{Clamp(cx, -3.4f, 3.4f), OG.y - s * 0.8f};
                float d = Dist(p.pos, tgt);
                if (d > 1.3f && t < 0.55f && p.tackleCooldown <= 0 && ball.z < 2.6f) {
                    StartDive(p.id, Vector2Subtract(tgt, p.pos));
                    p.vel = Vector2Scale(p.facing, fminf(11.0f, d / 0.35f));
                    return;
                }
                MoveTo(p, tgt, true);
                return;
            }
        }
    }

    // Rush out for loose balls in the box
    if (ball.owner < 0 && InOwnBox(p.team, ball.pos) && Len(ball.vel) < 14.0f) {
        Vector2 pt;
        float tg = InterceptTime(p, &pt);
        float to = 1e9f;
        int o = 1 - p.team;
        for (int i = o * TeamSize; i < (o + 1) * TeamSize; ++i) to = fminf(to, InterceptTime(players[i], nullptr));
        if (tg < to + 0.2f) {
            MoveTo(p, pt, true);
            return;
        }
    }

    // Narrow the angle
    Vector2 toBall = Vector2Subtract(ball.pos, OG);
    float db = Len(toBall);
    float r = Clamp(db * 0.10f, 0.8f, 5.5f);
    Vector2 tgt = Vector2Add(OG, Vector2Scale(Norm(toBall, Vector2{0, -s}), r));
    tgt.x = Clamp(tgt.x, -4.0f, 4.0f);
    if ((tgt.y - OG.y) * s > -0.5f) tgt.y = OG.y - s * 0.5f;
    MoveTo(p, tgt, db < 30.0f);
    if (Len(p.desired) < 1.0f) p.facing = TurnTowards(p.facing, Norm(toBall, p.facing), 0.2f);
}
