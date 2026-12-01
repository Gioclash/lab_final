#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui/imgui.h>
#include <inf2705/OpenGLApplication.hpp>

#define CGLTF_IMPLEMENTATION
#include "Renderer.hpp"

using namespace space;
namespace fs = std::filesystem;

struct StarFigther {
    vec3 offset;
    float scale;
    float phase;
};

struct Atmosphere {
    vec3 lightDir;
    vec3 lightColor;
    vec3 skyTop;
    vec3 skyNebula;
    vec3 sunColor;
    vec3 shaftColor;
    float exposure;
    float bloomStrength;
    float fogDensity;
    float emissiveBoost;
};

struct RenderOptions {
    float normalStrength = 1.f;
    float flightSpeed = 1.f;
    bool paused = false;
    bool orbit = false;
    bool showUI = true;
    bool fog = true;
    bool shafts = true;
    bool shadows = true;
    bool particles = true;
    bool lasers = true;
};

struct CameraState {
    vec3 eye{0.f};
    mat4 vp{1.f};
    float yaw = 0.22f;
    float elevation = 0.14f;
    float distance = 14.5f;
    bool dragging = false;

    void reset() {
        yaw = 0.22f;
        elevation = 0.14f;
        distance = 14.5f;
    }
};

struct CliState {
    std::string capture;
    float fixedTime = -1.f;
    int maxFrames = 0;
    bool validate = false;
    bool selfTest = false;
    bool screenshotRequested = false;
    bool released = false;
};

class App : public OpenGLApplication {
    Program surface_, shadow_, bloom_, composite_, particles_;
    GltfModel deathStar_, tiein_;
    Mesh laserBolt_;
    RenderTargets targets_;

    GLuint shadowFbo_ = 0;
    GLuint shadowDepth_ = 0;
    GLuint fullscreenVao_ = 0;
    GLuint particleVao_ = 0;
    GLuint particleVbo_ = 0;

    std::vector<StarFigther> squadron_;
    mat4 lightVP_{1.f};
    vec3 deathStarCenter_{-14.f, 0.5f, -64.f};
    float flightTime_ = 0.f;
    int preset_ = 0;

    Atmosphere atmo_{};
    RenderOptions opts_{};
    CameraState cam_{};
    CliState cli_{};
    fs::path root_;

    static constexpr int shadowSize_ = 2048;
    static constexpr int dustParticleCount_ = 360;
    static constexpr int exhaustParticleCount_ = 540;
    static constexpr int particleCount_ = dustParticleCount_ + exhaustParticleCount_;

    static Atmosphere makeAtmosphere(int preset) {
        switch (preset) {
        case 1:
            return {
                vec3(-26.f, 7.5f, -24.f), vec3(2.10f, 1.50f, 1.02f),
                vec3(0.004f, 0.003f, 0.010f), vec3(0.038f, 0.020f, 0.028f),
                vec3(1.90f, 1.25f, 0.72f), vec3(0.36f, 0.24f, 0.14f),
                1.22f, 0.58f, 0.009f, 1.95f
            };
        case 2:
            return {
                vec3(22.f, 14.f, -20.f), vec3(1.35f, 1.50f, 1.75f),
                vec3(0.002f, 0.003f, 0.009f), vec3(0.012f, 0.022f, 0.048f),
                vec3(1.25f, 1.40f, 1.70f), vec3(0.16f, 0.24f, 0.38f),
                1.32f, 0.68f, 0.004f, 2.15f
            };
        default:
            return {
                vec3(-20.f, 13.f, 10.f), vec3(1.85f, 1.80f, 1.72f),
                vec3(0.002f, 0.004f, 0.011f), vec3(0.015f, 0.024f, 0.048f),
                vec3(1.55f, 1.45f, 1.30f), vec3(0.22f, 0.26f, 0.34f),
                1.25f, 0.50f, 0.006f, 1.85f
            };
        }
    }

    fs::path locateAssets() const {
        fs::path exe = fs::absolute(argv_[0]).parent_path();
        std::array<fs::path, 5> candidates{fs::current_path(), fs::current_path() / "..", exe, exe / "..", exe / "../.."};
        for (const auto& path : candidates) {
            bool hasModels = fs::exists(path / "models/death_star_-_star_wars/scene.gltf") &&
                             fs::exists(path / "models/star_wars_tiein_interceptor/scene.gltf");
            if (hasModels && (fs::exists(path / "shaders") || fs::exists(path / "src/shaders")))
                return fs::weakly_canonical(path);
        }
        throw std::runtime_error("Modeles ou shaders introuvables.");
    }

    void parseArguments() {
        for (int i = 1; i < argc_; ++i) {
            std::string arg = argv_[i];
            auto value = [&]() -> std::string {
                if (i + 1 >= argc_)
                    throw std::runtime_error("Valeur manquante pour " + arg);
                return argv_[++i];
            };
            if (arg == "--frames") cli_.maxFrames = std::stoi(value());
            else if (arg == "--capture") cli_.capture = value();
            else if (arg == "--time") cli_.fixedTime = std::stof(value());
            else if (arg == "--preset") preset_ = std::stoi(value());
            else if (arg == "--no-ui") opts_.showUI = false;
            else if (arg == "--validate") cli_.validate = true;
            else if (arg == "--self-test") { cli_.selfTest = true; cli_.validate = true; cli_.maxFrames = 90; }
            else throw std::runtime_error("Option inconnue : " + arg);
        }
        if (cli_.maxFrames < 0 || preset_ < 0 || preset_ > 2 || !std::isfinite(cli_.fixedTime))
            throw std::runtime_error("Arguments hors limites.");
    }

    void applyPreset(int preset) {
        preset_ = preset;
        atmo_ = makeAtmosphere(preset);
        vec3 sunDir = glm::normalize(atmo_.lightDir);
        lightVP_ = glm::ortho(-12.f, 12.f, -12.f, 12.f, 1.f, 65.f)
            * glm::lookAt(sunDir * 24.f + vec3(0.f, 0.f, -1.f), vec3(0.f, 0.f, -1.f), vec3(0, 1, 0));
    }

    void loadShaders() {
        fs::path shaderDir = fs::exists(root_ / "shaders") ? root_ / "shaders" : root_ / "src/shaders";
        surface_.load(shaderDir / "scene.vert.glsl", shaderDir / "scene.frag.glsl");
        shadow_.load(shaderDir / "shadow.vert.glsl", shaderDir / "shadow.frag.glsl");
        bloom_.load(shaderDir / "fullscreen.vert.glsl", shaderDir / "bloom.frag.glsl");
        composite_.load(shaderDir / "fullscreen.vert.glsl", shaderDir / "composite.frag.glsl");
        particles_.load(shaderDir / "particles.vert.glsl", shaderDir / "particles.frag.glsl");
    }

    void createShadowTarget() {
        shadowDepth_ = makeTexture(shadowSize_, shadowSize_, true);
        glGenFramebuffers(1, &shadowFbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowDepth_, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        checkFramebuffer();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void createSquadron() {
        squadron_ = {
            {vec3(-0.3f, -0.4f,  1.8f), 0.55f, 0.0f},
            {vec3( 4.3f,  2.1f, -4.6f), 0.44f, 1.9f},
            {vec3(-6.2f,  1.0f, -4.6f), 0.44f, 3.7f}
        };
    }

    void createParticles() {
        std::mt19937 rng(77);
        std::uniform_real_distribution<float> u(0.f, 1.f);

        std::vector<vec4> seeds;
        seeds.reserve(particleCount_);

        for (int i = 0; i < dustParticleCount_; ++i) {
            float x = (u(rng) * 2.f - 1.f) * 16.f;
            float y = (u(rng) * 2.f - 1.f) * 12.f;
            seeds.emplace_back(x, y, u(rng), -0.1f - u(rng) * 0.9f);
        }

        for (int i = 0; i < exhaustParticleCount_; ++i) {
            float x = (u(rng) * 2.f - 1.f) * 10.f;
            float y = (u(rng) * 2.f - 1.f) * 10.f;
            float nozzle = static_cast<float>(i % 6) + 0.5f;
            seeds.emplace_back(x, y, u(rng), nozzle);
        }

        glGenVertexArrays(1, &particleVao_);
        glBindVertexArray(particleVao_);
        glGenBuffers(1, &particleVbo_);
        glBindBuffer(GL_ARRAY_BUFFER, particleVbo_);
        glBufferData(GL_ARRAY_BUFFER, seeds.size() * sizeof(vec4), seeds.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vec4), nullptr);
        glBindVertexArray(0);
    }

    mat4 starFigtherMatrix(const StarFigther& ship) const {
        float t = flightTime_ + ship.phase;
        vec3 pos = ship.offset + vec3(
            std::sin(t * 0.55f) * 0.28f,
            std::sin(t * 0.95f) * 0.20f,
            std::cos(t * 0.45f) * 0.22f);

        float yaw = -2.28f + std::sin(t * 0.35f) * 0.06f;
        float pitch = 0.08f + std::cos(t * 0.85f) * 0.04f;
        float roll = -0.34f + std::sin(t * 0.65f) * 0.09f;

        mat4 m = glm::translate(mat4(1.f), pos);
        m = glm::rotate(m, yaw, vec3(0, 1, 0));
        m = glm::rotate(m, pitch, vec3(1, 0, 0));
        m = glm::rotate(m, roll, vec3(0, 0, 1));
        return glm::scale(m, vec3(ship.scale));
    }

    mat4 deathStarMatrix() const {
        mat4 m = glm::translate(mat4(1.f), deathStarCenter_);
        m = glm::rotate(m, -0.32f + flightTime_ * 0.008f, vec3(0, 1, 0));
        m = glm::rotate(m, 0.14f, vec3(1, 0, 0));
        return glm::scale(m, vec3(0.42f));
    }

    void drawGltfModel(const GltfModel& model, const Program& program, const mat4& xform, bool depthOnly, bool isStation) {
        program.set("model", xform);
        if (!depthOnly)
            program.set("isDeathStar", int(isStation));

        for (const auto& part : model.parts) {
            if (!depthOnly) {
                const auto& mat = model.materials[static_cast<size_t>(part.material)];
                program.set("baseColorFactor", mat.baseColor);
                program.set("emissiveFactor", mat.emissive * mat.emissiveStrength);
                program.set("metallicFactor", mat.metallic);
                program.set("roughnessFactor", mat.roughness);
                program.set("hasBaseMap", int(mat.baseMap != 0));
                program.set("hasMrMap", int(mat.mrMap != 0));
                program.set("hasNormalMap", int(mat.normalMap != 0));
                program.set("hasEmissiveMap", int(mat.emissiveMap != 0));

                if (mat.baseMap) bindTexture(mat.baseMap, 0);
                if (mat.mrMap) bindTexture(mat.mrMap, 1);
                if (mat.normalMap) bindTexture(mat.normalMap, 2);
                if (mat.emissiveMap) bindTexture(mat.emissiveMap, 3);
            }
            part.mesh.draw();
        }
    }

    void drawLasers(const std::array<mat4, 3>& shipMats) {
        if (!opts_.lasers)
            return;

        surface_.set("isDeathStar", 0);
        surface_.set("baseColorFactor", vec4(0.f, 0.f, 0.f, 1.f));
        surface_.set("emissiveFactor", vec3(0.28f, 2.2f, 0.35f));
        surface_.set("metallicFactor", 0.f);
        surface_.set("roughnessFactor", 0.4f);
        surface_.set("hasBaseMap", 0);
        surface_.set("hasMrMap", 0);
        surface_.set("hasNormalMap", 0);
        surface_.set("hasEmissiveMap", 0);

        constexpr float period = 2.0f;
        for (size_t s = 0; s < squadron_.size(); ++s) {
            float localTime = flightTime_ + static_cast<float>(s) * 0.45f;
            float cycle = std::fmod(localTime, period);
            if (cycle > 1.35f)
                continue;

            int volley = static_cast<int>(localTime / period);
            float cannonY = (volley % 2 == 0) ? 1.149f : -1.149f;
            float travel = 5.76f + cycle * 28.f;

            for (float cannonX : {-3.25f, 3.25f}) {
                mat4 m = shipMats[s] * glm::translate(mat4(1.f), vec3(cannonX, cannonY, travel));
                surface_.set("model", m);
                laserBolt_.draw();
            }
        }
    }

    void updateCamera(float dt) {
        if (opts_.orbit && !opts_.paused)
            cam_.yaw += dt * 0.07f;

        if (!ImGui::GetIO().WantCaptureKeyboard && window_.hasFocus()) {
            using K = sf::Keyboard::Key;
            float turn = dt * 0.8f;
            if (sf::Keyboard::isKeyPressed(K::Left) || sf::Keyboard::isKeyPressed(K::A)) cam_.yaw -= turn;
            if (sf::Keyboard::isKeyPressed(K::Right) || sf::Keyboard::isKeyPressed(K::D)) cam_.yaw += turn;
            if (sf::Keyboard::isKeyPressed(K::Up)) cam_.elevation += turn * 0.5f;
            if (sf::Keyboard::isKeyPressed(K::Down)) cam_.elevation -= turn * 0.5f;
            if (sf::Keyboard::isKeyPressed(K::W)) cam_.distance -= dt * 5.f;
            if (sf::Keyboard::isKeyPressed(K::S)) cam_.distance += dt * 5.f;
        }

        cam_.elevation = glm::clamp(cam_.elevation, -0.55f, 1.15f);
        cam_.distance = glm::clamp(cam_.distance, 6.f, 26.f);

        vec3 target(-1.2f, 0.3f, -1.5f);
        vec3 offset(
            std::cos(cam_.elevation) * std::sin(cam_.yaw),
            std::sin(cam_.elevation),
            std::cos(cam_.elevation) * std::cos(cam_.yaw));
        cam_.eye = target + cam_.distance * offset;

        float aspect = static_cast<float>(targets_.width) / targets_.height;
        cam_.vp = glm::perspective(glm::radians(46.f), aspect, 0.2f, 220.f) * glm::lookAt(cam_.eye, target, vec3(0, 1, 0));
    }

    void renderShadowPass(const std::array<mat4, 3>& shipMats) {
        if (!opts_.shadows && !(opts_.fog && opts_.shafts))
            return;

        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
        glViewport(0, 0, shadowSize_, shadowSize_);
        glClear(GL_DEPTH_BUFFER_BIT);

        shadow_.use();
        shadow_.set("lightVP", lightVP_);

        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(2.f, 4.f);
        for (const auto& mat : shipMats)
            drawGltfModel(tiein_, shadow_, mat, true, false);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    void renderScenePass(const std::array<mat4, 3>& shipMats, const std::array<vec3, 3>& engineLightsPos) {
        glBindFramebuffer(GL_FRAMEBUFFER, targets_.fbo);
        glViewport(0, 0, targets_.width, targets_.height);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        surface_.use();
        surface_.set("viewProjection", cam_.vp);
        surface_.set("lightVP", lightVP_);
        surface_.set("eye", cam_.eye);
        surface_.set("shadows", int(opts_.shadows));
        surface_.set("normalStrength", opts_.normalStrength);
        surface_.set("emissiveBoost", atmo_.emissiveBoost);
        surface_.set("lightDir", atmo_.lightDir);
        surface_.set("lightColor", atmo_.lightColor);
        surface_.set("deathStarCenter", deathStarCenter_);
        surface_.set("engineLightsColor", vec3(1.55f, 0.16f, 0.12f));
        glUniform3fv(surface_.location("engineLightsPos"), 3, glm::value_ptr(engineLightsPos[0]));

        surface_.set("baseMap", 0);
        surface_.set("mrMap", 1);
        surface_.set("normalMap", 2);
        surface_.set("emissiveMap", 3);
        bindTexture(shadowDepth_, 4);
        surface_.set("shadowMap", 4);

        drawGltfModel(deathStar_, surface_, deathStarMatrix(), false, true);
        for (const auto& mat : shipMats)
            drawGltfModel(tiein_, surface_, mat, false, false);
        drawLasers(shipMats);
    }

    void renderParticlesPass(const std::array<vec3, 3>& shipDirections, const std::array<vec3, 6>& engineOrigins) {
        if (!opts_.particles)
            return;

        particles_.use();
        particles_.set("viewProjection", cam_.vp);
        particles_.set("time", flightTime_);
        particles_.set("height", static_cast<float>(targets_.height));
        glUniform3fv(particles_.location("shipDirections"), 3, glm::value_ptr(shipDirections[0]));
        glUniform3fv(particles_.location("engineOrigins"), 6, glm::value_ptr(engineOrigins[0]));

        glEnable(GL_PROGRAM_POINT_SIZE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);

        glBindVertexArray(particleVao_);
        glDrawArrays(GL_POINTS, 0, particleCount_);

        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    void renderBloomPasses() {
        bloom_.use();
        bloom_.set("source", 0);
        glViewport(0, 0, std::max(targets_.width / 2, 1), std::max(targets_.height / 2, 1));

        for (int pass = 0; pass < 10; ++pass) {
            int target = pass % 2;
            glBindFramebuffer(GL_FRAMEBUFFER, targets_.blurFbo[target]);
            bindTexture(pass == 0 ? targets_.color : targets_.blur[1 - target], 0);
            bloom_.set("extractBright", int(pass == 0));
            bloom_.set("direction", (pass % 2 == 0) ? vec2(1, 0) : vec2(0, 1));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
    }

    void renderCompositePass(const std::array<vec3, 3>& engineLightsPos) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, targets_.width, targets_.height);

        composite_.use();
        bindTexture(targets_.color, 0);
        composite_.set("scene", 0);
        bindTexture(targets_.blur[1], 1);
        composite_.set("bloomMap", 1);
        bindTexture(targets_.depth, 2);
        composite_.set("depthMap", 2);
        bindTexture(shadowDepth_, 3);
        composite_.set("shadowMap", 3);

        composite_.set("inverseVP", glm::inverse(cam_.vp));
        composite_.set("lightVP", lightVP_);
        composite_.set("eye", cam_.eye);
        composite_.set("time", flightTime_);
        composite_.set("lightDir", atmo_.lightDir);
        composite_.set("skyTop", atmo_.skyTop);
        composite_.set("skyNebula", atmo_.skyNebula);
        composite_.set("sunColor", atmo_.sunColor);
        composite_.set("shaftColor", atmo_.shaftColor);
        glUniform3fv(composite_.location("engineLightsPos"), 3, glm::value_ptr(engineLightsPos[0]));

        composite_.set("exposure", atmo_.exposure);
        composite_.set("bloomStrength", atmo_.bloomStrength);
        composite_.set("fogDensity", atmo_.fogDensity);
        composite_.set("fogEnabled", int(opts_.fog));
        composite_.set("shaftsEnabled", int(opts_.shafts));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    void render() {
        std::array<mat4, 3> shipMats{};
        std::array<vec3, 3> shipDirections{};
        std::array<vec3, 3> engineLightsPos{};
        std::array<vec3, 6> engineOrigins{};

        for (size_t i = 0; i < squadron_.size(); ++i) {
            shipMats[i] = starFigtherMatrix(squadron_[i]);
            shipDirections[i] = glm::normalize(vec3(shipMats[i] * vec4(0.f, 0.f, 1.f, 0.f)));
            engineLightsPos[i] = vec3(shipMats[i] * vec4(0.f, 0.f, -1.25f, 1.f));
            engineOrigins[i * 2 + 0] = vec3(shipMats[i] * vec4(-0.886f, 0.f, -1.109f, 1.f));
            engineOrigins[i * 2 + 1] = vec3(shipMats[i] * vec4( 0.886f, 0.f, -1.109f, 1.f));
        }

        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);

        renderShadowPass(shipMats);
        renderScenePass(shipMats, engineLightsPos);
        renderParticlesPass(shipDirections, engineOrigins);

        glDisable(GL_DEPTH_TEST);
        glBindVertexArray(fullscreenVao_);
        renderBloomPasses();
        renderCompositePass(engineLightsPos);
        glBindVertexArray(0);
    }

    void interface() {
        if (!opts_.showUI)
            return;

        const auto size = window_.getSize();
        ImGui::SetNextWindowPos(ImVec2(float(size.x) - 336.f, 18.f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(318.f, 0.f), ImGuiCond_Always);
        ImGui::Begin("Patrouille Impériale - Contrôles", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::PushItemWidth(155.f);

        ImGui::TextDisabled("Éclairage et atmosphère");
        const char* names[] = {"Patrouille", "Soleil rasant", "Poursuite sombre"};
        if (ImGui::Combo("Ambiance", &preset_, names, 3))
            applyPreset(preset_);
        ImGui::SliderFloat("Émission", &atmo_.emissiveBoost, 0.f, 4.f, "%.2f");
        ImGui::SliderFloat("Exposition", &atmo_.exposure, 0.3f, 2.5f, "%.2f");
        ImGui::SliderFloat("Bloom", &atmo_.bloomStrength, 0.f, 1.4f, "%.2f");
        ImGui::SliderFloat("Poussière", &atmo_.fogDensity, 0.f, 0.05f, "%.3f");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextDisabled("Techniques de rendu");
        ImGui::Checkbox("Rayons volumétriques", &opts_.shafts);
        ImGui::Checkbox("Diffusion spatiale", &opts_.fog);
        ImGui::Checkbox("Ombres PCF", &opts_.shadows);
        ImGui::Checkbox("Traînées & poussière", &opts_.particles);
        ImGui::Checkbox("Tirs laser", &opts_.lasers);
        ImGui::SliderFloat("Relief normal map", &opts_.normalStrength, 0.f, 1.8f, "%.2f");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextDisabled("Navigation");
        ImGui::SliderFloat("Vitesse vol", &opts_.flightSpeed, 0.f, 2.5f, "%.2f");
        ImGui::Checkbox("Orbite lente", &opts_.orbit);
        ImGui::SameLine();
        ImGui::Checkbox("Pause", &opts_.paused);
        if (ImGui::Button("Vue initiale (R)"))
            cam_.reset();

        ImGui::TextDisabled("Souris/flèches : orbite | W/S : zoom");
        ImGui::TextDisabled("H : UI | P : pause | F12 : capture");
        ImGui::TextDisabled("%.1f ms (%.0f FPS)", 1000.f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);

        ImGui::PopItemWidth();
        ImGui::End();
    }

    void runSelfTestStep() {
        switch (frame_) {
        case 10: window_.setSize({960, 600}); applyPreset(1); break;
        case 25: opts_.fog = false; opts_.shadows = false; opts_.particles = false; opts_.lasers = false; atmo_.bloomStrength = 0.f; break;
        case 40: window_.setSize({1280, 720}); opts_.fog = true; opts_.shadows = true; opts_.particles = true; opts_.lasers = true; applyPreset(2); break;
        case 60: window_.setSize({1440, 900}); opts_.shafts = false; opts_.normalStrength = 0.f; break;
        case 75: opts_.shafts = true; opts_.normalStrength = 1.f; applyPreset(0); break;
        default: break;
        }
    }

public:
    void init() override {
        parseArguments();
        root_ = locateAssets();

        loadShaders();
        loadGltf(deathStar_, root_ / "models/death_star_-_star_wars/scene.gltf", root_);
        loadGltf(tiein_, root_ / "models/star_wars_tiein_interceptor/scene.gltf", root_);
        makeLaserBolt(laserBolt_);

        createSquadron();
        applyPreset(preset_);
        createParticles();
        createShadowTarget();
        glGenVertexArrays(1, &fullscreenVao_);

        ImGui::StyleColorsDark();
        auto& style = ImGui::GetStyle();
        style.WindowRounding = 5.f;
        style.FrameRounding = 3.f;
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.06f, 0.09f, 0.86f);
        style.Colors[ImGuiCol_CheckMark] = ImVec4(0.88f, 0.32f, 0.24f, 1.f);
        style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.72f, 0.28f, 0.24f, 1.f);
        ImGui::GetIO().IniFilename = nullptr;

        setKeybindMessage("Glisser gauche / fleches / A D : orbite. Molette / W S : zoom.\nH : interface. P : pause. R : vue initiale. F12 : capture. Echap : quitter.");
        std::cout << "ORBITAL PATROL : Etoile de la Mort (" << deathStar_.parts.size()
                  << " maillages) + " << squadron_.size() << " TIE/in Interceptors.\n";
    }

    void drawFrame() override {
        if (cli_.selfTest)
            runSelfTestStep();

        auto size = window_.getSize();
        if (size.x == 0 || size.y == 0)
            return;

        targets_.resize(int(size.x), int(size.y));

        float dt = glm::clamp(deltaTime_, 0.f, 0.1f);
        if (cli_.fixedTime >= 0.f)
            flightTime_ = cli_.fixedTime * opts_.flightSpeed;
        else if (!opts_.paused)
            flightTime_ += dt * opts_.flightSpeed;

        updateCamera(dt);
        render();
        interface();
    }

    void onFrameRendered() override {
        if (cli_.screenshotRequested) {
            fs::create_directories("screenshots");
            if (!captureCurrentFrame(GL_BACK).saveToFile("screenshots/tie_patrol_" + std::to_string(frame_) + ".png"))
                throw std::runtime_error("Echec de capture F12.");
            cli_.screenshotRequested = false;
        }
        if (cli_.validate) {
            GLenum error = glGetError();
            if (error != GL_NO_ERROR)
                throw std::runtime_error("Erreur OpenGL : " + std::to_string(static_cast<unsigned>(error)));
        }
        if (cli_.maxFrames > 0 && frame_ + 1 >= cli_.maxFrames) {
            if (!cli_.capture.empty()) {
                auto parent = fs::path(cli_.capture).parent_path();
                if (!parent.empty())
                    fs::create_directories(parent);
                if (!captureCurrentFrame(GL_BACK).saveToFile(cli_.capture))
                    throw std::runtime_error("Echec de capture.");
            }
            std::cout << "Validation terminee : " << frame_ + 1 << " trames.\n";
            requestClose();
        }
    }

    void onKeyPress(const sf::Event::KeyPressed& key) override {
        using K = sf::Keyboard::Key;
        if (ImGui::GetIO().WantCaptureKeyboard)
            return;

        switch (key.code) {
        case K::Escape: requestClose(); break;
        case K::H: opts_.showUI = !opts_.showUI; break;
        case K::P: opts_.paused = !opts_.paused; break;
        case K::R: cam_.reset(); break;
        case K::F12: cli_.screenshotRequested = true; break;
        default: break;
        }
    }

    void onMouseButtonPress(const sf::Event::MouseButtonPressed& e) override {
        if (e.button == sf::Mouse::Button::Left && !ImGui::GetIO().WantCaptureMouse)
            cam_.dragging = true;
    }

    void onMouseButtonRelease(const sf::Event::MouseButtonReleased& e) override {
        if (e.button == sf::Mouse::Button::Left)
            cam_.dragging = false;
    }

    void onMouseMove(const sf::Event::MouseMoved& e) override {
        if (cam_.dragging && window_.hasFocus()) {
            cam_.yaw -= float(e.position.x) * 0.005f;
            cam_.elevation += float(e.position.y) * 0.004f;
        }
    }

    void onMouseScroll(const sf::Event::MouseWheelScrolled& e) override {
        if (!ImGui::GetIO().WantCaptureMouse)
            cam_.distance -= e.delta * 0.8f;
    }

    void onClose() override {
        if (cli_.released)
            return;
        cli_.released = true;

        targets_.destroy();
        deathStar_.destroy();
        tiein_.destroy();
        laserBolt_.destroy();

        surface_.destroy();
        shadow_.destroy();
        bloom_.destroy();
        composite_.destroy();
        particles_.destroy();

        glDeleteTextures(1, &shadowDepth_);
        glDeleteFramebuffers(1, &shadowFbo_);
        glDeleteVertexArrays(1, &fullscreenVao_);
        glDeleteVertexArrays(1, &particleVao_);
        glDeleteBuffers(1, &particleVbo_);
    }
};

int main(int argc, char* argv[]) {
    try {
        WindowSettings settings;
        settings.videoMode = sf::VideoMode({1440, 900});
        settings.fps = 60;
        settings.context.depthBits = 24;
        settings.context.stencilBits = 0;
        settings.context.antiAliasingLevel = 0;
        settings.context.majorVersion = 3;
        settings.context.minorVersion = 3;
        settings.context.attributeFlags = sf::ContextSettings::Attribute::Core;

        App app;
        app.run(argc, argv, "TP4 INF2705 - Patrouille TIE/in & Etoile de la Mort", settings);
    } catch (const std::exception& error) {
        std::cerr << "TP4 : " << error.what() << '\n';
        return 1;
    }
}
