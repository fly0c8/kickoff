#include "Ball.h"
#include "Config.h"
#include "Util.h"

void Ball::Reset(Vector2 p)
{
    pos = p;
    z = 0;
    vz = 0;
    vel = Vector2{0, 0};
    owner = -1;
    inHands = false;
    inNet = false;
}

float Ball::Update(float dt)
{
    float bounce = 0;
    pos = Vector2Add(pos, Vector2Scale(vel, dt));

    if (z > 0.0f || vz > 0.0f) {
        vz -= cfg::Gravity * dt;
        z += vz * dt;
        vel = Vector2Scale(vel, 1.0f - cfg::AirDrag * dt);
        if (z <= 0.0f) {
            z = 0.0f;
            if (vz < -1.5f) {
                bounce = -vz;
                vz = -vz * cfg::Bounce;
                vel = Vector2Scale(vel, 0.85f);
            } else {
                vz = 0.0f;
            }
        }
    } else {
        float s = Len(vel);
        if (s > 0.0f) {
            float ns = fmaxf(0.0f, s - cfg::GroundFriction * dt);
            vel = Vector2Scale(vel, ns / s);
        }
    }
    roll += Len(vel) * dt;
    return bounce;
}
