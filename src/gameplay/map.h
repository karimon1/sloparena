// SLOPARENA - arena map format (.dam text files) and loader.
//
// Lines (whitespace separated, '#' comments):
//   name "<title>"
//   ambient r g b               fog r g b density          sky r g b (sky tint)
//   box   x0 y0 z0 x1 y1 z1 MAT[/TOP[/BOTTOM]] [solid|clip|sludge|nodraw] [scale=S]
//   wedge x0 y0 z0 x1 y1 z1 +x|-x|+z|-z MAT[/TOP[/BOTTOM]] [flags]
//   light x y z r g b radius [steady|flicker|buzz|pulse]
//   spawn x y z yaw [red|blue]   (team spawns; plain ones are for everybody)
//   flag red|blue x y z           (capture the flag bases)
//   item <type> x y z
//   pad x0 y0 z0 x1 y1 z1 vx vy vz
//   prop <model> x y z yaw scale
//   hurt x0 y0 z0 x1 y1 z1 dps
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/math.h"
#include "physics/collision.h"

namespace da {

struct MapBrushDef {
    bool wedge = false;
    int rise = 0;
    Vec3 mins, maxs;
    int matSide = 0, matTop = 0, matBottom = 0;
    uint32_t contents = CONTENTS_SOLID;
    bool visible = true;
    float texScale = 1.0f;
};

enum class LightStyle : uint8_t { Steady = 0, Flicker, Buzz, Pulse };

struct MapLight {
    Vec3 pos;
    Vec3 color;
    float radius = 300;
    LightStyle style = LightStyle::Steady;
};

struct MapSpawn {
    Vec3 pos;
    float yaw = 0;
    int team = -1;  // -1 anyone, else TeamId
};

struct MapItem {
    int type = 0;
    Vec3 pos;
};

struct MapProp {
    std::string model;
    Vec3 pos;
    float yaw = 0;
    float scale = 1;
};

struct MapHurt {
    AABB box;
    float dps = 20;
};

struct MapData {
    std::string name = "UNTITLED";
    std::string file;
    Vec3 ambient{0.08f, 0.08f, 0.08f};
    Vec3 fogColor{0.05f, 0.06f, 0.05f};
    float fogDensity = 0.0008f;
    Vec3 skyTint{0.4f, 0.5f, 0.3f};

    std::vector<MapBrushDef> brushDefs;
    std::vector<MapLight> lights;
    std::vector<MapSpawn> spawns;
    std::vector<MapItem> items;
    std::vector<JumpPad> pads;
    std::vector<MapProp> props;
    std::vector<MapHurt> hurts;
    Vec3 flagBase[2];
    bool hasFlag[2] = {false, false};
    bool hasFlags() const { return hasFlag[0] && hasFlag[1]; }

    CollisionWorld collision;  // built from brushDefs (index-aligned)
};

// Static light at a point from the map's lights (shadowed by brushes) and its ambient: the steady part,
// the strength of each animated style (flicker, buzz, pulse) and their mean color. A zero normal makes
// it an omnidirectional probe. Shared by the renderer and the map brightness checks.
void computeMapLight(const MapData& map, const Vec3& p, const Vec3& n, Vec3& steady, Vec3& styled, Vec3& styleColor);
float mapBrightness(const MapData& map, const Vec3& p);  // luminance of a probe, styles at full strength

// Parses map text. On failure returns nullptr and fills `error`.
std::shared_ptr<MapData> parseMap(const std::string& text, std::string& error);
std::shared_ptr<MapData> loadMap(const std::string& name, std::string& error);  // maps/<name>.dam

}  // namespace da
