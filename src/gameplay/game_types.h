// SLOPARENA - shared gameplay constants: weapons, items, materials, match rules.
#pragma once

#include <cstdint>

namespace da {

constexpr int kMaxPlayers = 16;
constexpr int kMaxNameLen = 16;
constexpr uint16_t kProtocolVersion = 8;
constexpr uint16_t kDefaultPort = 27960;

// ---------------------------------------------------------------- weapons
enum Weapon : uint8_t {
    WP_NOISE = 0,        // DROPOUT: red-dot carbine, starting weapon
    WP_LAUNCHER = 1,     // BLACKOUT: splash projectile, enables mortar-jumps
    WP_SNIPER = 2,       // SIGNOFF: scoped bolt-action rifle
    WP_STATIC_RIFLE = 3, // HARDLINE: full-size automatic rifle
    WP_CUTTER = 4,       // CROSSTALK: compact, fast automatic
    WP_GRENADE = 5,      // hand grenade: hold fire to raise the arm, let go to throw
    WP_COUNT
};

struct WeaponDef {
    const char* name;
    int refireMs;
    int damage;         // body hit
    float headMul;      // headshot damage multiplier (hitscan)
    int maxAmmo;
    int startAmmo;
    int pickupAmmo;     // ammo granted by weapon pickup / ammo box
    float spread;       // radians (hitscan), fired from the hip
    float adsSpread;    // radians, fully aimed
    float range;
    float adsZoom;      // magnification when aiming down the sight, optic or iron sights; 1 = cannot aim
    int magSize;        // rounds per magazine; 0 = the weapon is not reloaded
    int reloadMs;
};

inline const WeaponDef& weaponDef(int w) {
    static const WeaponDef defs[WP_COUNT] = {
        {"DROPOUT", 100, 24, 2.5f, 200, 100, 50, 0.015f, 0.0020f, 4096.0f, 2.2f, 25, 1600},
        {"BLACKOUT", 800, 120, 1.0f, 24, 0, 8, 0.0f, 0.0f, 0.0f, 2.5f, 4, 2200},
        {"SIGNOFF", 1200, 95, 2.5f, 25, 0, 10, 0.045f, 0.0f, 8192.0f, 4.5f, 5, 2500},
        {"HARDLINE", 100, 32, 3.2f, 180, 0, 60, 0.012f, 0.0025f, 4096.0f, 1.5f, 30, 2000},
        {"CROSSTALK", 75, 20, 2.0f, 256, 0, 64, 0.021f, 0.0075f, 3072.0f, 1.35f, 32, 1700},
        {"GRENADE", 0, 130, 1.0f, 4, 2, 2, 0.0f, 0.0f, 0.0f, 1.0f, 0, 0},
    };
    return defs[w < 0 || w >= WP_COUNT ? 0 : w];
}
inline bool weaponHasOptic(int w) { return weaponDef(w).adsZoom > 1.0f; }

constexpr float kAimTimeMs = 180.0f;       // hip to fully aimed
constexpr float kCrouchSpread = 0.65f;     // spread while crouched on the ground
constexpr float kArmorAbsorb = 0.35f;      // share of body damage taken by armor while it lasts; the head is bare

// Ammunition is counted in total; the magazine holds a part of it. A reload tops the magazine up.
inline bool canReload(int w, int mag, int ammo) { return mag < weaponDef(w).magSize && ammo > mag; }
inline int fullMag(int w, int ammo) { return weaponDef(w).magSize < ammo ? weaponDef(w).magSize : ammo; }

// Next owned weapon from `current` in direction `dir` (+1/-1), wrapping around. Weapons missing
// from `mask` are skipped; returns `current` when nothing else is owned.
inline int cycleWeapon(int current, unsigned mask, int dir) {
    for (int i = 1; i < WP_COUNT; ++i) {
        int w = ((current + dir * i) % WP_COUNT + WP_COUNT) % WP_COUNT;
        if (mask & (1u << w)) return w;
    }
    return current;
}

constexpr float kRocketSpeed = 900.0f;
constexpr float kRocketSplashRadius = 120.0f;
constexpr int kRocketSplashDamage = 100;
constexpr float kRocketKnockback = 5.0f;     // velocity (u/s) per point of splash damage
constexpr float kSelfDamageScale = 0.5f;

// ---------------------------------------------------------------- hand grenades
// A weapon slot like the others; its ammunition is the number of grenades carried.
constexpr int kGrenadeFuseMs = 1900;           // counted from the release
constexpr float kGrenadeRadius = 2.5f;         // collision size
constexpr float kGrenadeGravity = 700.0f;
constexpr float kGrenadeSpeed = 820.0f, kGrenadeLift = 140.0f;
constexpr float kGrenadeSplashRadius = 220.0f;
constexpr int kGrenadeSplashDamage = 130;

// Throw timeline. The arm goes up and waits there while the button is held; letting go swings it
// forward and the grenade leaves the hand at kThrowReleaseMs.
constexpr float kThrowRaiseMs = 260.0f, kThrowReleaseMs = 340.0f, kThrowTotalMs = 700.0f;

// Advances a throw by one tick (`ms` 0 = idle). Returns true on the tick the grenade is released.
// Shared by the server and the client's prediction.
inline bool stepThrow(float& ms, bool held, bool canStart, float tickMs) {
    if (ms <= 0) {
        if (held && canStart) ms = tickMs;
        return false;
    }
    float before = ms;
    ms += tickMs;
    if (held && before <= kThrowRaiseMs && ms > kThrowRaiseMs) ms = kThrowRaiseMs;
    bool released = before < kThrowReleaseMs && ms >= kThrowReleaseMs;
    if (ms >= kThrowTotalMs) ms = 0;
    return released;
}

// ---------------------------------------------------------------- items
enum ItemType : uint8_t {
    IT_HEALTH = 0,     // +25 (to 100)
    IT_MEGA,           // +100 (to 200)
    IT_ARMOR,          // +50 armor
    IT_SHARD,          // +5 armor
    IT_LAUNCHER,
    IT_SNIPER,
    IT_AMMO_LAUNCHER,
    IT_AMMO_SNIPER,
    IT_AMMO_NOISE,
    IT_STATIC_RIFLE,
    IT_SHORTWAVE_CARBINE,
    IT_AMMO_STATIC,
    IT_AMMO_SHORTWAVE,
    IT_GRENADES,       // +2 (to 4)
    IT_COUNT
};

struct ItemDef {
    const char* mapName;
    const char* label;
    int respawnMs;
};

inline const ItemDef& itemDef(int t) {
    static const ItemDef defs[IT_COUNT] = {
        {"health", "VITAL FLUID", 20000},     {"mega", "MEGA DOSE", 35000},
        {"armor", "CORPORATE ARMOR", 25000},  {"shard", "PLATE", 15000},
        {"launcher", "BLACKOUT", 5000},  {"sniper", "SIGNOFF", 5000},
        {"ammo_launcher", "BLACKOUT SHELLS", 15000}, {"ammo_sniper", "SIGNOFF ROUNDS", 15000},
        {"ammo_noise", "DROPOUT ROUNDS", 15000},
        {"static_rifle", "HARDLINE", 5000}, {"shortwave_carbine", "CROSSTALK", 5000},
        {"ammo_static", "HARDLINE ROUNDS", 15000}, {"ammo_shortwave", "CROSSTALK ROUNDS", 15000},
        {"grenades", "GRENADES", 20000},
    };
    return defs[t < 0 || t >= IT_COUNT ? 0 : t];
}

// ---------------------------------------------------------------- materials
// Material ids referenced by map files (by name) and the renderer's procedural texture set.
enum Material : uint8_t {
    MAT_CONCRETE = 0,
    MAT_TILE_GREEN,
    MAT_CEILING,
    MAT_CARPET,
    MAT_GRATE,
    MAT_HAZARD,
    MAT_WOODPANEL,
    MAT_RUST,
    MAT_CRTWALL,
    MAT_LIGHTPANEL,
    MAT_SLUDGE,
    MAT_SKY,
    MAT_TILE_BLUE,
    MAT_BLOCK,
    MAT_POSTER,
    MAT_PADMAT,
    MAT_CHECKER,
    MAT_DRYWALL,
    MAT_COUNT
};

inline const char* materialName(int m) {
    static const char* names[MAT_COUNT] = {"concrete", "tile_green", "ceiling", "carpet", "grate", "hazard",
                                           "woodpanel", "rust", "crtwall", "lightpanel", "sludge", "sky",
                                           "tile_blue", "block", "poster", "padmat", "checker", "drywall"};
    return (m >= 0 && m < MAT_COUNT) ? names[m] : "concrete";
}

// ---------------------------------------------------------------- match
enum class MatchState : uint8_t { Warmup = 0, Live = 1, Intermission = 2 };

constexpr int kWarmupMs = 4000;
constexpr int kIntermissionMs = 9000;
constexpr int kRespawnDelayMs = 1500;
constexpr int kForceRespawnMs = 5000;
constexpr int kSpawnProtectMs = 1200;

// ---------------------------------------------------------------- game modes and teams
enum GameMode : uint8_t { GM_DM = 0, GM_TDM = 1, GM_CTF = 2, GM_COUNT };
enum TeamId : uint8_t { TEAM_RED = 0, TEAM_BLUE = 1 };
constexpr int kTeamCount = 2;
enum class FlagState : uint8_t { Home = 0, Carried = 1, Dropped = 2 };
constexpr int kFlagReturnMs = 30000;  // a dropped flag nobody touches goes home by itself

inline const char* gameModeName(int m) {
    static const char* n[GM_COUNT] = {"DEATHMATCH", "TEAM DEATHMATCH", "CAPTURE THE FLAG"};
    return n[m < 0 || m >= GM_COUNT ? 0 : m];
}
inline const char* gameModeKey(int m) {  // sv_mode values
    static const char* n[GM_COUNT] = {"dm", "tdm", "ctf"};
    return n[m < 0 || m >= GM_COUNT ? 0 : m];
}
inline const char* teamName(int t) { return t == TEAM_BLUE ? "BLUE" : "RED"; }

// Bot difficulty labels (1..5)
inline const char* botSkillName(int s) {
    static const char* n[] = {"INTERN", "TECHNICIAN", "PRODUCER", "EXECUTIVE", "THE NETWORK"};
    return n[s < 1 ? 0 : (s > 5 ? 4 : s - 1)];
}

// Cone of a hitscan shot in radians: hip to aimed, plus the bloom of a burst, tighter when crouched.
inline float shotSpread(int weapon, float aimMs, float burstSpread, bool crouchedOnGround) {
    const WeaponDef& d = weaponDef(weapon);
    float t = aimMs <= 0 ? 0.0f : (aimMs >= kAimTimeMs ? 1.0f : aimMs / kAimTimeMs);
    return (d.spread + (d.adsSpread - d.spread) * t + burstSpread) * (crouchedOnGround ? kCrouchSpread : 1.0f);
}

}  // namespace da
