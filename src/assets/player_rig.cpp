#include "assets/player_rig.h"

namespace da {

namespace {
constexpr float kRunSpeed = 320.0f;
constexpr float kUnitsPerRadian = 15.0f;  // ground covered per radian of the walk cycle

struct Joint {
    Vec3 mid, end;
};

// Two-bone reach from `a` toward `target`, bending toward `pole`.
Joint reach(const Vec3& a, const Vec3& target, float l1, float l2, const Vec3& pole) {
    Vec3 d = target - a;
    float dist = clampf(length(d), std::fabs(l1 - l2) + 0.05f, l1 + l2 - 0.01f);
    Vec3 dir = normalize(d);
    float c = clampf((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    Vec3 bend = normalize(pole - dir * dot(pole, dir));
    return {a + dir * (l1 * c) + bend * (l1 * std::sqrt(1.0f - c * c)), a + dir * dist};
}
}  // namespace

// Bone meshes hang from their joint along -Y with their front on +X.
Mat4 limbTransform(const Vec3& from, const Vec3& to, const Vec3& front) {
    Vec3 y = normalize(from - to);
    Vec3 x = normalize(front - y * dot(front, y));
    Vec3 z = cross(x, y);
    Mat4 m;
    m.at(0, 0) = x.x; m.at(0, 1) = x.y; m.at(0, 2) = x.z;
    m.at(1, 0) = y.x; m.at(1, 1) = y.y; m.at(1, 2) = y.z;
    m.at(2, 0) = z.x; m.at(2, 1) = z.y; m.at(2, 2) = z.z;
    m.at(3, 0) = from.x; m.at(3, 1) = from.y; m.at(3, 2) = from.z;
    return m;
}

ThrowPose throwPose(float ms) {
    auto ease = [&](float from, float to) {
        float k = saturate((ms - from) / (to - from));
        return k * k * (3.0f - 2.0f * k);
    };
    if (ms <= 0) return {};
    return {ease(0, kThrowRaiseMs), ease(kThrowRaiseMs, kThrowReleaseMs + 70.0f), ease(kThrowReleaseMs + 110.0f, kThrowTotalMs)};
}

ReloadPose reloadPose(float t) {
    ReloadPose p;
    if (t <= 0 || t >= 1) return p;
    auto ease = [&](float from, float to) {
        float k = saturate((t - from) / (to - from));
        return k * k * (3.0f - 2.0f * k);
    };
    p.tilt = ease(0, 0.14f) * (1.0f - ease(0.88f, 1.0f));
    p.hand = ease(0.04f, 0.18f) * (1.0f - ease(0.68f, 0.78f));
    p.magOut = t < 0.5f ? ease(kReloadMagOut, 0.4f) : 1.0f - ease(0.46f, kReloadMagIn + 0.02f);
    p.magVisible = t < 0.39f || t > 0.47f;
    p.action = ease(0.70f, 0.79f) * (1.0f - ease(0.88f, 0.97f));
    p.bolt = std::sin(kPi * saturate((t - 0.78f) / 0.1f));
    return p;
}

const WeaponHold& weaponHold(int w) {
    static const WeaponHold holds[WP_COUNT] = {
        {{12.0f, -2.4f, -0.4f}, {4.4f, -6.6f, 0}, {-1, -15, -2}},     {{7.0f, -3.4f, -1.0f}, {-9.0f, 0.2f, 0}, {-15, -5, -3}},
        {{11.0f, -2.6f, -0.4f}, {3.5f, -4.6f, 0}, {-1, -14, -2}},     {{13.0f, -2.2f, -0.4f}, {5.4f, -8.6f, 0}, {-3, -15, -2}},
        {{10.0f, -4.6f, -0.4f}, {4.2f, -7.6f, 0}, {-1, -15, -2}},     {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}},
    };
    return holds[w < 0 || w >= WP_COUNT ? 0 : w];
}

void RigAnim::update(float dt, const Vec3& v, float yaw, bool onGround, bool crouched) {
    float speed = std::sqrt(v.x * v.x + v.z * v.z);
    phase = std::fmod(phase + dt * speed / kUnitsPerRadian, 2.0f * kPi);
    float inv = 1.0f / std::max(kRunSpeed, speed);
    float k = 1.0f - std::exp(-dt * 12.0f);
    fwd += (dot(v, anglesToForward(yaw, 0)) * inv - fwd) * k;
    side += (dot(v, yawToRight(yaw)) * inv - side) * k;
    crouch += ((crouched ? 1.0f : 0.0f) - crouch) * k;
    air += ((onGround ? 0.0f : 1.0f) - air) * k;
}

RigPose poseRig(const RigAnim& a, float pitch, float time, float seed) {
    using namespace rig;
    RigPose p;
    float move = std::min(1.0f, std::sqrt(a.fwd * a.fwd + a.side * a.side));
    float still = (1.0f - move) * (1.0f - a.air);
    // idle: slow breathing and a drift of weight from one foot to the other
    float breath = std::sin(time * 1.7f + seed * 9.0f) * still;
    float shift = std::sin(time * 0.63f + seed * 5.0f) * still;

    // a throw leans back and turns the right shoulder away, then whips both forward
    const ThrowPose th = throwPose(a.throwMs);
    const float coil = (th.raise - 2.4f * th.swing) * (1.0f - th.recover);

    const bool grenade = a.weapon == WP_GRENADE;
    p.reload = reloadPose(a.reload);
    float lean = -9.0f * a.flinch + 7.0f * a.fwd * (1.0f - a.crouch) + 24.0f * a.crouch - 7.0f * coil;
    float spine = kNeckY - kHipY;
    float neckY = lerpf(kNeckY, 29.5f, a.crouch) - move * (1.0f - a.crouch) * (0.6f + 0.9f * std::fabs(std::cos(a.phase)));
    // The hips move back as the body leans so that the head stays over the head hit volume.
    Vec3 hips{-spine * std::sin(lean * kDeg2Rad), neckY - spine * std::cos(lean * kDeg2Rad) - 0.15f + breath * 0.12f, shift * 0.9f};
    const float twist = 24.0f;  // bladed stance: left shoulder leads, toward the handguard
    p.torso = Mat4::translate(hips) * Mat4::rotateZ(-lean) * Mat4::rotateX(-shift * 1.6f + a.side * 4.0f) *
              Mat4::rotateY((grenade ? 8.0f : twist) + 20.0f * coil + 10.0f * a.flinch + breath * 0.8f + a.fwd * std::cos(a.phase) * 5.0f) * Mat4::translate({0, -kHipY, 0});
    Vec3 neck = p.torso.transformPoint({0, kNeckY, 0});
    p.head = Mat4::translate(neck) * Mat4::rotateY(shift * 2.5f) * Mat4::rotateZ(pitch * 0.55f + breath * 0.7f + 14.0f * a.flinch - 10.0f * p.reload.tilt) *
             Mat4::translate({0, -kNeckY, 0});

    for (int i = 0; i < 2; ++i) {
        float s = i ? 1.0f : -1.0f;
        float step = a.phase + (i ? kPi : 0.0f);
        Vec3 hip = hips + Vec3{0, 0, s * kHipZ};
        float stride = std::cos(step) * 14.0f * (1.0f - 0.35f * a.crouch);
        float lift = std::max(0.0f, -std::sin(step)) * 7.5f * move;
        // neutral stance: feet a little apart, the left one forward
        Vec3 foot{-s * 2.2f * (1.0f - move) + s * -2.5f * a.crouch + a.fwd * stride, kAnkle + lift, s * (kHipZ + 1.0f) + a.side * stride};
        Vec3 tucked{i ? -7.0f : 6.0f, kAnkle + (i ? 6.0f : 9.0f), s * (kHipZ + 0.8f)};
        foot = lerp(foot, tucked, a.air);
        // toes turn into sideways steps
        Vec3 toes = normalize(Vec3{1, 0, 0.5f * a.side * clampf(a.fwd * 4.0f + 1.0f, -1.0f, 1.0f) + s * 0.12f});
        Joint j = reach(hip, foot, kThigh, kShin, toes);
        p.thigh[i] = limbTransform(hip, j.mid, toes);
        p.shin[i] = limbTransform(j.mid, j.end, toes);
    }

    // the weapon follows the view pitch; both hands stay on it
    Mat4 aim = Mat4::translate({neck.x, neck.y - 5.5f + breath * 0.25f, 4.6f}) * Mat4::translate({-1.0f * th.active(), -4.0f * th.active(), -3.0f * th.active()}) *
               Mat4::rotateZ(pitch * (1.0f - 0.7f * th.active()) - 22.0f * th.active());
    p.weapon = aim * Mat4::translate({10.5f, 0.2f, 0}) * Mat4::rotateZ(16.0f * p.reload.tilt) * Mat4::rotateX(24.0f * p.reload.tilt);
    const WeaponHold& hold = weaponHold(a.weapon);
    Vec3 left = lerp(Vec3{8.0f, -1.8f, -0.6f}, hold.mag + hold.magTravel * p.reload.magOut, p.reload.hand);
    left = lerp(left, {2.5f - 3.0f * p.reload.bolt, 2.6f, -1.2f}, p.reload.action);
    Vec3 grip[2] = {p.weapon.transformPoint(left), p.weapon.transformPoint({-0.5f, -4.0f, 0.3f})};
    if (grenade) {  // one hand carries it in front of the chest, the other hangs loose
        grip[0] = {neck.x + 5.0f + a.fwd * std::cos(a.phase) * 5.0f, neck.y - 19.0f, -10.5f};
        grip[1] = {neck.x + 10.5f, neck.y - 12.0f + breath * 0.25f, 6.5f};
    }
    float elbowOut = 0;
    if (a.throwMs > 0) {
        // right hand: off the grip, up behind the head, over the top, down across the body, back
        Mat4 view = Mat4::translate(neck) * Mat4::rotateZ(pitch * 0.5f);
        const Vec3 cocked = view.transformPoint({-6.0f, 16.5f, 11.0f}), front = view.transformPoint({13.5f, 11.5f, 7.0f}),
                   through = view.transformPoint({13.5f, -11.0f, 1.0f});
        Vec3 hand = lerp(grip[1], cocked, th.raise);
        if (th.swing > 0) hand = th.swing < 0.6f ? lerp(cocked, front, th.swing / 0.6f) : lerp(front, through, (th.swing - 0.6f) / 0.4f);
        grip[1] = lerp(hand, grip[1], th.recover);
        elbowOut = th.raise * (1.0f - th.swing);
    }
    for (int i = 0; i < 2; ++i) {
        float s = i ? 1.0f : -1.0f;
        Vec3 shoulder = p.torso.transformPoint({0, kShoulderY, s * kShoulderZ});
        Vec3 pole{-0.25f, -1.0f, s * 0.7f};
        if (i) pole = lerp(pole, {0.1f, -0.1f, 1.0f}, elbowOut);
        pole = normalize(pole);
        Joint j = reach(shoulder, grip[i], kUpperArm, kForeArm, pole);
        p.upperArm[i] = limbTransform(shoulder, j.mid, {1, 0.2f, 0});
        p.foreArm[i] = limbTransform(j.mid, j.end, {0.2f, 1, 0});
    }
    p.holdsGrenade = grenade && (a.throwMs < kThrowReleaseMs || a.throwMs > kThrowTotalMs - 90.0f);
    p.grenade = p.foreArm[1] * Mat4::translate({0.6f, -kForeArm - 2.2f, 0}) * Mat4::rotateX(180) * Mat4::scale({1.3f, 1.3f, 1.3f});
    return p;
}

}  // namespace da
