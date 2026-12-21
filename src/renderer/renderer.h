// SLOPARENA - frame orchestration: world, sky, sludge, props, characters, items, projectiles,
// particles, first-person weapon and the post-processing chain.
#pragma once

#include <memory>
#include <vector>

#include "assets/player_rig.h"
#include "core/config.h"
#include "renderer/camera.h"
#include "renderer/models.h"
#include "renderer/particles.h"
#include "renderer/postfx.h"
#include "renderer/shader.h"
#include "renderer/texture.h"
#include "renderer/world_renderer.h"

namespace da {

struct RenderPlayer {
    int id = 0;
    Vec3 origin, velocity;
    float yaw = 0, pitch = 0;
    bool alive = true, crouched = false, onGround = true;
    int weapon = 0;
    Vec3 color{1, 1, 1};
    float hitFlash = 0;
    float deadTime = 0;   // seconds since death
    RigAnim anim;
    bool protectedFlicker = false;
    bool team = false;    // team mode: color also on armbands
};

struct RenderFlag {
    Vec3 pos;             // on the ground, or the carrier's origin
    Vec3 base;            // home pad
    Vec3 color;
    bool carried = false;
    bool show = true;     // false: only the pad (the flag is on the own back)
    float carrierYaw = 0;
};

struct RenderItem {
    int type = 0;
    Vec3 pos;
    float phase = 0;
};

struct RenderProjectile {
    Vec3 pos, vel;
    bool grenade = false;
    float spin = 0;  // tumble angle, degrees
};

// Soot left on the ground by an explosion.
struct RenderScorch {
    Vec3 pos;
    float radius;
};

struct ViewModelState {
    bool show = false;
    int weapon = 0;
    Vec3 offset;      // bob/sway in view space (right, up, forward)
    float kick = 0;   // recoil
    float lower = 0;  // weapon switch dip 0..1
    float flash = 0;  // muzzle flash
    float flashPhase = 0;
    float ads = 0;    // 0 hip .. 1 aimed
    float bolt = 0;   // bolt travel 0..1 (SIGNOFF)
    float throwMs = 0;  // grenade throw in progress
    float reload = 0;   // reload progress 0..1
    int grenades = 0;   // carried
};

struct SceneView {
    Camera cam;
    float time = 0;
    std::vector<RenderPlayer> players;
    std::vector<RenderItem> items;
    std::vector<RenderProjectile> rockets;
    std::vector<RenderScorch> scorches;
    std::vector<RenderFlag> flags;
    std::vector<DynamicLight> dyn;
    ViewModelState vm;
    bool drawProps = true;
};

struct RenderQuality {
    float subdivision = 48.0f;  // vertex lighting grid
    float particleDensity = 1.0f;
    bool nearestTextures = true;
    bool affine = false;
    float vertexSnap = 0.0f;   // 0 = off, else virtual resolution
    bool shadows = true;
};

class Renderer {
public:
    bool init(int w, int h);
    void shutdown();
    void applyConfig(const Config& cfg);
    bool setMap(std::shared_ptr<MapData> map);
    const MapData* map() const { return world.map(); }
    void resize(int w, int h);

    void updateStyles(float time);
    void renderScene(const SceneView& v);
    void renderBlack();  // an empty, black scene
    // Runs the post chain up to (and including) persistence and binds it for UI drawing.
    void beginUI(const PostFrameFx& fx, float time);
    void present(const PostFrameFx& fx, float time);
    Vec3 styles() const { return styles_; }

    ShaderManager shaders;
    TextureArray materials;
    Texture2D noise, grime;
    ModelLibrary models;
    ParticleSystem particles;
    PostFX post;
    WorldRenderer world;
    PostSettings postSettings;
    RenderQuality quality;
    int width = 1, height = 1;
    std::string glRenderer, glVersion;

private:
    void drawModel(Shader& s, const GpuMesh& m, const Mat4& model, const Vec3& light, const Vec3& tint, float flash,
                   float faceMode, float seed);
    void drawPlayer(Shader& s, const RenderPlayer& p, float time);
    void drawShadows(const SceneView& v);
    void drawViewModel(const SceneView& v);
    void drawGrenadeHand(Shader& s, const SceneView& v, const Camera& c, const Vec3& light);
    Vec3 styles_{1, 1, 1};
    VertexBuffer shadowVb_;
    float builtSubdivision_ = 0;
};

Vec3 playerColor(int id);
Vec3 teamColor(int team);

}  // namespace da
