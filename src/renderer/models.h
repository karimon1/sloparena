// SLOPARENA - model library: procedural character/weapon/item meshes built at startup, plus the
// prop library loaded from OBJ files in assets/models (falls back to procedural generation).
#pragma once

#include <map>
#include <memory>
#include <string>

#include "gameplay/game_types.h"
#include "renderer/mesh.h"

namespace da {

// First-person optic geometry (weapon model space), shared with the viewmodel placement code.
constexpr Vec3 kReflexCenter{4.0f, 6.6f, 0.0f};
constexpr float kReflexRadius = 1.8f;
constexpr Vec3 kScopeEyepiece{-4.0f, 5.6f, 0.0f};
constexpr Vec3 kLauncherEyepiece{-7.0f, 8.0f, -3.6f};  // BLACKOUT's scope sits on the left of the tube
// Iron sights: the top of the rear ears and of the front post share this line.
constexpr Vec3 kHardlineRear{7.6f, 4.7f, 0.0f};
constexpr Vec3 kCrosstalkRear{-3.0f, 3.9f, 0.0f};

// What the eye lines up with when aiming down the sight, and how far behind it the eye sits.
struct WeaponSight {
    Vec3 point;
    float eyeDist;
    int overlay;  // 0 the weapon stays in view, 1 SIGNOFF scope, 2 BLACKOUT scope
};
inline const WeaponSight& weaponSight(int w) {
    static const WeaponSight s[WP_COUNT] = {
        {kReflexCenter, 9.5f, 0}, {kLauncherEyepiece, 5.0f, 2}, {kScopeEyepiece, 5.0f, 1},
        {kHardlineRear, 15.0f, 0}, {kCrosstalkRear, 14.0f, 0},     {{0, 0, 0}, 9.0f, 0},
    };
    return s[w < 0 || w >= WP_COUNT ? 0 : w];
}
// Barrel tip of each weapon model, indexed by Weapon.
constexpr Vec3 kMuzzle[WP_COUNT] = {{21, 0.8f, 0}, {17, 1, 0}, {39, 0.8f, 0}, {32, 0.9f, 0}, {20, 0.9f, 0}};

enum ModelId {
    MDL_TORSO = 0,
    MDL_HEAD,
    MDL_THIGH,
    MDL_SHIN,
    MDL_UPPER_ARM,
    MDL_FOREARM,
    MDL_WEAPON_NOISE,
    MDL_WEAPON_MORTAR,
    MDL_WEAPON_SNIPER,
    MDL_WEAPON_STATIC,
    MDL_WEAPON_SHORTWAVE,
    MDL_MAG_NOISE,  // magazines are separate so a reload can take them out; same order as the weapons
    MDL_MAG_MORTAR,
    MDL_MAG_SNIPER,
    MDL_MAG_STATIC,
    MDL_MAG_SHORTWAVE,
    MDL_WEAPON_REFLEX_LENS,
    MDL_MUZZLE_FLASH,
    MDL_WEAPON_BOLT,
    MDL_ITEM_HEALTH,
    MDL_ITEM_MEGA,
    MDL_ITEM_ARMOR,
    MDL_ITEM_SHARD,
    MDL_ITEM_AMMO,
    MDL_ROCKET,
    MDL_GRENADE,
    MDL_FOREARM_GRENADE,  // fingers around a grenade
    MDL_FOREARM_OPEN,     // just let go
    MDL_FOREARM_LOW,      // MDL_FOREARM with few triangles, for other players
    MDL_ARMBAND,          // team color on the upper arm
    MDL_FLAG_POLE,
    MDL_FLAG_CLOTH,       // tinted with the team color
    MDL_FLAG_BASE,
    MDL_COUNT
};

class ModelLibrary {
public:
    void build();
    void destroy();
    const GpuMesh& get(ModelId id) const { return models_[id]; }
    const GpuMesh* prop(const std::string& name);  // loads assets/models/<name>.obj on first use
    static ModelId weaponModel(int weapon) {
        return weapon == WP_GRENADE ? MDL_GRENADE : (ModelId)(MDL_WEAPON_NOISE + std::min(std::max(weapon, 0), WP_GRENADE - 1));
    }
    static Vec3 grenadeInHand();  // center of the grenade in MDL_FOREARM_GRENADE space
    static ModelId magModel(int weapon) { return (ModelId)(MDL_MAG_NOISE + std::min(std::max(weapon, 0), WP_GRENADE - 1)); }
    static ModelId itemModel(int item);

private:
    GpuMesh models_[MDL_COUNT];
    std::map<std::string, std::unique_ptr<GpuMesh>> props_;
};

}  // namespace da
