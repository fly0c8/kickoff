#pragma once
#include <string>
#include <vector>
#include "raylib.h"
#include "Ball.h"
#include "Config.h"
#include "Input.h"

enum class Role { GK, LB, CB, RB, LM, CM, RM, ST };
const char* RoleName(Role r);
const char* RoleShort(Role r);
const char* RoleBlurb(Role r);

// Formation positions are "normalised": the team defends the goal at +y and attacks towards -y.
struct FormationSlot {
    Role role;
    Vector2 base;
    int number;
};
extern const FormationSlot kFormation[cfg::TeamSize];

// Team and player names, indexed [team][formation slot]
extern const char* const kTeamNames[2];
extern const char* const kPlayerNames[2][cfg::TeamSize];

struct Player {
    int id = 0, team = 0, slot = 0, number = 1;
    const char* name = "";
    Role role = Role::CM;

    Vector2 pos{0, 0}, vel{0, 0}, facing{0, -1};
    Vector2 desired{0, 0};   // velocity the brain (human or AI) wants
    bool wantSprint = false;
    float speedMul = 1.0f;
    float stamina = 1.0f;

    float kickCooldown = 0;   // can't touch the ball
    float stunTimer = 0;      // knocked over / recovering
    float slideTimer = 0;     // sliding tackle in progress
    float diveTimer = 0;      // goalkeeper dive in progress
    float tackleCooldown = 0;
    float lunge = 0;          // standing-tackle / volley animation
    float jumpTimer = 0;      // header jump animation
    float attackTimer = 0;    // X: dash at the ball carrier to steal the ball
    bool attackResolved = false;
    float callTimer = 0;      // human is shouting for the ball

    float aiThink = 0;
    Vector2 aiDir{0, -1};
    float anim = 0;

    int human = -1;           // index into Match::humans, -1 = AI
    Color hair{40, 30, 20, 255};
    Color skin{230, 190, 150, 255};
};

struct Team {
    std::string name;
    Color shirt, shorts, socks, gkShirt;
    int score = 0;
    int dir = -1;   // -1: attacks towards -y (up the screen), +1: attacks towards +y
};

// A person holding a controller.
// autoSwitch == true: single player, Kick Off style - you always control the team-mate nearest the ball (RB forces a switch);
//                     fixedSlot is then just the player you start with.
// autoSwitch == false: locked to the formation position fixedSlot (for multiplayer, one player per position).
// fixedSlot == -1 always means auto-switch.
struct Human {
    InputDevice device;
    PadState pad;
    int team = 0;
    int fixedSlot = -1;
    bool autoSwitch = true;
    bool AutoSwitch() const { return autoSwitch || fixedSlot < 0; }
    int active = -1;
    Color color{255, 220, 0, 255};
    std::string label = "P1";

    int chargeKind = 0;   // 0 none, 1 shot (Y), 2 cross (B), 3 pass (A)
    float charge = 0;
    float aftertouch = 0;
    int aftertouchPlayer = -1;
    float switchCooldown = 0;
};

struct MatchSettings {
    int difficulty = 1;         // 0 easy, 1 normal, 2 hard
    float halfSeconds = 180.0f; // real seconds per half
};

enum class MatchState { KickOff, Live, Restart, Goal, HalfTime, FullTime };
enum class RestartType { KickOff, ThrowIn, Corner, GoalKick };

class Match {
public:
    void Init(const MatchSettings& settings, const std::vector<Human>& humans);
    void Update(float frameDt);
    void Draw() const;

    MatchState State() const { return state; }
    bool CanLeaveFullTime() const { return state == MatchState::FullTime && stateTimer <= 0; }
    const Team& GetTeam(int i) const { return teams[i]; }
    const Ball& GetBall() const { return ball; }

    struct Stats {
        int shots[2] = {0, 0};
        int passes[2] = {0, 0};
        int tackles[2] = {0, 0};
        int saves[2] = {0, 0};
        int headers[2] = {0, 0};   // headers at goal
        int volleys[2] = {0, 0};
        int restarts[4] = {0, 0, 0, 0};   // indexed by RestartType
        float possession[2] = {0, 0};      // seconds
    } stats;

private:
    // --- simulation --------------------------------------------------------
    void Step(float dt);
    void UpdateHumans(float dt);
    void ClassicSwitch(int hi, bool forced);
    void SetActive(int hi, int playerId);
    void UpdateAI(float dt);
    void MovePlayers(float dt);
    void UpdateBall(float dt);
    void UpdateCamera(float dt);
    void UpdateCrowd(float dt);
    void CrowdReact(int favourTeam);   // near miss / danger cleared, from the home fans' view
    int HomeTeam() const { return humans.empty() ? 0 : humans[0].team; }

    // rules
    void SetupKickOff(int team);
    void StartRestart(RestartType type, int team, Vector2 spot);
    void OnGoal(int scoringTeam);
    void EndHalf();
    bool CheckGoal(Vector2 prev);
    bool CheckOut();
    void CheckPostsAndBar(Vector2 prev);
    void ConstrainNet();
    void TryPickup();

    // actions (shared by humans and AI)
    void Kick(int id, Vector2 vel, float vz, float cooldown);
    void DoPass(int id, Vector2 dir, int forcedTarget = -1);
    void DoShoot(int id, Vector2 dir, float power, bool assist);
    void DoLob(int id, Vector2 dir, float power, int forcedTarget = -1);
    void DoCross(int id, Vector2 dir, float power);              // human B: distance from hold time
    void DoGroundPass(int id, Vector2 dir, float power);         // human A: distance from hold time
    Vector2 PassTarget(int id, Vector2 dir, float power) const;
    Vector2 CrossTarget(int id, Vector2 dir, float power) const;   // where a cross arrives at head height
    void AerialTouch(Player& p, int prevTeam, bool header);     // header / volley / chest control
    void FinishAtGoal(Player& p, bool header);
    void StartSlide(int id);
    void StartDive(int id, Vector2 dir);
    void StandingTackle(int id);
    void StartAttack(int id);
    void TrySteal(Player& p);
    void SlideContact(Player& p);
    void ApplyAftertouch(Vector2 stick, float dt);

    // AI
    void AIOwner(Player& p, float dt);
    void AISetPiece(Player& p);
    void AIShoot(Player& p);
    void AIGoalkeeper(Player& p, float dt);
    void AIChase(Player& p, float dt);
    int PickChaser(int team, int ownerTeam);
    int PickCover(int team, int chaser);
    void MoveTo(Player& p, Vector2 target, bool sprint);
    Vector2 AnchorPos(const Player& p, int ownerTeam) const;
    Vector2 DribbleDir(const Player& p) const;
    float SpaceAhead(const Player& p, Vector2 fwd) const;
    int BestPass(const Player& p, float& bestScore, bool& lob, float maxD = 42.0f) const;
    int FindTeammateInCone(int id, Vector2 dir, float maxAngleDeg, float minD, float maxD) const;
    bool LaneBlocked(Vector2 a, Vector2 b, int team) const;
    float NearestOpponentDist(int team, Vector2 pt) const;
    float InterceptTime(const Player& p, Vector2* point) const;
    Vector2 BallPosAt(float t) const;
    float BallZAt(float t) const;
    bool AttackingRun(const Player& p, int ownerTeam, Vector2& target) const;

    // helpers
    bool IsLockedTaker(int id) const;
    bool InOwnBox(int team, Vector2 pt) const;
    Vector2 OwnGoal(int team) const;
    Vector2 OppGoal(int team) const;
    Vector2 ToWorld(int team, Vector2 n) const;
    bool PlayOn() const { return state == MatchState::Live; }

    // --- drawing (MatchDraw.cpp) ------------------------------------------
    void DrawPitch() const;
    void DrawCrowd() const;
    void DrawGoal(float side, bool front) const;
    void DrawPlayer(const Player& p) const;
    void DrawPlayerSprite(const Player& p) const;
    void DrawBall() const;
    void DrawOverlays() const;
    void DrawHud() const;
    void DrawMinimap() const;

    // --- data --------------------------------------------------------------
    MatchSettings settings;
    Team teams[2];
    Player players[cfg::NumPlayers];
    Ball ball;
    std::vector<Human> humans;

    MatchState state = MatchState::KickOff;
    float stateTimer = 0;
    RestartType restartType = RestartType::KickOff;
    int restartTeam = 0;
    int restartTaker = -1;
    Vector2 restartSpot{0, 0};
    float restartTimer = 0;
    float handsTimer = 0;

    int half = 1;
    float clock = 0;   // real seconds elapsed in the current half
    int firstKickoffTeam = 0;
    int lastGoalTeam = -1;
    int lastScorer = -1;
    bool lastGoalOwn = false;

    int intendedReceiver = -1;
    // wing attack memory per team (keeps the box filled while a cross is in the air)
    float wingTimer[2] = {0, 0};
    float wingSide[2] = {1, 1};
    float wingLate[2] = {0, 0};
    bool unstoppable = false;   // full-power shot on target past the keeper: nobody can stop it
    float unstoppableTimer = 0;
    float receiverTimer = 0;

    std::string toast;
    float toastTimer = 0;
    float goalFlash = 0;
    float elapsed = 0;

    // crowd
    float dangerMem = 0;       // recent peak of the away team's threat
    float reactCooldown = 0;
    int lastShotTeam = -1;
    bool lastShotAerial = false;   // header or volley: harder for keepers
    float strikeGrace = 0;         // right after a header/volley only the keeper may touch the ball
    float lastShotTimer = 0;

    float accumulator = 0;
    Vector2 camPos{0, 0};
    Camera2D cam{};
    float SpriteScale() const;       // sprites are drawn a little larger than life so they stay readable

    struct CrowdDot {
        Vector2 pos;
        Color color;
        float phase;
    };
    std::vector<CrowdDot> crowd;
};
