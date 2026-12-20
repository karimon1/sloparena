// SLOPARENA - player skeleton: turns movement into joint transforms (no GL). The feet are driven by
// a walk cycle and the knees and elbows are solved from them, so legs bend instead of sliding.
// Everything is a function of elapsed time, never of the frame count.
#pragma once

#include "core/math.h"
#include "gameplay/game_types.h"

namespace da {

namespace rig {
constexpr float kHipY = 27.0f, kNeckY = 46.0f, kHipZ = 4.2f, kShoulderY = 43.5f, kShoulderZ = 9.0f;
constexpr float kThigh = 12.8f, kShin = 12.2f, kAnkle = 2.4f;
constexpr float kUpperArm = 10.5f, kForeArm = 10.5f;
}  // namespace rig

// Smoothed animation state of one player.
struct RigAnim {
    float phase = 0;          // walk cycle, radians
    float fwd = 0, side = 0;  // body-space stride, -1..1
    float crouch = 0, air = 0;
    // set by the caller
    int weapon = 0;
    float throwMs = 0;        // grenade throw timeline (see stepThrow)
    float reload = 0;         // reload progress 0..1, 0 = none
    float flinch = 0;         // just hit, 1..0
    void update(float dt, const Vec3& velocity, float yaw, bool onGround, bool crouched);
};

// Reload timeline shared by the first- and third-person view: the weapon tips over, the left hand
// takes the magazine out, returns with a new one, then works the action.
struct ReloadPose {
    float tilt = 0;           // weapon canted
    float hand = 0;           // left hand: 0 on the handguard, 1 at the magazine
    float magOut = 0;         // magazine: 0 seated, 1 out of sight
    bool magVisible = true;
    float action = 0;         // left hand at the bolt
    float bolt = 0;           // bolt travel
};
ReloadPose reloadPose(float progress);
constexpr float kReloadMagOut = 0.20f, kReloadMagIn = 0.64f, kReloadBolt = 0.82f;  // when each is heard

// Where the left hand goes on each weapon, in weapon model space.
struct WeaponHold {
    Vec3 guard, mag, magTravel;
};
const WeaponHold& weaponHold(int weapon);

struct RigPose {
    Mat4 torso, head, weapon;
    Mat4 grenade;             // in the right hand, only while holdsGrenade
    bool holdsGrenade = false;
    ReloadPose reload;
    Mat4 thigh[2], shin[2], upperArm[2], foreArm[2];  // 0 = left (-Z), 1 = right (+Z)
};

// Progress of the three parts of a throw, each 0..1 and eased.
struct ThrowPose {
    float raise = 0, swing = 0, recover = 0;
    float active() const { return raise * (1.0f - recover); }
};
ThrowPose throwPose(float ms);

// Transform of a limb mesh that hangs from `from` toward `to` with its front facing `front`.
Mat4 limbTransform(const Vec3& from, const Vec3& to, const Vec3& front);

// Model space: feet at the origin, facing +X. `seed` keeps players from swaying in unison.
RigPose poseRig(const RigAnim& a, float pitch, float time, float seed);

}  // namespace da
