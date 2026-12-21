#include "renderer/models.h"

#include "assets/player_rig.h"
#include "core/fs.h"
#include "core/log.h"

namespace da {

namespace {
const Vec3 kGunDark{0.15f, 0.15f, 0.16f}, kGunMetal{0.25f, 0.26f, 0.25f}, kWood{0.39f, 0.24f, 0.12f};

// Machined block: edges cut and worn bright.
void block(MeshBuilder& m, const Vec3& mn, const Vec3& mx) {
    Vec3 d = mx - mn;
    m.bevelBox(mn, mx, std::min(0.28f, 0.2f * std::min(d.x, std::min(d.y, d.z))), 1.45f);
}

// Curved magazine assembled from descending stamped segments.
void magazine(MeshBuilder& m, float x, float y, int segments, float lean) {
    for (int i = 0; i < segments; ++i) block(m, {x + i * lean, y - (i + 1) * 1.7f, -1.2f}, {x + i * lean + 3.2f, y - i * 1.7f, 1.2f});
}

void buildWeapon(int w, MeshBuilder& m) {
    // origin at the grip, barrel along +X, the shooter's left on -Z
    m.setColor(kGunDark);
    block(m, {-2, -7, -1.4f}, {1, -2, 1.4f});  // grip
    if (w != WP_LAUNCHER) {  // trigger and guard
        block(m, {1.0f, -3.9f, -0.35f}, {3.2f, -3.5f, 0.35f});
        block(m, {2.9f, -3.9f, -0.35f}, {3.3f, -1.8f, 0.35f});
        m.setColor(kGunMetal);
        block(m, {1.7f, -3.1f, -0.2f}, {2.1f, -1.8f, 0.2f});
        m.setColor(kGunDark);
    }
    switch (w) {
        case WP_NOISE: {  // DROPOUT: compact carbine under a large open reflex sight
            m.setColor(kGunMetal);
            block(m, {-6, -2, -1.8f}, {9, 2.6f, 1.8f});
            m.setColor({0.19f, 0.2f, 0.2f});
            block(m, {9, -1.3f, -1.5f}, {16, 2.1f, 1.5f});  // handguard
            m.setColor(kGunDark);
            for (int i = 0; i < 3; ++i) block(m, {10.0f + i * 2.0f, 0.0f, -1.65f}, {11.0f + i * 2.0f, 1.0f, 1.65f});  // vents
            m.cylinderX({16, 0.8f, 0}, 0.6f, 3, 16);
            m.cylinderX({18, 0.8f, 0}, 1.0f, 3, 16);
            block(m, {-11, 0.2f, -0.8f}, {-6, 1.6f, 0.8f});  // skeleton stock
            block(m, {-12.5f, -4.0f, -1.2f}, {-11, 2.4f, 1.2f});
            m.setColor({0.3f, 1.0f, 0.4f}, 0.5f);
            block(m, {3, 0.6f, -1.9f}, {5.4f, 1.3f, -1.8f});  // status lamp, left side only
            // reflex sight: riser, then a thin ring around a clear aperture
            m.setColor({0.09f, 0.09f, 0.1f});
            block(m, {-4, 2.6f, -0.9f}, {8, 3.1f, 0.9f});
            block(m, {kReflexCenter.x - 1.4f, 3.1f, -0.8f}, {kReflexCenter.x + 1.4f, kReflexCenter.y - kReflexRadius, 0.8f});
            constexpr int seg = 32;
            for (int i = 0; i < seg; ++i) {
                m.setTransform(Mat4::translate(kReflexCenter) * Mat4::rotateX((i + 0.5f) * 360.0f / seg));
                block(m, {-0.7f, kReflexRadius, -0.39f}, {0.7f, kReflexRadius + 0.18f, 0.39f});
            }
            m.setTransform(Mat4::identity());
            break;
        }
        case WP_LAUNCHER:  // BLACKOUT
            m.setColor({0.55f, 0.45f, 0.15f});
            m.cylinderX({-10, 1, 0}, 4.0f, 24, 16);
            m.setColor({0.1f, 0.1f, 0.1f});
            m.cylinderX({14, 1, 0}, 4.6f, 3, 16, 6.5f);  // flared muzzle "dish"
            m.setColor({1.0f, 0.4f, 0.1f}, 0.5f);
            m.cylinderX({4, 1, 0}, 4.3f, 1.2f, 16);       // glowing band
            // optical sight on a bracket at the left of the tube
            m.setColor(kGunDark);
            block(m, {-4.5f, 3.2f, -2.6f}, {-3.0f, 6.6f, -1.2f});
            block(m, {1.0f, 3.2f, -2.6f}, {2.5f, 6.6f, -1.2f});
            block(m, {-5.0f, 6.4f, -4.6f}, {3.0f, 6.9f, -2.6f});
            m.setColor({0.09f, 0.09f, 0.1f});
            m.cylinderX({kLauncherEyepiece.x, kLauncherEyepiece.y, kLauncherEyepiece.z}, 1.4f, 2.5f, 20, 1.0f);
            m.cylinderX({kLauncherEyepiece.x + 2.5f, kLauncherEyepiece.y, kLauncherEyepiece.z}, 1.0f, 7.5f, 20);
            m.cylinderX({kLauncherEyepiece.x + 10.0f, kLauncherEyepiece.y, kLauncherEyepiece.z}, 1.0f, 2.0f, 20, 1.5f);
            m.cylinderX({kLauncherEyepiece.x + 12.0f, kLauncherEyepiece.y, kLauncherEyepiece.z}, 1.5f, 1.5f, 20);
            m.setColor({0.35f, 0.5f, 0.62f});
            m.cylinderX({kLauncherEyepiece.x + 13.5f, kLauncherEyepiece.y, kLauncherEyepiece.z}, 1.3f, 0.05f, 20);
            break;
        case WP_SNIPER: {  // SIGNOFF: long bolt-action rifle with a telescopic sight
            m.setColor({0.24f, 0.27f, 0.22f});
            block(m, {-9, -1.6f, -1.6f}, {14, 1.6f, 1.6f});   // one-piece stock
            block(m, {-18, -2.6f, -1.4f}, {-9, 1.4f, 1.4f});  // butt
            block(m, {-15, 1.4f, -1.1f}, {-10, 2.5f, 1.1f});  // cheek rest
            m.setColor(kGunDark);
            block(m, {-19, -3.0f, -1.5f}, {-18, 1.8f, 1.5f}); // pad
            m.setColor(kGunMetal);
            block(m, {-6, 1.6f, -1.2f}, {8, 2.8f, 1.2f});     // action
            m.cylinderX({8, 0.9f, 0}, 0.8f, 27, 16, 0.6f);
            m.setColor(kGunDark);
            block(m, {35, -0.2f, -1.1f}, {37, 2.0f, 1.1f});   // two-chamber brake
            block(m, {37.6f, -0.2f, -1.1f}, {39, 2.0f, 1.1f});
            m.cylinderX({35, 0.9f, 0}, 0.6f, 4, 16);
            // scope: mounts, tube, bells, turrets
            block(m, {-1.6f, 2.8f, -0.6f}, {-0.4f, 4.8f, 0.6f});
            block(m, {5.0f, 2.8f, -0.6f}, {6.2f, 4.8f, 0.6f});
            m.setColor({0.08f, 0.08f, 0.09f});
            m.cylinderX({kScopeEyepiece.x, kScopeEyepiece.y, 0}, 1.3f, 3, 20, 0.85f);
            m.cylinderX({-1, kScopeEyepiece.y, 0}, 0.85f, 8, 20);
            m.cylinderX({7, kScopeEyepiece.y, 0}, 0.85f, 2, 20, 1.6f);
            m.cylinderX({9, kScopeEyepiece.y, 0}, 1.6f, 3, 20);
            m.cylinder({2.2f, kScopeEyepiece.y + 0.6f, 0}, 0.6f, 1.0f, 16);
            block(m, {1.6f, kScopeEyepiece.y - 0.6f, 0.6f}, {2.8f, kScopeEyepiece.y + 0.6f, 1.7f});
            m.setColor({0.35f, 0.5f, 0.62f});
            m.cylinderX({12.0f, kScopeEyepiece.y, 0}, 1.4f, 0.05f, 20);  // coated objective
            break;
        }
        case WP_STATIC_RIFLE:  // HARDLINE: full-length rifle with wood furniture
            m.setColor(kGunMetal);
            block(m, {-6, -1.8f, -1.8f}, {9, 2.4f, 1.8f});
            block(m, {-5, 2.4f, -1.3f}, {8, 3.1f, 1.3f});       // ribbed top cover
            m.setColor(kWood);
            block(m, {-12, -1.6f, -1.3f}, {-6, 1.6f, 1.3f});    // stock, dropping toward the butt
            block(m, {-19, -3.4f, -1.4f}, {-12, 1.0f, 1.4f});
            block(m, {9, -1.2f, -1.7f}, {18, 1.0f, 1.7f});      // handguard
            block(m, {9.5f, 1.6f, -1.2f}, {17, 3.0f, 1.2f});    // upper guard over the gas tube
            m.setColor(kGunDark);
            m.cylinderX({18, 0.9f, 0}, 0.75f, 11, 16);
            m.cylinderX({29, 0.9f, 0}, 1.1f, 3, 16, 0.9f);    // brake
            m.cylinderX({17, 2.3f, 0}, 0.6f, 6, 16);
            // iron sights: a post between two guard ears at the muzzle, a notched leaf on the cover
            block(m, {24.4f, 1.2f, -0.9f}, {25.6f, 2.6f, 0.9f});
            block(m, {24.75f, 2.4f, -0.2f}, {25.25f, kHardlineRear.y, 0.2f});
            for (float z : {-1.0f, 0.65f}) block(m, {24.4f, 2.4f, z}, {25.6f, kHardlineRear.y + 0.35f, z + 0.35f});
            block(m, {6.8f, 3.1f, -1.1f}, {8.4f, 3.9f, 1.1f});
            for (float z : {-1.1f, 0.32f}) block(m, {7.1f, 3.8f, z}, {8.1f, kHardlineRear.y, z + 0.78f});
            break;
        default:  // CROSSTALK: stubby automatic, folding wire stock, twin-tone furniture
            m.setColor({0.2f, 0.21f, 0.23f});
            block(m, {-5, -1.8f, -1.9f}, {8, 2.8f, 1.9f});
            m.setColor({0.42f, 0.2f, 0.12f});
            block(m, {8, -1.6f, -1.8f}, {13.5f, 2.0f, 1.8f});
            m.setColor(kGunDark);
            m.cylinderX({13.5f, 0.9f, 0}, 0.8f, 3.5f, 16);
            m.cylinderX({16, 0.9f, 0}, 1.5f, 4, 16, 1.1f);    // booster cone
            block(m, {-12, 1.4f, -1.5f}, {-5, 2.0f, -1.0f});    // wire stock
            block(m, {-12, 1.4f, 1.0f}, {-5, 2.0f, 1.5f});
            block(m, {-12.6f, -3.0f, -1.5f}, {-12, 2.0f, 1.5f});
            block(m, {9, -5.4f, -0.9f}, {11, -1.6f, 0.9f});     // foregrip
            // iron sights
            block(m, {11.6f, 2.0f, -0.8f}, {12.6f, 2.8f, 0.8f});
            block(m, {11.9f, 2.6f, -0.2f}, {12.3f, kCrosstalkRear.y, 0.2f});
            for (float z : {-0.9f, 0.6f}) block(m, {11.6f, 2.6f, z}, {12.6f, kCrosstalkRear.y + 0.3f, z + 0.3f});
            block(m, {-3.6f, 2.8f, -1.0f}, {-2.4f, 3.3f, 1.0f});
            for (float z : {-1.0f, 0.3f}) block(m, {-3.5f, 3.2f, z}, {-2.5f, kCrosstalkRear.y, z + 0.7f});
            break;
    }
    m.setTransform(Mat4::identity());
    if (w == WP_NOISE || w == WP_STATIC_RIFLE || w == WP_CUTTER) {  // ejection port, right side
        m.setColor({0.07f, 0.07f, 0.08f});
        m.box({1.0f, 0.5f, 1.8f}, {4.6f, 1.7f, 1.93f});
    }
    m.smooth(35);
}

// The part that leaves the weapon in a reload, modeled in place.
void buildMagazine(int w, MeshBuilder& m) {
    m.setColor(kGunDark);
    switch (w) {
        case WP_NOISE: magazine(m, 2.6f, -2, 3, 0.35f); break;
        case WP_LAUNCHER:  // a shell; loaded, it sits inside the tube
            m.setColor({0.36f, 0.38f, 0.3f});
            m.cylinderX({-8, 1, 0}, 2.9f, 7, 20);
            m.cylinderX({-1, 1, 0}, 2.9f, 3.5f, 20, 0.8f);
            m.setColor({0.85f, 0.45f, 0.12f});
            m.cylinderX({-3, 1, 0}, 3.0f, 0.8f, 20);
            break;
        case WP_SNIPER: block(m, {1.5f, -4.2f, -1.0f}, {5.5f, -1.2f, 1.0f}); break;
        case WP_STATIC_RIFLE: magazine(m, 2.6f, -1.8f, 5, 0.6f); break;
        default: magazine(m, 2.4f, -1.8f, 4, 0.15f); break;
    }
    m.smooth(35);
}

// ---------------------------------------------------------------- character
const Vec3 kSuit{0.30f, 0.31f, 0.36f}, kSuitDark{0.21f, 0.22f, 0.26f}, kShirt{0.78f, 0.77f, 0.72f};
const Vec3 kSkin{0.74f, 0.55f, 0.43f}, kStubble{0.47f, 0.37f, 0.31f}, kHair{0.13f, 0.10f, 0.08f};
const Vec3 kBlack{0.05f, 0.05f, 0.06f};

// Horizontal cross-section: front and back reach (x) and half width (z).
struct Ring {
    float y, front, back, half;
};

// Skins a stack of cross-sections. `color(center, normal)` picks the color of each facet.
template <class F>
void loft(MeshBuilder& m, const std::vector<Ring>& coarse, int seg, float squareness, F color) {
    // rounds the outline between the given sections without ever leaving their range
    std::vector<Ring> rings;
    constexpr int kSteps = 3;
    for (size_t k = 0; k + 1 < coarse.size(); ++k) {
        const Ring &p = coarse[k ? k - 1 : 0], &a = coarse[k], &b = coarse[k + 1], &n = coarse[std::min(k + 2, coarse.size() - 1)];
        for (int i = 0; i < kSteps; ++i) {
            float t = (float)i / kSteps;
            auto mix = [&](float v0, float v1, float v2, float v3) {
                float v = 0.5f * (2 * v1 + (v2 - v0) * t + (2 * v0 - 5 * v1 + 4 * v2 - v3) * t * t + (3 * v1 - v0 - 3 * v2 + v3) * t * t * t);
                return clampf(v, std::min(v1, v2), std::max(v1, v2));
            };
            rings.push_back({lerpf(a.y, b.y, t), mix(p.front, a.front, b.front, n.front), mix(p.back, a.back, b.back, n.back),
                             mix(p.half, a.half, b.half, n.half)});
        }
    }
    rings.push_back(coarse.back());
    auto at = [&](const Ring& r, int i) {
        float a = 2.0f * kPi * (i + 0.5f) / seg, c = std::cos(a), s = std::sin(a);
        auto sq = [&](float v) { return std::copysign(std::pow(std::fabs(v), squareness), v); };
        float mid = (r.front + r.back) * 0.5f, reach = (r.front - r.back) * 0.5f;
        return Vec3{mid + reach * sq(c), r.y, r.half * sq(s)};
    };
    for (size_t k = 0; k + 1 < rings.size(); ++k)
        for (int i = 0; i < seg; ++i) {
            Vec3 a = at(rings[k], i), b = at(rings[k], i + 1), c = at(rings[k + 1], i + 1), d = at(rings[k + 1], i);
            m.setColor(color((a + b + c + d) * 0.25f, normalize(cross(d - a, b - a))));
            m.quad(a, d, c, b);
        }
    for (int end = 0; end < 2; ++end) {
        const Ring& r = end ? rings.back() : rings.front();
        Vec3 mid{(r.front + r.back) * 0.5f, r.y, 0};
        m.setColor(color(mid, {0, end ? 1.0f : -1.0f, 0}));
        for (int i = 0; i < seg; ++i) {
            if (end) m.tri(mid, at(r, i + 1), at(r, i));
            else m.tri(mid, at(r, i), at(r, i + 1));
        }
    }
}

// Cloth details are single facets seen from either side.
void flap(MeshBuilder& m, const Vec3& a, const Vec3& b, const Vec3& c) {
    m.tri(a, b, c);
    m.tri(a, c, b);
}

void buildHead(MeshBuilder& m) {
    m.setColor(kSkin);
    m.cylinder({-0.8f, 43.5f, 0}, 2.5f, 5.5f, 16, false);
    // chin, jaw, mouth, cheekbones, eye line, brow, forehead, crown
    const std::vector<Ring> skull = {{46.6f, 3.9f, -0.6f, 1.7f}, {47.5f, 4.9f, -1.6f, 2.5f}, {49.2f, 4.8f, -3.4f, 3.5f},
                                     {51.0f, 4.7f, -4.9f, 4.1f}, {52.5f, 4.9f, -5.4f, 4.6f}, {53.9f, 4.3f, -5.6f, 4.4f},
                                     {55.0f, 4.9f, -5.6f, 4.4f}, {56.8f, 4.3f, -5.3f, 4.2f}, {58.1f, 2.6f, -4.1f, 3.2f},
                                     {58.9f, 0.4f, -2.0f, 1.5f}};
    loft(m, skull, 28, 0.86f, [](const Vec3& p, const Vec3&) {
        bool hair = p.y > 57.2f || (p.y > 55.6f && p.x < 3.2f) || (p.y > 50.6f && p.x < -1.6f) || (p.y > 53.4f && p.x < -0.2f);
        if (hair) return kHair;
        // a day of beard: jaw, chin and upper lip
        return p.y < 51.2f && p.x > -2.6f ? kStubble : kSkin;
    });
    // swept fringe
    m.setColor(kHair);
    flap(m, {4.5f, 56.4f, -3.4f}, {4.7f, 57.2f, 2.6f}, {1.8f, 58.9f, -0.4f});
    // nose: bridge to tip
    m.setColor(kSkin);
    Vec3 bridge{4.6f, 54.2f, 0}, tip{6.5f, 51.5f, 0}, nl{4.6f, 51.0f, -1.0f}, nr{4.6f, 51.0f, 1.0f};
    flap(m, bridge, nl, tip);
    flap(m, bridge, tip, nr);
    flap(m, tip, nl, nr);
    // mouth
    m.setColor({0.40f, 0.22f, 0.19f});
    m.box({4.55f, 49.35f, -1.2f}, {4.95f, 49.7f, 1.2f});
    // ears
    m.setColor(kSkin);
    for (float s : {-1.0f, 1.0f}) m.bevelBox({-1.5f, 51.6f, s > 0 ? 4.1f : -5.0f}, {0.2f, 54.4f, s > 0 ? 5.0f : -4.1f}, 0.35f);
    // sunglasses: two wrapped lenses, bridge and temples
    for (float s : {-1.0f, 1.0f}) {
        auto z = [&](float v) { return s * v; };
        Vec3 a{5.45f, 52.1f, z(0.7f)}, b{4.75f, 52.3f, z(3.9f)}, c{4.6f, 54.8f, z(4.3f)}, d{5.5f, 54.9f, z(0.5f)};
        m.setColor(kBlack);
        flap(m, a, b, c);
        flap(m, a, c, d);
        m.setColor({0.42f, 0.5f, 0.58f});  // sky reflected along the upper rim
        Vec3 e{5.50f, 54.3f, z(0.9f)}, f{4.95f, 54.2f, z(2.9f)}, g{4.95f, 53.8f, z(2.9f)};
        flap(m, e, f, g);
        m.setColor(kBlack);
        m.box({-0.8f, 53.9f, std::min(z(4.35f), z(4.75f))}, {4.6f, 54.5f, std::max(z(4.35f), z(4.75f))});
    }
    m.box({5.0f, 54.0f, -0.7f}, {5.5f, 54.5f, 0.7f});
}

void buildTorso(MeshBuilder& m) {
    // jacket: flared hem, waist, chest, shoulders, collar
    const std::vector<Ring> jacket = {{23.0f, 5.2f, -5.4f, 7.6f}, {27.0f, 4.8f, -5.0f, 7.0f}, {32.0f, 4.7f, -4.6f, 6.7f},
                                      {38.0f, 5.4f, -5.0f, 8.4f}, {42.0f, 5.2f, -5.0f, 9.4f}, {44.6f, 3.6f, -4.2f, 8.0f},
                                      {46.0f, 2.2f, -3.2f, 3.6f}};
    loft(m, jacket, 28, 0.72f, [](const Vec3& p, const Vec3&) { return p.y < 25.0f ? kSuitDark : kSuit; });
    // shirt front in the jacket opening
    m.setColor(kShirt);
    flap(m, {5.45f, 42.4f, -3.0f}, {5.45f, 42.4f, 3.0f}, {5.55f, 33.0f, 0});
    flap(m, {5.45f, 42.4f, -3.0f}, {5.45f, 42.4f, 3.0f}, {3.2f, 46.2f, 2.2f});
    flap(m, {5.45f, 42.4f, -3.0f}, {3.2f, 46.2f, 2.2f}, {3.2f, 46.2f, -2.2f});
    m.box({-3.0f, 45.4f, -3.0f}, {2.6f, 47.0f, 3.0f});  // collar
    // lapels
    m.setColor(kSuitDark);
    for (float s : {-1.0f, 1.0f}) {
        flap(m, {5.65f, 42.8f, s * 2.6f}, {5.4f, 41.2f, s * 5.4f}, {5.75f, 33.0f, s * 0.2f});
        flap(m, {5.65f, 42.8f, s * 2.6f}, {5.4f, 41.2f, s * 5.4f}, {3.6f, 45.6f, s * 3.4f});
    }
    m.box({4.9f, 31.0f, -0.4f}, {5.3f, 31.8f, 0.4f});  // button
    // Tie, pocket square and the mic pack on the back carry the player's color.
    m.setColor({0.8f, 0.1f, 0.1f}, 0.5f);
    m.quad({5.75f, 42.6f, 0.8f}, {5.75f, 42.6f, -0.8f}, {4.5f, 44.6f, -0.9f}, {4.5f, 44.6f, 0.9f});  // knot
    m.quad({5.85f, 35.4f, 1.1f}, {5.85f, 35.4f, -1.1f}, {5.75f, 42.6f, -0.6f}, {5.75f, 42.6f, 0.6f});
    flap(m, {5.85f, 35.4f, 1.1f}, {5.85f, 35.4f, -1.1f}, {5.85f, 33.6f, 0});
    m.box({5.0f, 39.6f, -6.0f}, {5.6f, 40.6f, -4.2f});
    m.box({-5.9f, 29.4f, -1.2f}, {-5.2f, 31.6f, 1.2f});
}

void buildThigh(MeshBuilder& m) {
    m.setColor(kSuitDark);
    m.cylinder({0, -rig::kThigh, 0}, 2.7f, rig::kThigh + 1.0f, 16, true, 3.7f);
    m.sphere({0, -rig::kThigh, 0}, 2.75f, 8, 16);  // knee
}

void buildShin(MeshBuilder& m) {
    m.setColor(kSuitDark);
    m.cylinder({0, -rig::kShin, 0}, 2.5f, rig::kShin, 16, true, 2.7f);
    m.setColor(kBlack);
    float sole = -rig::kShin - rig::kAnkle;
    loft(m, {{sole, 6.8f, -3.0f, 2.2f}, {sole + 1.3f, 6.6f, -3.0f, 2.2f}, {sole + 2.9f, 2.4f, -2.6f, 1.9f}}, 20, 0.8f,
         [](const Vec3&, const Vec3&) { return Vec3{0.09f, 0.07f, 0.06f}; });
}

void buildUpperArm(MeshBuilder& m) {
    m.setColor(kSuit);
    m.sphere({0, -0.4f, 0}, 3.0f, 8, 16);
    m.cylinder({0, -rig::kUpperArm, 0}, 2.1f, rig::kUpperArm - 0.4f, 16, true, 2.9f);
    m.sphere({0, -rig::kUpperArm, 0}, 2.15f, 8, 16);  // elbow
}

// Rounded limb segment from a (radius ra) to b (radius rb).
void capsule(MeshBuilder& m, const Vec3& a, const Vec3& b, float ra, float rb, int seg = 12, int rings = 6) {
    const Vec3 d = b - a;
    const float len = length(d);
    if (len < 1e-4f) return;
    const Vec3 side = std::fabs(d.z) < 0.9f * len ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    m.setTransform(limbTransform(b, a, cross(d, side)));
    m.cylinder({0, -len, 0}, ra, len, seg, false, rb);
    m.sphere({0, -len, 0}, ra, rings, seg);
    m.sphere({0, 0, 0}, rb, rings, seg);
    m.setTransform(Mat4::identity());
}

// How a hand closes: finger joint angles (degrees, toward the palm) and the thumb's three points.
struct HandPose {
    float curl[3];
    Vec3 thumb[3];
};
const HandPose kGripHand{{40, 100, 150}, {{-1.2f, -10.6f, -1.85f}, {-2.0f, -11.3f, -1.65f}, {-2.45f, -11.85f, -1.0f}}};
const HandPose kGrenadeHand{{20, 72, 108}, {{-1.3f, -10.3f, -1.75f}, {-2.2f, -10.55f, -1.75f}, {-2.85f, -10.6f, -1.45f}}};
const HandPose kOpenHand{{12, 22, 16}, {{-0.9f, -10.6f, -1.95f}, {-1.3f, -11.5f, -2.15f}, {-1.55f, -12.2f, -2.25f}}};
constexpr Vec3 kGrenadeInHand{-1.95f, -11.35f, -0.1f};

// Sleeve, cuff and a right hand: palm toward -x, fingers toward -y, thumb on the -z side.
// `low`: the same hand with far fewer triangles, for other players seen from a distance.
void buildArm(MeshBuilder& m, const HandPose& pose, bool low = false) {
    const int seg = low ? 6 : 12, rings = low ? 3 : 6;
    m.setColor(kSuit);
    m.cylinder({0, -8.0f, 0}, 1.8f, 8.0f, 16, true, 2.1f);
    m.setColor(kShirt);
    m.cylinder({0, -8.7f, 0}, 1.55f, 0.8f, 16);
    const Vec3 skin = kSkin, knuckle = kSkin * 0.92f;
    m.setColor(skin);
    m.cylinder({0.05f, -9.7f, -0.05f}, 1.2f, 1.1f, 16, false, 1.3f);  // wrist
    m.bevelBox({-0.6f, -11.75f, -1.6f}, {0.75f, -9.3f, 1.5f}, 0.55f);  // palm
    m.sphere({-0.55f, -10.0f, -1.2f}, 0.75f, rings, seg);                // ball of the thumb
    const float zs[4] = {-1.12f, -0.37f, 0.38f, 1.1f};
    const float lens[4][3] = {{1.45f, 0.95f, 0.75f}, {1.6f, 1.05f, 0.8f}, {1.5f, 1.0f, 0.75f}, {1.15f, 0.8f, 0.62f}};
    const float rad[4] = {0.37f, 0.38f, 0.36f, 0.31f};
    for (int f = 0; f < 4; ++f) {
        Vec3 p{0.08f, f == 3 ? -11.35f : -11.55f, zs[f]};
        if (!low) {
            m.setColor(knuckle);
            m.sphere(p, rad[f] * 1.08f, rings, seg);
            m.setColor(skin);
        }
        float r = rad[f];
        for (int k = 0; k < 3; ++k) {
            const float t = pose.curl[k] * kDeg2Rad;
            Vec3 q = p + Vec3{-std::sin(t), -std::cos(t), 0} * lens[f][k];
            capsule(m, p, q, r, r * 0.9f, seg, rings);
            if (k == 2 && !low) {  // nail on the back of the tip
                m.setColor({0.86f, 0.68f, 0.6f});
                m.sphere(q + Vec3{std::cos(t), -std::sin(t), 0} * (r * 0.45f), r * 0.55f, 4, 8);
                m.setColor(skin);
            }
            p = q;
            r *= 0.9f;
        }
    }
    Vec3 p{-0.3f, -9.75f, -1.45f};
    float r = 0.44f;
    for (const Vec3& q : pose.thumb) {
        capsule(m, p, q, r, r * 0.9f, seg, rings);
        p = q;
        r *= 0.9f;
    }
}

void buildForearm(MeshBuilder& m) { buildArm(m, kGripHand); }
}  // namespace

ModelId ModelLibrary::itemModel(int item) {
    switch (item) {
        case IT_HEALTH: return MDL_ITEM_HEALTH;
        case IT_MEGA: return MDL_ITEM_MEGA;
        case IT_ARMOR: return MDL_ITEM_ARMOR;
        case IT_SHARD: return MDL_ITEM_SHARD;
        case IT_LAUNCHER: return MDL_WEAPON_MORTAR;
        case IT_SNIPER: return MDL_WEAPON_SNIPER;
        case IT_STATIC_RIFLE: return MDL_WEAPON_STATIC;
        case IT_SHORTWAVE_CARBINE: return MDL_WEAPON_SHORTWAVE;
        case IT_GRENADES: return MDL_GRENADE;
        default: return MDL_ITEM_AMMO;
    }
}

void ModelLibrary::build() {
    MeshBuilder m;
    // ---- player: a contestant in a suit and sunglasses, one mesh per bone (see assets/player_rig.h)
    const std::pair<ModelId, void (*)(MeshBuilder&)> body[] = {
        {MDL_TORSO, buildTorso}, {MDL_HEAD, buildHead},          {MDL_THIGH, buildThigh},
        {MDL_SHIN, buildShin},   {MDL_UPPER_ARM, buildUpperArm}, {MDL_FOREARM, buildForearm}};
    for (auto& [id, make] : body) {
        m = MeshBuilder{};
        make(m);
        m.smooth(50);
        models_[id].upload(m);
    }

    for (int w = 0; w < WP_GRENADE; ++w) {
        m = MeshBuilder{};
        buildWeapon(w, m);
        models_[MDL_WEAPON_NOISE + w].upload(m);
        m = MeshBuilder{};
        buildMagazine(w, m);
        models_[MDL_MAG_NOISE + w].upload(m);
    }
    // Clear coated glass, drawn blended inside the reflex ring.
    m = MeshBuilder{};
    m.setColor({0.45f, 0.75f, 0.85f});
    constexpr int lensSegments = 32;
    constexpr float lensRadius = kReflexRadius;
    for (int i = 0; i < lensSegments; ++i) {
        float a0 = 2.0f * kPi * i / lensSegments;
        float a1 = 2.0f * kPi * (i + 1) / lensSegments;
        Vec3 center{0, 0, 0};
        Vec3 p0{0, std::cos(a0) * lensRadius, std::sin(a0) * lensRadius};
        Vec3 p1{0, std::cos(a1) * lensRadius, std::sin(a1) * lensRadius};
        m.tri(center, p1, p0);
    }
    models_[MDL_WEAPON_REFLEX_LENS].upload(m);
    m = MeshBuilder{};
    for (int i = 0; i < 5; ++i) {  // star of tongues around a hot core
        m.setTransform(Mat4::rotateX(i * 72.0f));
        m.setColor({1.0f, 0.55f, 0.12f}, 0.5f);
        flap(m, {0, 0.2f, -0.7f}, {0, 0.2f, 0.7f}, {3.0f + (i % 2) * 1.5f, 3.4f - (i % 2) * 0.8f, 0});
        m.setColor({1.0f, 0.9f, 0.55f}, 0.5f);
        flap(m, {0, 0.5f, -0.5f}, {0, 0.5f, 0.5f}, {9.0f, 0.2f, 0});
    }
    m.setTransform(Mat4::identity());
    models_[MDL_MUZZLE_FLASH].upload(m);
    m = MeshBuilder{};
    m.setColor({0.11f, 0.12f, 0.12f});
    m.box({-2, -0.6f, -1.2f}, {2.5f, 0.6f, 1.2f});
    m.setColor({0.3f, 0.31f, 0.29f});
    m.box({1.5f, -0.2f, -1.6f}, {4.5f, 0.2f, -1.2f});
    models_[MDL_WEAPON_BOLT].upload(m);

    // ---- items (centered on origin, bob/rotation applied at render time)
    m = MeshBuilder{};
    m.setColor({0.5f, 1.0f, 0.4f}, 0.5f);
    m.cylinder({0, 0, 0}, 5, 16, 8);
    m.setColor({0.85f, 0.85f, 0.8f});
    m.cylinder({0, 16, 0}, 3, 4, 8);
    m.box({-6, -2, -6}, {6, 0, 6});
    models_[MDL_ITEM_HEALTH].upload(m);

    m = MeshBuilder{};
    m.setColor({1.0f, 0.3f, 0.8f}, 0.5f);
    m.sphere({0, 12, 0}, 10, 5, 8);
    m.setColor({0.1f, 0.1f, 0.12f});
    m.cylinder({0, 3, 0}, 11, 2, 12, true);
    m.cylinder({0, 20, 0}, 11, 2, 12, true);
    models_[MDL_ITEM_MEGA].upload(m);

    m = MeshBuilder{};
    m.setColor({0.8f, 0.65f, 0.15f});
    m.box({-3, 0, -11}, {3, 22, 11});
    m.box({-3, 18, -14}, {3, 24, -6});
    m.box({-3, 18, 6}, {3, 24, 14});
    m.setColor({1.0f, 0.9f, 0.3f}, 0.5f);
    m.box({3, 8, -9}, {3.6f, 12, 9});
    models_[MDL_ITEM_ARMOR].upload(m);

    m = MeshBuilder{};
    m.setColor({0.9f, 0.8f, 0.3f}, 0.5f);
    m.setTransform(Mat4::translate({0, 8, 0}) * Mat4::rotateZ(45));
    m.box({-4, -4, -1}, {4, 4, 1});
    m.setTransform(Mat4::identity());
    models_[MDL_ITEM_SHARD].upload(m);

    m = MeshBuilder{};
    m.setColor({0.3f, 0.32f, 0.28f});
    m.box({-7, 0, -5}, {7, 10, 5});
    m.setColor({0.9f, 0.9f, 0.9f}, 0.5f);  // band tinted per ammo type in the shader
    m.box({-7.3f, 4, -5.3f}, {7.3f, 6, 5.3f});
    models_[MDL_ITEM_AMMO].upload(m);

    m = MeshBuilder{};
    m.setColor({0.4f, 0.38f, 0.3f});
    m.cylinderX({-8, 0, 0}, 2.2f, 12, 6, 1.0f);
    m.setColor({1.0f, 0.5f, 0.1f}, 0.5f);
    m.cylinderX({-10, 0, 0}, 2.4f, 2, 6);
    models_[MDL_ROCKET].upload(m);

    m = MeshBuilder{};  // fragmentation grenade, centered on its body
    m.setColor({0.25f, 0.29f, 0.16f});
    m.sphere({0, 0, 0}, 1.75f, 12, 20);
    m.setColor({0.18f, 0.21f, 0.12f});
    for (float y : {-0.75f, 0.0f, 0.75f}) m.cylinder({0, y - 0.14f, 0}, 1.82f - std::fabs(y) * 0.2f, 0.28f, 20);  // scored bands
    m.setColor({0.36f, 0.36f, 0.33f});
    m.cylinder({0, 1.5f, 0}, 0.75f, 0.9f, 16);                  // fuse
    block(m, {-0.35f, 2.2f, -0.35f}, {1.6f, 2.5f, 0.35f});        // safety lever
    block(m, {1.5f, -0.6f, -0.35f}, {1.95f, 2.5f, 0.35f});
    m.setColor({0.9f, 0.7f, 0.15f});
    m.cylinder({0, 1.35f, 0}, 1.15f, 0.2f, 20);                // marking
    m.smooth(40);
    models_[MDL_GRENADE].upload(m);
    // team armband: glows in the color the instance gives it
    m = MeshBuilder{};
    m.setColor({1, 1, 1}, 0.5f);
    m.cylinder({0, -rig::kUpperArm * 0.5f, 0}, 2.95f, rig::kUpperArm * 0.28f, 16);
    models_[MDL_ARMBAND].upload(m);
    // flag: pole, waving cloth, and the pad it stands on at home
    m = MeshBuilder{};
    m.setColor({0.22f, 0.22f, 0.24f});
    m.cylinder({0, 0, 0}, 0.6f, 66, 12);
    m.sphere({0, 66.5f, 0}, 1.1f, 6, 12);
    m.smooth(50);
    models_[MDL_FLAG_POLE].upload(m);
    m = MeshBuilder{};
    m.setColor({1, 1, 1}, 0.5f);
    {
        const int nx = 10, ny = 4;
        auto at = [](int i, int j) {
            float x = 0.6f + 23.0f * i / nx, y = 47.0f + 17.0f * j / ny;
            return Vec3{x, y - x * 0.06f, std::sin(x * 0.32f) * (x * 0.09f)};
        };
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < ny; ++j) {
                Vec3 a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1);
                m.quad(a, b, c, d);
                m.quad(d, c, b, a);
            }
    }
    models_[MDL_FLAG_CLOTH].upload(m);
    m = MeshBuilder{};
    m.setColor({0.2f, 0.2f, 0.22f});
    m.cylinder({0, 0, 0}, 16.0f, 1.2f, 32, true, 14.5f);
    m.setColor({1, 1, 1}, 0.5f);
    m.cylinder({0, 1.2f, 0}, 13.0f, 0.25f, 32, true, 12.0f);
    models_[MDL_FLAG_BASE].upload(m);
    m = MeshBuilder{};
    buildArm(m, kGripHand, true);
    m.smooth(50);
    models_[MDL_FOREARM_LOW].upload(m);
    for (auto [id, pose] : {std::pair<ModelId, const HandPose*>{MDL_FOREARM_GRENADE, &kGrenadeHand}, {MDL_FOREARM_OPEN, &kOpenHand}}) {
        m = MeshBuilder{};
        buildArm(m, *pose);
        m.smooth(50);
        models_[id].upload(m);
    }
    LOGI("model library built");
}

const GpuMesh* ModelLibrary::prop(const std::string& name) {
    auto it = props_.find(name);
    if (it != props_.end()) return it->second.get();
    MeshBuilder mb;
    std::string err;
    auto text = fsReadText(fsDataPath("assets/models/" + name + ".obj"));
    bool ok = text && loadObj(*text, mb, err);
    if (!ok) {
        LOGW("prop '%s': %s; using procedural fallback", name.c_str(), text ? err.c_str() : "missing obj");
        mb = MeshBuilder{};
        if (!buildProp(name, mb)) {
            props_[name] = nullptr;
            return nullptr;
        }
    }
    auto g = std::make_unique<GpuMesh>();
    g->upload(mb);
    const GpuMesh* raw = g.get();
    props_[name] = std::move(g);
    return raw;
}

void ModelLibrary::destroy() {
    for (auto& m : models_) m.destroy();
    props_.clear();
}

}  // namespace da

namespace da {
Vec3 ModelLibrary::grenadeInHand() { return kGrenadeInHand; }
}  // namespace da
