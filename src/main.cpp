#include <iostream>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui/imgui.h>
#include <inf2705/OpenGLApplication.hpp>
#include "Renderer.hpp"

using namespace forest;
namespace fs = std::filesystem;

struct Instance { mat4 model; vec3 tint; float emission; };

class App : public OpenGLApplication {
    Program surface_, shadow_, bloom_, composite_, particles_;
    Mesh mushroom_, ground_;
    RenderTargets targets_;
    std::array<GLuint,5> textures_{};
    GLuint shadowFbo_=0, shadowDepth_=0, fullscreenVao_=0, sporeVao_=0, sporeVbo_=0;
    std::vector<Instance> colony_;
    mat4 lightVP_{1}, vp_{1};
    vec3 eye_{0};
    float time_=0, yaw_=.55f, elevation_=.23f, distance_=18.f;
    float exposure_=1.45f, bloomStrength_=.65f, fogDensity_=.045f, emission_=3.4f, normalStrength_=1.f;
    bool paused_=false, orbit_=false, showUI_=true, fog_=true, shafts_=true, shadows_=true, spores_=true;
    bool dragging_=false, released_=false, validate_=false, selfTest_=false, screenshotRequested_=false;
    int maxFrames_=0, preset_=0;
    float fixedTime_=-1;
    std::string capture_;
    fs::path root_;
    static constexpr int shadowSize_=2048;
    static constexpr int sporeCount_=1100;

    fs::path locateAssets() {
        std::vector<fs::path> candidates{fs::current_path(),fs::current_path()/".."};
        fs::path exe=fs::absolute(argv_[0]).parent_path();
        candidates.insert(candidates.end(),{exe,exe/"..",exe/"../.."});
#ifdef MYCELIUM_SOURCE_DIR
        candidates.emplace_back(MYCELIUM_SOURCE_DIR);
#endif
        for(const auto& path:candidates)
            if(fs::exists(path/"models/mushroom.ply") && (fs::exists(path/"shaders") || fs::exists(path/"src/shaders")))
                return fs::weakly_canonical(path);
        throw std::runtime_error("Assets introuvables. Lancer depuis la racine du projet ou le dossier de compilation.");
    }
    void parseArguments() {
        for(int i=1;i<argc_;++i) {
            std::string arg=argv_[i];
            auto value=[&]() -> std::string {
                if(i+1>=argc_) throw std::runtime_error("Valeur manquante pour "+arg);
                return argv_[++i];
            };
            if(arg=="--frames") maxFrames_=std::stoi(value());
            else if(arg=="--capture") capture_=value();
            else if(arg=="--time") fixedTime_=std::stof(value());
            else if(arg=="--preset") preset_=std::stoi(value());
            else if(arg=="--no-ui") showUI_=false;
            else if(arg=="--validate") validate_=true;
            else if(arg=="--self-test") { selfTest_=true; validate_=true; maxFrames_=90; }
            else throw std::runtime_error("Option inconnue : "+arg);
        }
        if(maxFrames_<0 || preset_<0 || preset_>2 || !std::isfinite(fixedTime_))
            throw std::runtime_error("Arguments hors limites.");
    }
    void applyPreset(int preset) {
        preset_=preset;
        if(preset==0) { exposure_=1.45f; bloomStrength_=.65f; fogDensity_=.045f; emission_=3.4f; }
        if(preset==1) { exposure_=1.15f; bloomStrength_=.9f; fogDensity_=.075f; emission_=4.8f; }
        if(preset==2) { exposure_=1.7f; bloomStrength_=.35f; fogDensity_=.022f; emission_=2.2f; }
    }
    void createColony() {
        auto add=[&](vec3 p,float scale,float rotation,vec3 tint,float power) {
            p.y+=groundHeight(p.x,p.z);
            mat4 m=glm::translate(mat4(1),p)*glm::rotate(mat4(1),rotation,vec3(0,1,0));
            m=glm::scale(m,vec3(scale));
            colony_.push_back({m,tint,power});
        };
        add({0,0,0},1.25f,.4f,{.10f,1.f,.72f},1.f);
        add({-5,0,3},.48f,1.8f,{1.f,.16f,.38f},.8f);
        add({4,0,1.5f},.58f,-1.f,{.18f,.55f,1.f},1.f);
        add({-2.8f,0,4.6f},.25f,.3f,{.15f,1.f,.64f},1.3f);
        add({2,0,5},.22f,2.5f,{1.f,.58f,.14f},1.1f);
        add({-6.5f,0,-4},.8f,2.f,{.08f,.44f,.5f},.3f);
        add({6,0,-5},1.f,-.5f,{.1f,.38f,.42f},.25f);
        // Une seconde couronne sombre donne une profondeur sans reprendre une scene de TP.
        std::mt19937 rng(2705);
        std::uniform_real_distribution<float> u(0,1);
        for(int i=0;i<17;++i) {
            float a=float(i)/17.f*6.283185f, r=28.f+u(rng)*5.f;
            add({std::sin(a)*r,0,std::cos(a)*r},1.3f+u(rng)*.7f,u(rng)*6.28f,{.07f,.3f,.35f},.08f);
        }
    }
    void createSpores() {
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> u(0,1);
        std::vector<vec4> seeds;
        for(int i=0;i<sporeCount_;++i) {
            float a=u(rng)*6.283185f, r=std::sqrt(u(rng))*13.f;
            seeds.emplace_back(std::sin(a)*r,std::cos(a)*r,u(rng),u(rng));
        }
        glGenVertexArrays(1,&sporeVao_); glBindVertexArray(sporeVao_);
        glGenBuffers(1,&sporeVbo_); glBindBuffer(GL_ARRAY_BUFFER,sporeVbo_);
        glBufferData(GL_ARRAY_BUFFER,seeds.size()*sizeof(vec4),seeds.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,sizeof(vec4),nullptr);
        glBindVertexArray(0);
    }
    void drawGeometry(const Program& program, bool depthOnly) {
        program.set("model",mat4(1));
        if(!depthOnly) { program.set("material",1); program.set("tint",vec3(.1f,.8f,.65f)); }
        ground_.draw();
        if(!depthOnly) program.set("material",0);
        for(const auto& instance:colony_) {
            program.set("model",instance.model);
            if(!depthOnly) {
                program.set("tint",instance.tint);
                program.set("emissionStrength",instance.emission*emission_);
            }
            mushroom_.draw();
        }
    }
    void updateCamera(float dt) {
        if(orbit_ && !paused_) yaw_+=dt*.055f;
        if(!ImGui::GetIO().WantCaptureKeyboard && window_.hasFocus()) {
            using K=sf::Keyboard::Key;
            float turn=dt*.8f;
            if(sf::Keyboard::isKeyPressed(K::Left) || sf::Keyboard::isKeyPressed(K::A)) yaw_-=turn;
            if(sf::Keyboard::isKeyPressed(K::Right) || sf::Keyboard::isKeyPressed(K::D)) yaw_+=turn;
            if(sf::Keyboard::isKeyPressed(K::Up)) elevation_+=turn*.5f;
            if(sf::Keyboard::isKeyPressed(K::Down)) elevation_-=turn*.5f;
            if(sf::Keyboard::isKeyPressed(K::W)) distance_-=dt*5.f;
            if(sf::Keyboard::isKeyPressed(K::S)) distance_+=dt*5.f;
        }
        elevation_=glm::clamp(elevation_,.06f,1.2f);
        distance_=glm::clamp(distance_,7.f,24.f);
        vec3 target(0,2.8f,0);
        eye_=target+distance_*vec3(std::cos(elevation_)*std::sin(yaw_),std::sin(elevation_),std::cos(elevation_)*std::cos(yaw_));
        float aspect=float(targets_.width)/targets_.height;
        vp_=glm::perspective(glm::radians(48.f),aspect,.15f,100.f)*glm::lookAt(eye_,target,vec3(0,1,0));
    }
    void render() {
        glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
        if(shadows_ || (fog_ && shafts_)) {
            glBindFramebuffer(GL_FRAMEBUFFER,shadowFbo_);
            glViewport(0,0,shadowSize_,shadowSize_); glClear(GL_DEPTH_BUFFER_BIT);
            shadow_.use(); shadow_.set("lightVP",lightVP_);
            glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(2.f,4.f);
            drawGeometry(shadow_,true);
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,targets_.fbo);
        glViewport(0,0,targets_.width,targets_.height);
        glClearColor(.002f,.006f,.018f,1.f); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        surface_.use(); surface_.set("viewProjection",vp_); surface_.set("lightVP",lightVP_);
        surface_.set("eye",eye_); surface_.set("time",time_); surface_.set("shadows",int(shadows_));
        surface_.set("normalStrength",normalStrength_);
        const char* samplers[]={"albedoMap","normalMap","emissionMap","roughnessMap","aoMap"};
        for(int i=0;i<5;++i) { bindTexture(textures_[i],i); surface_.set(samplers[i],i); }
        bindTexture(shadowDepth_,5); surface_.set("shadowMap",5);
        drawGeometry(surface_,false);
        if(spores_) {
            particles_.use(); particles_.set("viewProjection",vp_); particles_.set("time",time_);
            particles_.set("height",float(targets_.height));
            glEnable(GL_PROGRAM_POINT_SIZE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            glDepthMask(GL_FALSE); glBindVertexArray(sporeVao_); glDrawArrays(GL_POINTS,0,sporeCount_);
            glDepthMask(GL_TRUE); glDisable(GL_BLEND);
        }
        glDisable(GL_DEPTH_TEST); glBindVertexArray(fullscreenVao_);
        bloom_.use(); bloom_.set("source",0);
        glViewport(0,0,std::max(targets_.width/2,1),std::max(targets_.height/2,1));
        for(int pass=0;pass<10;++pass) {
            int target=pass%2;
            glBindFramebuffer(GL_FRAMEBUFFER,targets_.blurFbo[target]);
            bindTexture(pass==0?targets_.color:targets_.blur[1-target],0);
            bloom_.set("extractBright",int(pass==0));
            bloom_.set("direction",pass%2==0?vec2(1,0):vec2(0,1));
            glDrawArrays(GL_TRIANGLES,0,3);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,0); glViewport(0,0,targets_.width,targets_.height);
        composite_.use();
        bindTexture(targets_.color,0); composite_.set("scene",0);
        bindTexture(targets_.blur[1],1); composite_.set("bloomMap",1);
        bindTexture(targets_.depth,2); composite_.set("depthMap",2);
        bindTexture(shadowDepth_,3); composite_.set("shadowMap",3);
        composite_.set("inverseVP",glm::inverse(vp_)); composite_.set("lightVP",lightVP_);
        composite_.set("eye",eye_); composite_.set("time",time_);
        composite_.set("exposure",exposure_); composite_.set("bloomStrength",bloomStrength_);
        composite_.set("fogDensity",fogDensity_); composite_.set("fogEnabled",int(fog_));
        composite_.set("shaftsEnabled",int(shafts_));
        glDrawArrays(GL_TRIANGLES,0,3); glBindVertexArray(0);
    }
    void interface() {
        if(!showUI_) return;
        const auto size=window_.getSize();
        ImGui::SetNextWindowPos(ImVec2(28,25),ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0);
        ImGui::Begin("Title",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground);
        ImGui::TextColored(ImVec4(.35f,.9f,.76f,1),"I N F 2 7 0 5   /   A P P L I C A T I O N S   C R E A T I V E S");
        ImGui::SetWindowFontScale(2.6f); ImGui::TextUnformatted("MYCELIUM"); ImGui::SetWindowFontScale(1.f);
        ImGui::TextColored(ImVec4(.65f,.76f,.8f,1),"La foret respire, la nuit s'eveille.");
        ImGui::End();
        ImGui::SetNextWindowPos(ImVec2(float(size.x)-337,25),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(310,0),ImGuiCond_Always);
        ImGui::Begin("Observatoire",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);
        ImGui::PushItemWidth(140);
        ImGui::TextColored(ImVec4(.35f,.9f,.76f,1),"01 / ATMOSPHERE");
        const char* names[]={"Clairiere","Reve abyssal","Clair de lune"};
        if(ImGui::Combo("Ambiance",&preset_,names,3)) applyPreset(preset_);
        ImGui::SliderFloat("Emission",&emission_,0,7,"%.2f");
        ImGui::SliderFloat("Exposition",&exposure_,.3f,3,"%.2f");
        ImGui::SliderFloat("Bloom",&bloomStrength_,0,1.6f,"%.2f");
        ImGui::SliderFloat("Brume",&fogDensity_,0,.14f,"%.3f");
        ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
        ImGui::TextColored(ImVec4(.35f,.9f,.76f,1),"02 / COMPARER LES TECHNIQUES");
        ImGui::Checkbox("Integration volumetrique",&fog_);
        ImGui::Checkbox("Ombres dans la brume",&shafts_);
        ImGui::Checkbox("Ombres PCF",&shadows_);
        ImGui::Checkbox("Spores lumineuses",&spores_);
        ImGui::SliderFloat("Relief normal map",&normalStrength_,0,1.5f,"%.2f");
        ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
        ImGui::TextColored(ImVec4(.35f,.9f,.76f,1),"03 / EXPLORER");
        ImGui::Checkbox("Orbite lente",&orbit_); ImGui::SameLine(); ImGui::Checkbox("Pause",&paused_);
        if(ImGui::Button("Vue initiale")) { yaw_=.55f; elevation_=.23f; distance_=18.f; }
        ImGui::TextDisabled("Glisser : orbite | Molette : zoom");
        ImGui::TextDisabled("H : interface | P : pause");
        ImGui::TextDisabled("F12 : capture");
        ImGui::TextDisabled("%.1f ms / %.0f FPS",1000.f/ImGui::GetIO().Framerate,ImGui::GetIO().Framerate);
        ImGui::PopItemWidth();
        ImGui::End();
        ImGui::SetNextWindowPos(ImVec2(30,float(size.y)-44),ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0);
        ImGui::Begin("Footer",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground);
        ImGui::TextColored(ImVec4(.5f,.68f,.7f,1),"JARDIN NOCTURNE     /     1 100 SPORES     /     LUMIERE VIVANTE");
        ImGui::End();
    }
public:
    void init() override {
        parseArguments(); applyPreset(preset_); root_=locateAssets();
        fs::path s=fs::exists(root_/"shaders")?root_/"shaders":root_/"src/shaders";
        surface_.load(s/"scene.vert.glsl",s/"scene.frag.glsl");
        shadow_.load(s/"shadow.vert.glsl",s/"shadow.frag.glsl");
        bloom_.load(s/"fullscreen.vert.glsl",s/"bloom.frag.glsl");
        composite_.load(s/"fullscreen.vert.glsl",s/"composite.frag.glsl");
        particles_.load(s/"particles.vert.glsl",s/"particles.frag.glsl");
        loadMushroom(mushroom_,root_/"models/mushroom.ply"); makeGround(ground_);
        const char* names[]={"BaseColor","Normal","Emissive","Roughness","AO"};
        for(int i=0;i<5;++i) textures_[i]=loadTexture(root_/"textures"/(std::string("tree_mushroom_")+names[i]+".png"));
        createColony(); createSpores(); glGenVertexArrays(1,&fullscreenVao_);
        shadowDepth_=makeTexture(shadowSize_,shadowSize_,true);
        glGenFramebuffers(1,&shadowFbo_); glBindFramebuffer(GL_FRAMEBUFFER,shadowFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,shadowDepth_,0);
        glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE); checkFramebuffer(); glBindFramebuffer(GL_FRAMEBUFFER,0);
        lightVP_=glm::ortho(-24.f,24.f,-24.f,24.f,1.f,85.f)*glm::lookAt(vec3(-22,38,17),vec3(0,0,0),vec3(0,1,0));
        ImGui::StyleColorsDark(); auto& style=ImGui::GetStyle();
        style.WindowRounding=9; style.FrameRounding=4; style.WindowPadding=ImVec2(16,16);
        style.ItemSpacing=ImVec2(8,10);
        style.Colors[ImGuiCol_WindowBg]=ImVec4(.025f,.055f,.065f,.92f);
        style.Colors[ImGuiCol_CheckMark]=ImVec4(.3f,.9f,.7f,1);
        style.Colors[ImGuiCol_SliderGrab]=ImVec4(.2f,.7f,.6f,1);
        ImGui::GetIO().IniFilename=nullptr;
        setKeybindMessage("Glisser gauche / fleches / A D : orbite. Molette / W S : zoom.\nH : interface. P : pause. R : vue initiale. F12 : capture. Echap : quitter.");
        std::cout<<"MYCELIUM : "<<colony_.size()<<" arbres, "<<mushroom_.count/3<<" triangles par arbre.\n";
    }
    void drawFrame() override {
        if(selfTest_) {
            if(frame_==10) { window_.setSize({960,600}); applyPreset(1); }
            if(frame_==25) { fog_=false; shadows_=false; spores_=false; bloomStrength_=0; }
            if(frame_==40) { window_.setSize({1280,720}); fog_=true; shadows_=true; spores_=true; applyPreset(2); }
            if(frame_==60) { window_.setSize({1440,900}); shafts_=false; normalStrength_=0; }
            if(frame_==75) { shafts_=true; normalStrength_=1; applyPreset(0); }
        }
        auto size=window_.getSize();
        if(size.x==0 || size.y==0) return;
        targets_.resize(int(size.x),int(size.y));
        float dt=glm::clamp(deltaTime_,0.f,.1f);
        if(fixedTime_>=0) time_=fixedTime_;
        else if(!paused_) time_+=dt;
        updateCamera(dt); render(); interface();
    }
    void onFrameRendered() override {
        if(screenshotRequested_) {
            fs::create_directories("screenshots");
            if(!captureCurrentFrame(GL_BACK).saveToFile("screenshots/mycelium_"+std::to_string(frame_)+".png"))
                throw std::runtime_error("Echec de capture F12.");
            screenshotRequested_=false;
        }
        if(validate_) {
            GLenum error=glGetError();
            if(error!=GL_NO_ERROR) throw std::runtime_error("Erreur OpenGL : "+std::to_string(static_cast<unsigned>(error)));
        }
        if(maxFrames_>0 && frame_+1>=maxFrames_) {
            if(!capture_.empty()) {
                auto parent=fs::path(capture_).parent_path();
                if(!parent.empty()) fs::create_directories(parent);
                if(!captureCurrentFrame(GL_BACK).saveToFile(capture_)) throw std::runtime_error("Echec de capture.");
            }
            std::cout<<"Validation terminee : "<<frame_+1<<" trames.\n";
            requestClose();
        }
    }
    void onKeyPress(const sf::Event::KeyPressed& key) override {
        using K=sf::Keyboard::Key;
        if(ImGui::GetIO().WantCaptureKeyboard) return;
        switch(key.code) {
        case K::Escape: requestClose(); break;
        case K::H: showUI_=!showUI_; break;
        case K::P: paused_=!paused_; break;
        case K::R: yaw_=.55f; elevation_=.23f; distance_=18.f; break;
        case K::F12: screenshotRequested_=true; break;
        default: break;
        }
    }
    void onMouseButtonPress(const sf::Event::MouseButtonPressed& e) override {
        if(e.button==sf::Mouse::Button::Left && !ImGui::GetIO().WantCaptureMouse) dragging_=true;
    }
    void onMouseButtonRelease(const sf::Event::MouseButtonReleased& e) override {
        if(e.button==sf::Mouse::Button::Left) dragging_=false;
    }
    void onMouseMove(const sf::Event::MouseMoved& e) override {
        if(dragging_ && window_.hasFocus()) { yaw_-=float(e.position.x)*.005f; elevation_+=float(e.position.y)*.004f; }
    }
    void onMouseScroll(const sf::Event::MouseWheelScrolled& e) override {
        if(!ImGui::GetIO().WantCaptureMouse) distance_-=e.delta*.8f;
    }
    void onClose() override {
        if(released_) return;
        released_=true;
        targets_.destroy(); mushroom_.destroy(); ground_.destroy();
        surface_.destroy(); shadow_.destroy(); bloom_.destroy(); composite_.destroy(); particles_.destroy();
        glDeleteTextures(5,textures_.data()); glDeleteTextures(1,&shadowDepth_);
        glDeleteFramebuffers(1,&shadowFbo_); glDeleteVertexArrays(1,&fullscreenVao_);
        glDeleteVertexArrays(1,&sporeVao_); glDeleteBuffers(1,&sporeVbo_);
    }
};

int main(int argc,char* argv[]) {
    try {
        WindowSettings settings;
        settings.videoMode=sf::VideoMode({1440,900}); settings.fps=60;
        settings.context.depthBits=24; settings.context.stencilBits=0; settings.context.antiAliasingLevel=0;
        settings.context.majorVersion=3; settings.context.minorVersion=3;
        settings.context.attributeFlags=sf::ContextSettings::Attribute::Core;
        App app; app.run(argc,argv,"MYCELIUM | Jardin nocturne",settings);
    } catch(const std::exception& error) {
        std::cerr<<"MYCELIUM : "<<error.what()<<'\n'; return 1;
    }
}
