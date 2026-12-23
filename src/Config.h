#pragma once
// All gameplay tuning lives here. World units are metres; +y points down the screen.

namespace cfg {

// Pitch (FIFA standard dimensions)
constexpr float PitchLength   = 105.0f;
constexpr float PitchWidth    = 68.0f;
constexpr float HalfL         = PitchLength * 0.5f;
constexpr float HalfW         = PitchWidth * 0.5f;
constexpr float GoalWidth     = 7.32f;
constexpr float GoalHeight    = 2.44f;
constexpr float GoalDepth     = 2.0f;
constexpr float PenaltyAreaW  = 40.32f;
constexpr float PenaltyAreaD  = 16.5f;
constexpr float GoalAreaW     = 18.32f;
constexpr float GoalAreaD     = 5.5f;
constexpr float CenterCircleR = 9.15f;
constexpr float PenaltySpot   = 11.0f;

// Arcade feel: everything runs a bit faster than real life
constexpr float GameSpeed     = 1.5f;

// Ball physics
constexpr float Gravity        = 13.0f;   // a little heavier than earth for snappy lobs
constexpr float GroundFriction = 5.5f;    // m/s^2 rolling deceleration
constexpr float AirDrag        = 0.08f;
constexpr float Bounce         = 0.5f;
constexpr float BallRadius     = 0.22f;

// Players
constexpr float PlayerRadius       = 0.45f;
constexpr float PlayerSpeed        = 7.4f;
constexpr float SprintSpeed        = 9.6f;
constexpr float PlayerAccel        = 48.0f;
constexpr float DribbleSpeedFactor = 0.96f;
constexpr float ControlRadius      = 1.0f;

// Camera: how many metres of pitch are visible vertically.
// About half the pitch, like Sensible Soccer, for a good overview.
constexpr float VisibleHeight = 56.0f;

constexpr int TeamSize   = 11;
constexpr int NumPlayers = TeamSize * 2;

} // namespace cfg
