// SLOPARENA - view recoil. Each shot throws the aim up and a little sideways, more the longer the
// burst; it settles back once the trigger is let go. It lives on the client only: the server takes
// the aim from the commands it receives, so it sees the recoil exactly as the player does.
#pragma once

#include <algorithm>
#include <cmath>

#include "gameplay/game_types.h"

namespace da {

struct RecoilKick {
    float up;           // degrees per shot
    float side;         // degrees per shot, alternating with some randomness
    float settleDelay;  // seconds after the last shot before the aim returns
};

inline const RecoilKick& recoilKick(int weapon) {
    static const RecoilKick k[WP_COUNT] = {
        {0.45f, 0.20f, 0.10f},  // DROPOUT
        {2.40f, 0.50f, 0.22f},  // BLACKOUT
        {3.40f, 0.70f, 0.30f},  // SIGNOFF
        {0.75f, 0.35f, 0.10f},  // HARDLINE
        {0.40f, 0.32f, 0.08f},  // CROSSTALK
        {0.00f, 0.00f, 0.10f},  // grenade
    };
    return k[std::clamp(weapon, 0, WP_COUNT - 1)];
}

constexpr float kCrouchRecoil = 0.55f;  // crouched: a little over half the kick

struct Recoil {
    float pitch = 0, yaw = 0;              // offset applied to the view, degrees
    float targetPitch = 0, targetYaw = 0;  // where the kicks put it
    float sinceShot = 99, settleDelay = 0.1f;
    int streak = 0;

    void fire(int weapon, bool crouched, float ads, float rand01) {
        const RecoilKick& k = recoilKick(weapon);
        if (sinceShot > k.settleDelay * 2.0f) streak = 0;
        const float scale = (crouched ? kCrouchRecoil : 1.0f) * (1.0f - 0.25f * std::clamp(ads, 0.0f, 1.0f));
        const float up = k.up * scale * (1.0f + 0.05f * (float)std::min(streak, 8));
        const float side = k.side * scale * (0.75f * std::sin((float)streak * 0.9f + 0.6f) + 0.8f * (rand01 - 0.5f));
        targetPitch = std::min(targetPitch + up, 10.0f);
        targetYaw = std::clamp(targetYaw + side, -3.5f, 3.5f);
        settleDelay = k.settleDelay;
        sinceShot = 0;
        ++streak;
    }

    // Fixed substeps, so the motion is the same at 30 and 144 FPS.
    void step(float dt) {
        for (float left = dt; left > 1e-6f; left -= 0.004f) {
            const float h = std::min(left, 0.004f);
            sinceShot += h;
            const float settle = std::exp(-(sinceShot > settleDelay ? 7.0f : 0.5f) * h);
            targetPitch *= settle;
            targetYaw *= settle;
            const float follow = 1.0f - std::exp(-40.0f * h);
            pitch += (targetPitch - pitch) * follow;
            yaw += (targetYaw - yaw) * follow;
        }
    }
};

}  // namespace da
