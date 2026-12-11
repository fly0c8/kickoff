#pragma once
#include "raylib.h"

struct Ball {
    Vector2 pos{0, 0};   // ground position
    float z = 0;         // height above ground
    Vector2 vel{0, 0};
    float vz = 0;
    float roll = 0;      // accumulated distance, for the spinning pattern

    int owner = -1;          // player id dribbling / holding the ball
    int lastTouch = -1;      // player id
    int lastTouchTeam = -1;
    bool inHands = false;    // goalkeeper catch or throw-in
    bool inNet = false;

    void Reset(Vector2 p);
    // Free-flight physics. Returns the impact speed of a bounce (0 if none).
    float Update(float dt);
};
