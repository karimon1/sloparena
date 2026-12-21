#include "renderer/renderer.h"

#include <cmath>

#include "core/log.h"
#include "core/rng.h"

namespace da {

Vec3 playerColor(int id) {
    static const Vec3 palette[] = {{0.45f, 1.0f, 0.45f}, {1.0f, 0.45f, 0.75f}, {0.45f, 0.7f, 1.0f}, {1.0f, 0.85f, 0.35f},
                                   {0.4f, 1.0f, 0.95f},  {1.0f, 0.5f, 0.3f},  {0.75f, 0.5f, 1.0f}, {0.85f, 1.0f, 0.4f}};
    return palette[(unsigned)id % 8];
}

Vec3 teamColor(int team) { return team == 1 ? Vec3{0.25f, 0.55f, 1.0f} : Vec3{1.0f, 0.22f, 0.15f}; }

bool Renderer::init(int w, int h) {
    glRenderer = (const char*)glGetString(GL_RENDERER);
    glVersion = (const char*)glGetString(GL_VERSION);
    LOGI("GL renderer: %s | %s", glRenderer.c_str(), glVersion.c_str());

    std::vector<Image> layers;
    for (int m = 0; m < MAT_COUNT; ++m) layers.push_back(proc::materialTexture(m));
    materials.create(layers, quality.nearestTextures);
    noise.create(proc::staticNoise(128), true, false, true);
    grime.create(proc::grimeTexture(), false, true, true);
    models.build();
    particles.init();
    post.init();
    shadowVb_.create(sizeof(float) * 5, {{0, 3, 0}, {2, 2, sizeof(float) * 3}}, true);
    resize(w, h);

    // compile every program up front so errors surface at startup
    const char* programs[] = {"world/world", "world/sky",  "world/sludge", "fx/model",    "fx/particle", "fx/shadow",
                              "ui/ui",       "post/grade", "post/chroma",  "post/vhs",    "post/persist",
                              "post/copy"};
    bool ok = true;
    for (const char* p : programs) ok &= shaders.get(p) != nullptr;
    if (!ok) LOGE("one or more shaders failed to compile: %s", shaders.lastError().c_str());
    return ok;
}

void Renderer::shutdown() {
    world.destroy();
    particles.destroy();
    post.destroy();
    models.destroy();
    materials.destroy();
    noise.destroy();
    grime.destroy();
    shadowVb_.destroy();
}

void Renderer::applyConfig(const Config& c) {
    PostSettings& p = postSettings;
    p.renderScale = clampf(c.getFloat("r_scale", 1.0f), 0.25f, 1.0f);
    p.pixelUpscale = c.getBool("r_pixel_upscale", false);
    p.grade = c.getBool("fx_grade", true);
    p.gradeStrength = c.getFloat("fx_grade_strength", 1.0f);
    p.exposure = c.getFloat("r_exposure", 1.0f);
    p.chroma = c.getBool("fx_chroma", true);
    p.chromaAmount = c.getFloat("fx_chroma_amount", 0.5f);
    p.vhs = c.getBool("fx_vhs", true);
    p.vhsAmount = c.getFloat("fx_vhs_amount", 0.5f);
    p.noise = c.getBool("fx_noise", true);
    p.noiseAmount = c.getFloat("fx_noise_amount", 0.4f);
    p.distortion = c.getBool("fx_distortion", true);
    p.distortionAmount = c.getFloat("fx_distortion_amount", 0.35f);
    p.persistence = c.getBool("fx_persistence", true);
    p.persistenceAmount = c.getFloat("fx_persistence_amount", 0.3f);
    int q = std::clamp(c.getInt("r_quality", 1), 0, 2);
    quality.subdivision = q == 0 ? 96.0f : (q == 1 ? 48.0f : 32.0f);
    quality.particleDensity = q == 0 ? 0.4f : (q == 1 ? 0.8f : 1.0f);
    quality.shadows = q > 0;
    int samples = std::clamp(c.getInt("r_msaa", 4), 1, 8);
    if (samples != Framebuffer::sceneSamples) {
        Framebuffer::sceneSamples = samples;
        post.resize(1, 1, p.renderScale);  // rebuilt at the real size below
    }
    quality.nearestTextures = c.getBool("r_nearest", false);
    quality.affine = c.getBool("r_affine", false);
    quality.vertexSnap = c.getBool("r_vertex_snap", false) ? 240.0f : 0.0f;
    materials.setFilter(quality.nearestTextures);
    particles.setDensity(quality.particleDensity);
    shaders.setHotReload(c.getBool("r_shader_reload", true));
    resize(width, height);
    if (world.ready() && builtSubdivision_ != quality.subdivision) {
        auto m = world.map();
        if (m) setMap(std::make_shared<MapData>(*m));
    }
}

bool Renderer::setMap(std::shared_ptr<MapData> map) {
    particles.clear();
    builtSubdivision_ = quality.subdivision;
    return world.build(std::move(map), quality.subdivision);
}

void Renderer::resize(int w, int h) {
    width = std::max(1, w);
    height = std::max(1, h);
    post.resize(width, height, postSettings.renderScale);
}

void Renderer::updateStyles(float t) {
    // fluorescent flicker: mostly on, with abrupt failures
    float f = 1.0f;
    float slot = std::floor(t * 12.0f);
    float r = hash01((uint32_t)slot * 2654435761u);
    if (r > 0.9f) f = 0.15f + 0.3f * hash01((uint32_t)slot + 17u);
    if (std::fmod(t, 9.0f) < 0.35f) f *= hash01((uint32_t)(t * 60.0f)) > 0.5f ? 1.0f : 0.1f;
    float buzz = 0.82f + 0.18f * hash01((uint32_t)(t * 40.0f));
    float pulse = 0.55f + 0.45f * std::sin(t * 1.7f);
    styles_ = {f, buzz, pulse};
}

void Renderer::drawModel(Shader& s, const GpuMesh& m, const Mat4& model, const Vec3& light, const Vec3& tint, float flash,
                         float faceMode, float seed) {
    s.set("uModel", model);
    s.set("uLight", light);
    s.set("uTint", tint);
    s.set("uFlash", flash);
    s.set("uFaceMode", faceMode);
    s.set("uSeed", seed);
    m.draw();
}

void Renderer::drawPlayer(Shader& s, const RenderPlayer& p, float time) {
    if (!p.alive && p.deadTime > 1.1f) return;  // the body has dissolved into static
    if (p.protectedFlicker && std::fmod(time * 12.0f, 1.0f) < 0.3f) return;
    Vec3 light = world.lightAt(p.origin + Vec3{0, 40, 0}, styles_);
    Mat4 base = Mat4::translate(p.origin) * Mat4::rotateY(p.yaw);
    if (!p.alive) {
        float k = std::min(1.0f, p.deadTime / 0.35f);
        base = base * Mat4::translate({0, 3, 0}) * Mat4::rotateZ(-88.0f * k);
    }
    const Vec3 white{1, 1, 1};
    float seed = (float)p.id * 0.731f;
    RigAnim anim = p.anim;
    anim.weapon = p.weapon;
    RigPose pose = poseRig(anim, p.alive ? p.pitch : 0.0f, p.alive ? time : 0.0f, seed);
    auto part = [&](ModelId id, const Mat4& m, const Vec3& tint) { drawModel(s, models.get(id), base * m, light, tint, p.hitFlash, 0, seed); };
    part(MDL_TORSO, pose.torso, p.color);  // the tint only reaches the tie, pocket square and mic pack
    part(MDL_HEAD, pose.head, white);
    for (int i = 0; i < 2; ++i) {
        part(MDL_THIGH, pose.thigh[i], white);
        part(MDL_SHIN, pose.shin[i], white);
        part(MDL_UPPER_ARM, pose.upperArm[i], white);
        if (p.team) part(MDL_ARMBAND, pose.upperArm[i], p.color);
        part(MDL_FOREARM_LOW, pose.foreArm[i], white);
    }
    if (p.alive && p.weapon != WP_GRENADE) {
        drawModel(s, models.get(ModelLibrary::weaponModel(p.weapon)), base * pose.weapon, light, white, 0, 0, seed);
        if (pose.reload.magVisible)
            drawModel(s, models.get(ModelLibrary::magModel(p.weapon)),
                      base * pose.weapon * Mat4::translate(weaponHold(p.weapon).magTravel * pose.reload.magOut), light, white, 0, 0, seed);
    }
    if (p.alive && pose.holdsGrenade) drawModel(s, models.get(MDL_GRENADE), base * pose.grenade, light, white, 0, 0, seed);
}

void Renderer::drawShadows(const SceneView& v) {
    if (!quality.shadows || !world.map()) return;
    Shader* s = shaders.get("fx/shadow");
    if (!s) return;
    std::vector<float> verts;
    auto blob = [&](const Vec3& p, float radius) {
        TraceResult tr = world.map()->collision.traceRay(p + Vec3{0, 8, 0}, p - Vec3{0, 200, 0}, MASK_SHOT);
        if (!tr.hit() || tr.normal.y < 0.6f) return;
        float h = p.y - tr.endpos.y;
        float r = radius * (1.0f + h / 200.0f);
        Vec3 c = tr.endpos + Vec3{0, 0.6f, 0};
        float q[6][5] = {{c.x - r, c.y, c.z - r, 0, 0}, {c.x + r, c.y, c.z - r, 1, 0}, {c.x + r, c.y, c.z + r, 1, 1},
                         {c.x - r, c.y, c.z - r, 0, 0}, {c.x + r, c.y, c.z + r, 1, 1}, {c.x - r, c.y, c.z + r, 0, 1}};
        for (auto& row : q) verts.insert(verts.end(), row, row + 5);
    };
    for (const RenderPlayer& p : v.players)
        if (p.alive) blob(p.origin, 20.0f);
    for (const RenderProjectile& r : v.rockets)
        if (r.grenade) blob(r.pos, 4.0f);
    for (const RenderScorch& c : v.scorches) blob(c.pos, c.radius);
    for (const RenderItem& it : v.items) blob(it.pos + Vec3{0, 10, 0}, 12.0f);
    if (verts.empty()) return;
    s->use();
    s->set("uViewProj", v.cam.viewProj());
    s->set("uStrength", 0.8f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -1);
    glDisable(GL_CULL_FACE);
    shadowVb_.upload(verts.data(), verts.size() * sizeof(float));
    shadowVb_.draw(GL_TRIANGLES, 0, (GLsizei)(verts.size() / 5));
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

// First-person right hand with the grenade: carried, raised and thrown.
void Renderer::drawGrenadeHand(Shader& s, const SceneView& v, const Camera& c, const Vec3& light) {
    const ThrowPose t = throwPose(v.vm.throwMs);
    // hand and elbow in view space (forward, up, right)
    const Vec3 ready{20, -7.5f, 7.5f}, cocked{17, 1.5f, 9.5f}, front{25, 2.0f, 3.0f}, down{19, -20, -3};
    Vec3 hand = lerp(ready, cocked, t.raise);
    if (t.swing > 0) hand = t.swing < 0.6f ? lerp(cocked, front, t.swing / 0.6f) : lerp(front, down, (t.swing - 0.6f) / 0.4f);
    hand = lerp(hand, ready, t.recover);
    hand = hand + Vec3{v.vm.offset.z, v.vm.offset.y - v.vm.lower * 14.0f, v.vm.offset.x};
    const float swing = t.swing * (1.0f - t.recover);
    Vec3 elbow = hand + lerp(lerp(Vec3{-7.0f, -7.5f, 2.5f}, Vec3{-3.0f, -10.0f, 2.5f}, t.raise), Vec3{-9.5f, -4.5f, 2.5f}, swing);
    Vec3 fwd = c.forward(), right = normalize(cross(fwd, Vec3{0, 1, 0})), up = cross(right, fwd);
    auto world = [&](const Vec3& p) { return c.pos + fwd * p.x + up * p.y + right * p.z; };
    // the palm turns in toward the screen center, so the grenade shows between thumb and fingers
    Mat4 arm = limbTransform(world(elbow), world(hand), right * 0.75f + fwd * 0.35f - up * 0.25f);
    const bool next = v.vm.throwMs > kThrowReleaseMs + 120.0f;  // reaching for another one, out of view
    const bool holding = v.vm.grenades > 0 && (v.vm.throwMs < kThrowReleaseMs || next);
    drawModel(s, models.get(holding ? MDL_FOREARM_GRENADE : MDL_FOREARM_OPEN), arm, light, {1, 1, 1}, 0, 0, 0);
    if (holding)
        drawModel(s, models.get(MDL_GRENADE), arm * Mat4::translate(ModelLibrary::grenadeInHand()) * Mat4::rotateZ(-70) * Mat4::scale({0.82f, 0.82f, 0.82f}), light, {1, 1, 1}, 0, 0, 0);
}

void Renderer::drawViewModel(const SceneView& v) {
    if (!v.vm.show) return;
    Shader* s = shaders.get("fx/model");
    if (!s) return;
    Camera c = v.cam;
    c.fovY = 62.0f;
    c.zNear = 1.0f;
    c.zFar = 256.0f;
    glClear(GL_DEPTH_BUFFER_BIT);
    s->use();
    s->set("uViewProj", c.viewProj());
    s->set("uCamPos", c.pos);
    s->set("uFogDensity", 0.0f);
    s->set("uFullbright", 0.45f);
    Vec3 fwd = c.forward();
    Vec3 right = normalize(cross(fwd, Vec3{0, 1, 0}));
    Vec3 up = cross(right, fwd);
    // Hip: grip low on the right, barrel converging slightly toward the crosshair. Aimed: the optic's
    // axis lies exactly on the view axis, so the gun moves straight back under recoil.
    Vec3 light = world.lightAt(c.pos, styles_) + Vec3{1, 0.9f, 0.6f} * v.vm.flash;
    if (v.vm.weapon == WP_GRENADE) {
        drawGrenadeHand(*s, v, c, light);
        s->set("uFullbright", 0.0f);
        return;
    }
    const ReloadPose rl = reloadPose(v.vm.reload);
    const float scale = 0.85f, ads = v.vm.ads, hip = 1.0f - ads;
    const Vec3 optic = weaponSight(v.vm.weapon).point;
    const float opticDist = weaponSight(v.vm.weapon).eyeDist;
    Vec3 hipPos = Vec3{19.0f, -7.0f, 8.5f} + Vec3{v.vm.offset.z, v.vm.offset.y, v.vm.offset.x};  // forward, up, right
    Vec3 adsPos{opticDist - optic.x * scale, -optic.y * scale, -optic.z * scale};
    Vec3 at = lerp(hipPos, adsPos, ads);
    Vec3 pos = c.pos + fwd * (at.x - v.vm.kick * (3.0f - 1.8f * ads)) + right * at.z + up * (at.y - v.vm.lower * 12.0f + rl.tilt * 1.6f) - right * (rl.tilt * 2.2f);
    Mat4 m = Mat4::translate(pos) * Mat4::rotateY(c.yaw) * Mat4::rotateZ(c.pitch + v.vm.kick * 6.0f * hip) *
             Mat4::rotateZ(13.0f * rl.tilt) * Mat4::rotateX(26.0f * rl.tilt) * Mat4::rotateY(-4.0f * hip) * Mat4::scale({scale, scale, scale});
    drawModel(*s, models.get(ModelLibrary::weaponModel(v.vm.weapon)), m, light, {1, 1, 1}, 0, 0, 0);
    const WeaponHold& hold = weaponHold(v.vm.weapon);
    if (rl.magVisible)
        drawModel(*s, models.get(ModelLibrary::magModel(v.vm.weapon)), m * Mat4::translate(hold.magTravel * rl.magOut), light, {1, 1, 1}, 0, 0, 0);
    {  // both hands: right on the grip, left on the handguard or busy with the reload
        Vec3 left = lerp(hold.guard, hold.mag + hold.magTravel * rl.magOut, rl.hand);
        left = lerp(left, {2.0f - 3.5f * rl.bolt, 2.6f, -1.8f}, rl.action);
        const Vec3 hands[2] = {m.transformPoint(left), m.transformPoint({-0.6f, -4.6f, 0.2f})};
        const Vec3 reach[2] = {fwd * 0.62f + up * 0.62f + right * 0.48f, fwd * 0.72f + up * 0.6f - right * 0.34f};
        const Vec3 front[2] = {right * -0.8f - up * 0.6f, right * 0.9f + up * 0.3f};
        for (int i = 0; i < 2; ++i)
            drawModel(*s, models.get(MDL_FOREARM), limbTransform(hands[i] - normalize(reach[i]) * rig::kForeArm, hands[i], front[i]), light,
                      {1, 1, 1}, 0, 0, 0);
    }
    if (v.vm.weapon == WP_NOISE) {
        // Nearly clear glass: the target must stay readable through it. The aiming point itself is
        // drawn by the HUD at the exact screen center, like the collimated dot of a real sight.
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        s->set("uAlpha", 0.07f);
        drawModel(*s, models.get(MDL_WEAPON_REFLEX_LENS), m * Mat4::translate(kReflexCenter), light, {1, 1, 1}, 0, 0, 0);
        s->set("uAlpha", 1.0f);
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
    }
    if (v.vm.weapon == WP_STATIC_RIFLE || v.vm.weapon == WP_CUTTER || v.vm.weapon == WP_SNIPER) {
        float travel = v.vm.weapon == WP_SNIPER ? std::max(v.vm.bolt, rl.bolt) * 5.0f : std::min(v.vm.kick, 1.8f) * 2.5f + rl.bolt * 4.0f;
        Mat4 bolt = m * Mat4::translate({3.0f - travel, v.vm.weapon == WP_SNIPER ? 2.9f : 2.0f, 0.8f});
        drawModel(*s, models.get(MDL_WEAPON_BOLT), bolt, light, {1, 1, 1}, 0, 0, 0);
    }
    if (v.vm.flash > 0.05f) {
        const int w = std::clamp(v.vm.weapon, 0, WP_COUNT - 1);
        const float size[WP_COUNT] = {0.75f, 1.6f, 1.7f, 1.25f, 1.0f};
        // aimed shots keep the flame small so it does not cover the target
        float k = size[w] * (0.6f + v.vm.flash * 0.5f) * (1.0f - 0.45f * ads);
        Mat4 flame = m * Mat4::translate(kMuzzle[w]) * Mat4::rotateX(v.vm.flashPhase) * Mat4::scale({k, k, k});
        drawModel(*s, models.get(MDL_MUZZLE_FLASH), flame, {1.0f, 0.72f, 0.35f}, {1, 1, 1}, 0, 0, 0);
    }
    s->set("uFullbright", 0.0f);
}

void Renderer::renderBlack() {
    post.beginScene();
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::renderScene(const SceneView& v) {
    shaders.pollReload();
    post.beginScene();
    const MapData* map = world.map();
    Vec3 fog = map ? map->fogColor : Vec3{0.03f, 0.04f, 0.03f};
    glClearColor(fog.x, fog.y, fog.z, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!map) return;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    Camera cam = v.cam;
    cam.aspect = (float)post.sceneWidth() / (float)post.sceneHeight();
    Frustum fr;
    fr.extract(cam.viewProj());

    world.draw(shaders, cam, fr, v.time, styles_, v.dyn, materials, noise, quality.affine, quality.vertexSnap);
    world.drawSky(shaders, cam, v.time);

    Shader* ms = shaders.get("fx/model");
    if (ms) {
        ms->use();
        ms->set("uViewProj", cam.viewProj());
        ms->set("uCamPos", cam.pos);
        ms->set("uTime", v.time);
        ms->set("uSnap", 0.0f);  // snapping makes small shapes jagged; only the world keeps it
        ms->set("uTex", 0);
        ms->set("uFullbright", 0.0f);
        ms->set("uAlpha", 1.0f);
        setFogUniforms(*ms, *map);
        setDynamicLightUniforms(*ms, v.dyn);
        grime.bind(0);
        Vec3 white{1, 1, 1};
        // props
        if (v.drawProps) {
            for (size_t i = 0; i < map->props.size(); ++i) {
                const MapProp& p = map->props[i];
                const GpuMesh* mesh = models.prop(p.model);
                if (!mesh) continue;
                Mat4 m = Mat4::translate(p.pos) * Mat4::rotateY(p.yaw) * Mat4::scale({p.scale, p.scale, p.scale});
                AABB b{mesh->bounds().mins * p.scale + p.pos - Vec3{40, 0, 40}, mesh->bounds().maxs * p.scale + p.pos + Vec3{40, 0, 40}};
                if (!fr.visible(b)) continue;
                drawModel(*ms, *mesh, m, world.lightAt(p.pos + Vec3{0, 24, 0}, styles_), white, 0, 0, (float)i * 1.37f);
            }
        }
        for (const RenderPlayer& p : v.players) {
            if (!fr.sphereVisible(p.origin + Vec3{0, 32, 0}, 48.0f)) continue;
            drawPlayer(*ms, p, v.time);
        }
        for (const RenderItem& it : v.items) {
            if (!fr.sphereVisible(it.pos, 32.0f)) continue;
            float bob = std::sin(v.time * 2.2f + it.phase) * 3.0f + 10.0f;
            float scale = (it.type == IT_LAUNCHER || it.type == IT_SNIPER || it.type == IT_STATIC_RIFLE || it.type == IT_SHORTWAVE_CARBINE) ? 1.5f : (it.type == IT_MEGA ? 1.2f : (it.type == IT_GRENADES ? 3.2f : 1.0f));
            Mat4 m = Mat4::translate(it.pos + Vec3{0, bob, 0}) * Mat4::rotateY(v.time * 70.0f + it.phase * 50.0f) *
                     Mat4::scale({scale, scale, scale});
            Vec3 tint = white;
            if (it.type == IT_AMMO_LAUNCHER) tint = {1.0f, 0.5f, 0.1f};
            else if (it.type == IT_AMMO_SNIPER) tint = {0.75f, 0.85f, 0.95f};
            else if (it.type == IT_AMMO_NOISE) tint = {0.4f, 1.0f, 0.4f};
            else if (it.type == IT_AMMO_STATIC) tint = {1.0f, 0.58f, 0.2f};
            else if (it.type == IT_AMMO_SHORTWAVE) tint = {1.0f, 0.35f, 0.12f};
            drawModel(*ms, models.get(ModelLibrary::itemModel(it.type)), m, world.lightAt(it.pos + Vec3{0, 16, 0}, styles_) + Vec3{0.2f, 0.2f, 0.2f},
                      tint, 0, 0, it.phase);
            int w = it.type == IT_LAUNCHER ? WP_LAUNCHER : (it.type == IT_SNIPER ? WP_SNIPER : (it.type == IT_STATIC_RIFLE ? WP_STATIC_RIFLE : (it.type == IT_SHORTWAVE_CARBINE ? WP_CUTTER : -1)));
            if (w >= 0) drawModel(*ms, models.get(ModelLibrary::magModel(w)), m, world.lightAt(it.pos + Vec3{0, 16, 0}, styles_) + Vec3{0.2f, 0.2f, 0.2f}, tint, 0, 0, it.phase);
        }
        for (const RenderFlag& f : v.flags) {
            const Vec3 lit = world.lightAt(f.base + Vec3{0, 30, 0}, styles_) + Vec3{0.15f, 0.15f, 0.15f};
            if (fr.sphereVisible(f.base, 24.0f)) drawModel(*ms, models.get(MDL_FLAG_BASE), Mat4::translate(f.base), lit, f.color, 0, 0, 0);
            if (!f.show || !fr.sphereVisible(f.pos + Vec3{0, 40, 0}, 60.0f)) continue;
            // carried: on the back, leaning; else upright and turning slowly in the draft
            Mat4 m = f.carried ? Mat4::translate(f.pos) * Mat4::rotateY(f.carrierYaw) * Mat4::translate({-7, 8, 3}) * Mat4::rotateZ(14) * Mat4::rotateY(180)
                               : Mat4::translate(f.pos) * Mat4::rotateY(std::sin(v.time * 0.7f) * 25.0f + 90.0f);
            const Vec3 l = world.lightAt(f.pos + Vec3{0, 40, 0}, styles_) + Vec3{0.1f, 0.1f, 0.1f};
            drawModel(*ms, models.get(MDL_FLAG_POLE), m, l, white, 0, 0, 0);
            drawModel(*ms, models.get(MDL_FLAG_CLOTH), m, l, f.color, 0, 0, 0);
        }
        for (const RenderProjectile& r : v.rockets) {
            if (r.grenade) {
                Mat4 g = Mat4::translate(r.pos) * Mat4::rotateY(r.spin * 0.37f) * Mat4::rotateZ(r.spin) * Mat4::scale({1.3f, 1.3f, 1.3f});
                drawModel(*ms, models.get(MDL_GRENADE), g, world.lightAt(r.pos + Vec3{0, 8, 0}, styles_) + Vec3{0.12f, 0.12f, 0.1f}, white, 0, 0, 0);
                continue;
            }
            float yaw = std::atan2(r.vel.z, r.vel.x) * kRad2Deg;
            float pitch = std::atan2(r.vel.y, std::sqrt(r.vel.x * r.vel.x + r.vel.z * r.vel.z)) * kRad2Deg;
            Mat4 m = Mat4::translate(r.pos) * Mat4::rotateY(yaw) * Mat4::rotateZ(pitch);
            drawModel(*ms, models.get(MDL_ROCKET), m, {1.2f, 1.1f, 0.9f}, white, 0, 0, 0);
        }
    }
    drawShadows(v);
    world.drawSludge(shaders, cam, v.time, materials);
    particles.draw(shaders, cam, v.time);
    drawViewModel(v);
    glDisable(GL_DEPTH_TEST);
}

void Renderer::beginUI(const PostFrameFx& fx, float time) { post.process(shaders, postSettings, fx, time, noise); }

void Renderer::present(const PostFrameFx& fx, float time) {
    (void)fx;
    (void)time;
    post.present(shaders);
}

}  // namespace da
