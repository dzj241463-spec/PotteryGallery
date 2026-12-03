#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include "graphics.hpp"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace gallery;
constexpr float panelWidth=316.f;
constexpr float roomHalfWidth=8.5f, roomHeight=6.7f;
constexpr float roomBack=-10.f, roomFront=12.f;
constexpr float roomDepth=roomFront-roomBack, roomCenter=(roomBack+roomFront)*.5f;
constexpr float lightHeight=5.64f, plinthReveal=.085f;
struct Plinth {
    glm::vec3 center, size, color;
};
constexpr std::array<Plinth,4> plinths={{
    {{-4.25f,0,-.65f},{4.45f,1.03f,2.42f},{.55f,.50f,.42f}},
    {{-.38f,0,-6.38f},{5.55f,1.22f,2.25f},{.53f,.50f,.44f}},
    {{2.25f,0,1.35f},{2.38f,1.17f,2.40f},{.29f,.28f,.24f}},
    {{5.30f,0,-4.08f},{2.22f,1.46f,2.28f},{.52f,.48f,.41f}}
}};
struct Placement {
    glm::vec2 xz;
    int plinth;
    glm::vec2 lampOffset;
};
constexpr std::array<Placement,kObjectCount> placements={{
    {{-5.30f,-.92f},0,{-.48f,1.60f}},
    {{-1.72f,-6.55f},1,{-.65f,1.75f}},
    {{ 1.04f,-6.30f},1,{ .55f,1.65f}},
    {{-3.18f,-.43f},0,{ .40f,1.75f}},
    {{ 2.25f, 1.35f},2,{-.85f,1.95f}},
    {{ 5.30f,-4.08f},3,{ .52f,1.65f}}
}};
const glm::vec3 defaultColors[6]={{.22f,.35f,.30f},{.63f,.43f,.26f},{.285f,.235f,.115f},
    {.40f,.43f,.345f},{.044f,.29f,.224f},{.62f,.69f,.65f}};
constexpr float defaultRoughness[6]={.28f,.38f,.37f,.28f,.23f,.25f};
constexpr float defaultRotations[6]={-22.f,15.f,0,6.f,0,0};
constexpr int defaultPatterns[6]={0,0,0,0,0,0};
const char* const museumSources[6]={
    "https://www.dpm.org.cn/collection/ceramic/227561.html",
    "https://www.chnmuseum.cn/zp/zpml/csp/202203/t20220315_254285.shtml",
    "https://www.chnmuseum.cn/portals/0/web/zt/100n/guobao_content-7.html?id=29",
    "https://www.dpm.org.cn/collection/ceramic/226931.html",
    "",
    "https://www.npbwg.org.cn/diancang/ciqi/2025/0522/1618.html"};
const ImVec4 accent(.88f,.69f,.39f,1.f);
constexpr float cameraPadding=.24f;
struct Bounds {
    glm::vec3 minimum,maximum;
    bool contains(glm::vec3 point) const {
        return glm::all(glm::greaterThan(point,minimum-glm::vec3(cameraPadding))) &&
               glm::all(glm::lessThan(point,maximum+glm::vec3(cameraPadding)));
    }
};
bool cameraBlocked(glm::vec3 point,const std::vector<Bounds>& obstacles) {
    return std::any_of(obstacles.begin(),obstacles.end(),
        [point](const Bounds& bounds) {return bounds.contains(point);});
}

ImFont* loadFont(ImFontAtlas& atlas,const std::filesystem::path& path,float size) {
    // Read with a native filesystem path so Unicode extraction folders work on Windows.
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file) return nullptr;
    const auto count=static_cast<std::streamoff>(file.tellg());
    if(count<=0 || count>16*1024*1024) return nullptr;
    void* data=ImGui::MemAlloc(static_cast<std::size_t>(count));
    if(!data) return nullptr;
    file.seekg(0);
    if(!file.read(static_cast<char*>(data),count)) {
        ImGui::MemFree(data);
        return nullptr;
    }
    return atlas.AddFontFromMemoryTTF(data,static_cast<int>(count),size);
}

struct Camera {
    glm::vec3 position{.15f,3.68f,10.90f};
    float yaw=-90.f,pitch=-14.7f,fov=55.f;
    glm::vec3 forward() const {
        return glm::normalize(glm::vec3(std::cos(glm::radians(yaw))*std::cos(glm::radians(pitch)),
            std::sin(glm::radians(pitch)),std::sin(glm::radians(yaw))*std::cos(glm::radians(pitch))));
    }
    glm::mat4 view() const {return glm::lookAt(position,position+forward(),glm::vec3(0,1,0));}
    void lookAt(glm::vec3 target) {
        glm::vec3 direction=glm::normalize(target-position);
        yaw=glm::degrees(std::atan2(direction.z,direction.x));
        pitch=glm::degrees(std::asin(direction.y));
    }
    void clamp() {
        position=glm::clamp(position,glm::vec3(-roomHalfWidth+.45f,.7f,roomBack+.45f),
                           glm::vec3(roomHalfWidth-.45f,roomHeight-.65f,roomFront-.45f));
    }
    void resolveCollisions(const std::vector<Bounds>& obstacles) {
        clamp();
        if(!cameraBlocked(position,obstacles))return;
        const glm::vec3 origin=position;
        glm::vec3 nearest=Camera{}.position;
        float best=glm::dot(nearest-origin,nearest-origin);
        // Choose an exit that also clears overlapping plinth and pottery bounds.
        for(const auto& bounds:obstacles) {
            if(!bounds.contains(origin))continue;
            for(int axis=0;axis<3;++axis) for(int side=0;side<2;++side) {
                position=origin;
                position[axis]=side==0?bounds.minimum[axis]-cameraPadding-.001f:
                                       bounds.maximum[axis]+cameraPadding+.001f;
                clamp();
                const float distance=glm::dot(position-origin,position-origin);
                if(distance<best&&!cameraBlocked(position,obstacles)) {
                    best=distance;
                    nearest=position;
                }
            }
        }
        position=nearest;
    }
    void move(glm::vec3 displacement,const std::vector<Bounds>& obstacles) {
        resolveCollisions(obstacles);
        // Bounded steps prevent crossing an obstacle at sprint speed or after a slow frame.
        const int steps=std::max(1,static_cast<int>(std::ceil(glm::length(displacement)/.08f)));
        const glm::vec3 step=displacement/static_cast<float>(steps);
        for(int i=0;i<steps;++i) for(int axis=0;axis<3;++axis) {
            const glm::vec3 previous=position;
            position[axis]+=step[axis];
            clamp();
            if(cameraBlocked(position,obstacles))position=previous;
        }
    }

};
struct Exhibit {
    PotteryParameters parameters;
    Mesh mesh;
    glm::vec3 color;
    float rotation=0;
    int texture=1;
    float roughness=.25f;
    bool toon=false;
    float collisionRadius=0.f;
};

class Application {
public:
    Application(GLFWwindow* window,const std::filesystem::path& base):window(window),base(base),shader(base/"shaders") {
        cube.upload(makeCube());
        spotLevels.fill(1.f);
        shader.use();
        shader.set("uTexture",0);
        shader.set("uShadows",1);
        shader.set("uRoomLimits",glm::vec3(roomHalfWidth,roomBack,roomFront));
        for(int i=0;i<static_cast<int>(plinths.size());++i) {
            const auto& p=plinths[i];
            plinthMeshes[i].upload(makeBeveledBox(p.size-glm::vec3(0,plinthReveal,0),.045f));
            const std::string footprint="uPlinths["+std::to_string(i)+"]";
            shader.set((footprint+".center").c_str(),glm::vec2(p.center.x,p.center.z));
            shader.set((footprint+".halfSize").c_str(),glm::vec2(p.size.x,p.size.z)*.5f);
        }
        for(int i=0;i<kObjectCount;++i) {
            const std::string spot="uSpots["+std::to_string(i)+"]";
            const glm::vec3 lamp=lampPosition(i);
            const glm::vec3 target=objectPosition(i)+glm::vec3(0,.85f,0);
            shader.set((spot+".position").c_str(),lamp);
            shader.set((spot+".target").c_str(),target);
            lightViews[i]=glm::lookAt(lamp,target,glm::vec3(0,1,0));
            const std::string matrix="uLightVP["+std::to_string(i)+"]";
            shader.set(matrix.c_str(),lightProjection*lightViews[i]);
        }
        for(int i=0;i<static_cast<int>(textures.size());++i)textures[i]=makeTexture(i);
        for(int i=0;i<6;++i) {
            objects[i].parameters.shape=i;
            objects[i].color=defaultColors[i];
            objects[i].texture=defaultPatterns[i];
            objects[i].roughness=defaultRoughness[i];
            objects[i].rotation=defaultRotations[i];
            rebuildObject(i);
        }
        resetCamera();
        ImGuiStyle& style=ImGui::GetStyle();
        style.WindowRounding=12;style.FrameRounding=5;style.GrabRounding=5;
        style.WindowPadding=ImVec2(20,18);style.FramePadding=ImVec2(9,7);
        style.ItemSpacing=ImVec2(8,9);style.ScrollbarSize=10;
        style.Colors[ImGuiCol_WindowBg]=ImVec4(.075f,.09f,.095f,.97f);
        style.Colors[ImGuiCol_Text]=ImVec4(.92f,.91f,.86f,1);
        style.Colors[ImGuiCol_TextDisabled]=ImVec4(.58f,.62f,.61f,1);
        style.Colors[ImGuiCol_Border]=ImVec4(.26f,.30f,.29f,.50f);
        style.Colors[ImGuiCol_FrameBg]=ImVec4(.15f,.18f,.18f,1);
        style.Colors[ImGuiCol_FrameBgHovered]=ImVec4(.23f,.27f,.26f,1);
        style.Colors[ImGuiCol_FrameBgActive]=ImVec4(.26f,.31f,.29f,1);
        style.Colors[ImGuiCol_Button]=ImVec4(.22f,.29f,.27f,1);
        style.Colors[ImGuiCol_ButtonHovered]=ImVec4(.32f,.41f,.35f,1);
        style.Colors[ImGuiCol_ButtonActive]=ImVec4(.40f,.49f,.39f,1);
        style.Colors[ImGuiCol_SliderGrab]=accent;
        style.Colors[ImGuiCol_SliderGrabActive]=ImVec4(1,.80f,.48f,1);
        style.Colors[ImGuiCol_CheckMark]=accent;
        style.Colors[ImGuiCol_Header]=ImVec4(.24f,.32f,.27f,1);
        style.Colors[ImGuiCol_HeaderHovered]=ImVec4(.33f,.42f,.34f,1);
        ImGuiIO& io=ImGui::GetIO();
        io.IniFilename=nullptr;
        const auto fontPath=base/"assets"/"fonts"/"Roboto-Medium.ttf";
        bodyFont=loadFont(*io.Fonts,fontPath,17);
        titleFont=loadFont(*io.Fonts,fontPath,30);
        if(!bodyFont) {ImFontConfig font;font.SizePixels=17;bodyFont=io.Fonts->AddFontDefault(&font);}
        if(!titleFont) {ImFontConfig font;font.SizePixels=30;titleFont=io.Fonts->AddFontDefault(&font);}
    }
    ~Application() {glDeleteTextures(static_cast<GLsizei>(textures.size()),textures.data());}

    std::vector<Bounds> cameraObstacles() const {
        std::vector<Bounds> obstacles;
        obstacles.reserve(plinths.size()+objects.size());
        for(const auto& plinth:plinths) {
            const glm::vec3 half={plinth.size.x*.5f,0,plinth.size.z*.5f};
            obstacles.push_back({plinth.center-half,
                plinth.center+half+glm::vec3(0,plinth.size.y,0)});
        }
        for(int i=0;i<kObjectCount;++i) {
            const float radius=objects[i].collisionRadius;
            const glm::vec3 half(radius,0,radius);
            obstacles.push_back({objectPosition(i)-half,
                objectPosition(i)+half+glm::vec3(0,potteryHeight(objects[i].parameters),0)});
        }
        return obstacles;
    }
    void rebuildObject(int i) {
        const auto data=makePottery(objects[i].parameters);
        float radius=0;
        for(const auto& vertex:data.vertices)
            radius=std::max(radius,glm::length(glm::vec2(vertex.position.x,vertex.position.z)));
        objects[i].mesh.upload(data);
        objects[i].collisionRadius=radius;
        shadowsDirty=true;
    }
    void resetSelected() {
        auto& object=objects[selected];
        object.parameters=PotteryParameters{};
        object.parameters.shape=selected;
        object.color=defaultColors[selected];
        object.rotation=defaultRotations[selected];
        object.texture=defaultPatterns[selected];
        object.roughness=defaultRoughness[selected];
        object.toon=false;
        autoRotate=false;
        rebuildSelected();
    }
    void resetLighting() {
        lightIntensity=1.f;
        setKeyLight(0.f,lightHeight);
        setFillLightX(1.f);
        stageSpotlight=false;
    }
    void resetCamera() {camera=Camera{};camera.lookAt(glm::vec3(-.10f,2.15f,-3.85f));}
    glm::vec3 objectPosition(int i) const {
        const auto& item=placements[i];
        return {item.xz.x,plinths[item.plinth].size.y,item.xz.y};
    }
    glm::vec3 lampPosition(int i) const {
        const auto& item=placements[i];
        const float angle=glm::radians(keyAzimuth),c=std::cos(angle),s=std::sin(angle);
        const auto offset=item.lampOffset;
        return {item.xz.x+c*offset.x-s*offset.y,keyHeight,item.xz.y+s*offset.x+c*offset.y};
    }
    glm::mat4 plinthModel(int i) const {
        const auto& p=plinths[i];
        return glm::translate(glm::mat4(1),p.center+glm::vec3(0,(p.size.y+plinthReveal)*.5f,0));
    }
    glm::mat4 potteryModel(int i) const {
        auto model=glm::translate(glm::mat4(1),objectPosition(i));
        return glm::rotate(model,glm::radians(objects[i].rotation),glm::vec3(0,1,0));
    }
    void focusSelected() {
        const glm::vec3 center=objectPosition(selected)+glm::vec3(0,potteryHeight(objects[selected].parameters)*.49f,0);
        const float inward=center.x>0.f?-1.f:1.f;
        camera.position=center+glm::vec3(inward*.9f,1.63f,3.36f);
        camera.resolveCollisions(cameraObstacles());camera.lookAt(center);
    }
    int toonCount() const {
        return static_cast<int>(std::count_if(objects.begin(),objects.end(),
            [](const Exhibit& object) {return object.toon;}));
    }
    void setAllToon(bool enabled) {
        for(auto& object:objects)object.toon=enabled;
    }
    bool pressed(int key) {
        bool now=glfwGetKey(window,key)==GLFW_PRESS;
        bool edge=now&&!previousKeys[key];previousKeys[key]=now;return edge;
    }
    void input(float dt,float sceneWidth) {
        ImGuiIO& io=ImGui::GetIO();
        bool right=glfwGetMouseButton(window,GLFW_MOUSE_BUTTON_RIGHT)==GLFW_PRESS;
        double mx,my;glfwGetCursorPos(window,&mx,&my);
        if(right&&!captured&&!io.WantCaptureMouse&&mx<sceneWidth) {
            captured=true;firstMouse=true;glfwSetInputMode(window,GLFW_CURSOR,GLFW_CURSOR_DISABLED);
        }
        if(!right&&captured) {captured=false;glfwSetInputMode(window,GLFW_CURSOR,GLFW_CURSOR_NORMAL);}
        if(captured) {
            if(!firstMouse) {
                camera.yaw+=static_cast<float>(mx-lastX)*.13f;
                camera.pitch=std::clamp(camera.pitch-static_cast<float>(my-lastY)*.13f,-80.f,80.f);
            }
            lastX=mx;lastY=my;firstMouse=false;
        }
        if(!io.WantCaptureKeyboard) {
            glm::vec3 forward=camera.forward();forward.y=0;forward=glm::normalize(forward);
            glm::vec3 rightDirection=glm::normalize(glm::cross(forward,glm::vec3(0,1,0)));
            glm::vec3 movement(0);
            if(glfwGetKey(window,GLFW_KEY_W)==GLFW_PRESS)movement+=forward;
            if(glfwGetKey(window,GLFW_KEY_S)==GLFW_PRESS)movement-=forward;
            if(glfwGetKey(window,GLFW_KEY_A)==GLFW_PRESS)movement-=rightDirection;
            if(glfwGetKey(window,GLFW_KEY_D)==GLFW_PRESS)movement+=rightDirection;
            if(glfwGetKey(window,GLFW_KEY_E)==GLFW_PRESS)movement.y+=1.f;
            if(glfwGetKey(window,GLFW_KEY_Q)==GLFW_PRESS)movement.y-=1.f;
            if(glm::length(movement)>.001f) {
                const float speed=dt*(glfwGetKey(window,GLFW_KEY_LEFT_SHIFT)==GLFW_PRESS?6.f:3.25f);
                camera.move(glm::normalize(movement)*speed,cameraObstacles());
            }
            for(int i=0;i<6;++i)if(pressed(GLFW_KEY_1+i))selected=i;
            if(pressed(GLFW_KEY_T))setAllToon(toonCount()!=kObjectCount);
            if(pressed(GLFW_KEY_L))stageSpotlight=!stageSpotlight;
            if(pressed(GLFW_KEY_R))resetCamera();
            if(pressed(GLFW_KEY_F))focusSelected();
            if(pressed(GLFW_KEY_F12))capture=true;
            if(pressed(GLFW_KEY_ESCAPE)) {
                if(captured){captured=false;glfwSetInputMode(window,GLFW_CURSOR,GLFW_CURSOR_NORMAL);}
                else glfwSetWindowShouldClose(window,GLFW_TRUE);
            }
            camera.clamp();
        }
    }
    void rebuildSelected() {
        rebuildObject(selected);
        camera.resolveCollisions(cameraObstacles());
    }

    void updateLighting(float dt) {
        const float step=dt/.28f;
        stageBlend=std::clamp(stageBlend+(stageSpotlight?step:-step),0.f,1.f);
        for(int i=0;i<kObjectCount;++i) {
            const float target=stageSpotlight?(i==selected?1.30f:.025f):1.f;
            spotLevels[i]+=std::clamp(target-spotLevels[i],-step*1.30f,step*1.30f);
        }
    }

    void interface(float w,float h,float sceneWidth) {
        ImGui::PushFont(bodyFont);
        auto* draw=ImGui::GetBackgroundDrawList();
        draw->AddRectFilled(ImVec2(0,0),ImVec2(w,76),IM_COL32(17,24,25,249));
        draw->AddText(titleFont,30,ImVec2(28,14),IM_COL32(238,231,210,255),"FORM / FIELD");
        draw->AddText(ImVec2(29,49),IM_COL32(145,159,151,255),"A PROCEDURAL POTTERY EXHIBITION");
        draw->AddLine(ImVec2(0,76),ImVec2(w,76),IM_COL32(166,135,81,160));
        ImGui::SetNextWindowPos(ImVec2(w-panelWidth,90),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(panelWidth-16,h-106),ImGuiCond_Always);
        ImGui::Begin("Exhibition controls",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(accent,"EXHIBITION CONTROLS");
        ImGui::TextDisabled("6 exhibits / 3 advanced features");
        ImGui::Separator();
        ImGui::Text("Selected pottery");ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##object",&selected,kNames,kObjectCount);
        ImGui::Checkbox("Stage spotlight [L]",&stageSpotlight);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Use 1-6 or the list above to aim the spotlight.");
        auto& object=objects[selected];
        ImGui::TextWrapped("%s",kDescriptions[selected]);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Shape references: docs/Model_Sources.html. Meshes generated by this project.");
        if(selected!=4) {
            if(ImGui::SmallButton("Copy photo reference")) {
                ImGui::SetClipboardText(museumSources[selected]);
                status="Museum reference copied. See docs/Model_Sources.html for model provenance.";
            }
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Manually modeled from museum photographs; not a museum scan.\n%s",museumSources[selected]);
        }
        const float buttonWidth=(ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x)*.5f;
        if(ImGui::Button("Focus [F]",ImVec2(buttonWidth,0)))focusSelected();
        ImGui::SameLine();
        if(ImGui::Button("Overview [R]",ImVec2(buttonWidth,0)))resetCamera();
        ImGui::Spacing();
        ImGui::TextColored(accent,"01  PROCEDURAL GEOMETRY");
        bool changed=false;
        ImGui::SetNextItemWidth(-1);
        changed|=ImGui::SliderFloat("##height",&object.parameters.heightScale,.65f,1.35f,"Height  %.2fx");
        ImGui::SetNextItemWidth(-1);
        changed|=ImGui::SliderFloat("##width",&object.parameters.widthScale,.65f,1.35f,"Width   %.2fx");
        ImGui::SetNextItemWidth(-1);
        changed|=ImGui::SliderInt("##segments",&object.parameters.radialSegments,16,96,
            selected!=4?"Detail  %d":"Segments  %d");
        if(changed)rebuildSelected();
        ImGui::TextDisabled("Vertices %zu  /  Triangles %zu",object.mesh.vertexCount,object.mesh.triangleCount);
        if(ImGui::CollapsingHeader("Appearance & rotation")) {
            ImGui::SetNextItemWidth(-1);
            if(ImGui::SliderFloat("##rotation",&object.rotation,-180,180,"Rotation  %.0f deg"))shadowsDirty=true;
            ImGui::Checkbox("Auto rotate selected",&autoRotate);
            ImGui::SetNextItemWidth(-1);
            ImGui::ColorEdit3("##color",&object.color.x,ImGuiColorEditFlags_NoInputs);
            ImGui::SameLine();ImGui::Text("Glaze color");
            const char* patterns[]={"Reference glaze","Glaze bands","Diagonal pattern"};
            ImGui::SetNextItemWidth(-1);
            ImGui::Combo("##texture",&object.texture,patterns,3);
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderFloat("##roughness",&object.roughness,.14f,.58f,"Glaze roughness  %.2f");
        }
        if(ImGui::Button("Reset pottery",ImVec2(-1,0)))resetSelected();
        ImGui::Spacing();ImGui::Separator();
        ImGui::TextColored(accent,"02  TOON SHADING");
        ImGui::TextDisabled("Enable per exhibit");
        if(ImGui::BeginTable("Toon exhibits",3)) {
            for(int i=0;i<kObjectCount;++i) {
                ImGui::TableNextColumn();
                ImGui::PushID(i);
                const char number[]={kNames[i][0],kNames[i][1],'\0'};
                ImGui::Checkbox(number,&objects[i].toon);
                if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",kNames[i]);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if(ImGui::Button("All toon [T]"))setAllToon(true);
        ImGui::SameLine();
        if(ImGui::Button("All glaze"))setAllToon(false);
        ImGui::SetNextItemWidth(-1);ImGui::SliderInt("##bands",&bands,2,6,"Light bands  %d");
        ImGui::Spacing();
        if(ImGui::CollapsingHeader("03  LIGHTING & SHADOWS")) {
            ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("##light",&lightIntensity,0,2,"Gallery lights  %.2f");
            float azimuth=keyAzimuth,height=keyHeight;
            ImGui::SetNextItemWidth(-1);
            bool moved=ImGui::SliderFloat("##keyazimuth",&azimuth,-150,150,"Key azimuth  %.0f deg");
            ImGui::SetNextItemWidth(-1);
            moved|=ImGui::SliderFloat("##keyheight",&height,3.8f,lightHeight,"Key height  %.2f");
            if(moved)setKeyLight(azimuth,height);
            float fillX=fillPosition.x;
            ImGui::SetNextItemWidth(-1);
            if(ImGui::SliderFloat("##lightx",&fillX,-7,7,"Fill light X  %.1f"))setFillLightX(fillX);
            ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("##fov",&camera.fov,35,75,"Field of view  %.0f");
            if(ImGui::Button("Reset lighting",ImVec2(-1,0)))resetLighting();
        }
        ImGui::Checkbox("Wireframe (pottery only)",&wireframe);
        if(ImGui::Button("Save screenshot [F12]",ImVec2(-1,0)))capture=true;
        if(!status.empty())ImGui::TextWrapped("%s",status.c_str());
        ImGui::Separator();
        ImGui::TextDisabled("WASD move / Q E down-up");
        ImGui::TextDisabled("Hold right mouse to look");
        ImGui::TextDisabled("1-6 select / F focus / Esc exit");
        ImGui::TextDisabled("%.0f FPS",ImGui::GetIO().Framerate);
        ImGui::End();
        const int count=toonCount();
        const std::string mode=count==0?"GLAZE / STUDIO":count==kObjectCount?"TOON / STYLIZED":
            "MIXED / "+std::to_string(count)+" TOON";
        draw->AddText(ImVec2(sceneWidth-230,29),IM_COL32(226,179,104,255),mode.c_str());
        draw->AddRectFilled(ImVec2(0,h-39),ImVec2(sceneWidth,h),IM_COL32(17,24,25,238));
        draw->AddText(ImVec2(24,h-29),IM_COL32(189,196,181,255),"WASD  move     RMB  look     1-6  select     F  focus     T  all toon     R  reset");
        ImGui::PopFont();
    }

    void setFillLightX(float x) {
        const float next=std::clamp(x,-7.f,7.f);
        if(next==fillPosition.x)return;
        fillPosition.x=next;
        shadowsDirty=true;
    }

    void setKeyLight(float azimuth,float height) {
        keyAzimuth=std::clamp(azimuth,-150.f,150.f);
        keyHeight=std::clamp(height,3.8f,lightHeight);
        shadowsDirty=true;
    }

    void renderShadows() {
        if(!shadowsDirty)return;
        shadowMaps.begin();
        shader.use();
        shader.set("uDepthPass",1);
        // Light fixtures, shading uniforms and shadow cameras follow one position.
        for(int i=0;i<kObjectCount;++i) {
            const auto lamp=lampPosition(i);
            const auto target=objectPosition(i)+glm::vec3(0,.85f,0);
            const std::string spot="uSpots["+std::to_string(i)+"]";
            shader.set((spot+".position").c_str(),lamp);
            shader.set((spot+".target").c_str(),target);
            lightViews[i]=glm::lookAt(lamp,target,glm::vec3(0,1,0));
        }
        // The point fill needs all six viewing directions, including surfaces behind it.
        const glm::vec3 directions[kFillShadowFaces]={
            {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        const glm::vec3 up[kFillShadowFaces]={
            {0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}};
        const auto fillProjection=glm::perspective(glm::radians(90.f),1.f,.15f,40.f);
        for(int face=0;face<kFillShadowFaces;++face)
            lightViews[kObjectCount+face]=glm::lookAt(fillPosition,fillPosition+directions[face],up[face]);
        for(int i=0;i<kObjectCount;++i) {
            const std::string contact="uFeet["+std::to_string(i)+"]";
            shader.set((contact+".position").c_str(),objectPosition(i));
            shader.set((contact+".radius").c_str(),profileRadius(i,0.f)*objects[i].parameters.widthScale);
        }
        for(int light=0;light<kShadowLayerCount;++light) {
            const auto& projection=light<kObjectCount?lightProjection:fillProjection;
            const std::string matrix="uLightVP["+std::to_string(light)+"]";
            shader.set(matrix.c_str(),projection*lightViews[light]);
            shadowMaps.clearLayer(light);
            shader.set("uProjection",projection);
            shader.set("uView",lightViews[light]);
            for(int i=0;i<static_cast<int>(plinths.size());++i) {
                shader.set("uModel",plinthModel(i));
                plinthMeshes[i].draw();
            }
            for(int i=0;i<kObjectCount;++i) {
                shader.set("uModel",potteryModel(i));
                objects[i].mesh.draw();
            }
        }
        shadowMaps.end();
        shader.set("uDepthPass",0);
        shadowsDirty=false;
    }

    void render(int fbWidth,int fbHeight,int scenePixels,float windowWidth,float windowHeight,float sceneWidth) {
        renderShadows();
        glViewport(0,0,fbWidth,fbHeight);glClearColor(.055f,.075f,.077f,1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glViewport(0,0,scenePixels,fbHeight);
        glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
        glm::mat4 view=camera.view();
        const float aspect=static_cast<float>(scenePixels)/fbHeight;
        const float halfFov=std::tan(glm::radians(camera.fov)*.5f);
        const float verticalFov=2.f*std::atan(halfFov*std::max(1.f,1.22f/aspect));
        glm::mat4 projection=glm::perspective(verticalFov,aspect,.1f,65.f);
        shader.use();shader.set("uView",view);shader.set("uProjection",projection);
        shader.set("uCameraPosition",camera.position);
        shader.set("uFillPosition",fillPosition);
        shader.set("uLightIntensity",lightIntensity);shader.set("uBands",bands);
        shader.set("uSpotLevels[0]",spotLevels.data(),kObjectCount);
        shader.set("uStageBlend",stageBlend);
        shadowMaps.bind(1);
        auto surface=[&](glm::vec3 color,int texture,float strength,glm::vec2 uvScale,
                         float emission,float roughness) {
            shader.set("uColor",color);shader.set("uToon",0);
            shader.set("uTextureStrength",strength);shader.set("uUVScale",uvScale);
            shader.set("uEmission",emission);shader.set("uRoughness",roughness);
            shader.set("uCeramic",0);shader.set("uPlinthTop",0);
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,textures[texture]);
        };
        auto box=[&](glm::vec3 center,glm::vec3 size,glm::vec3 color,int texture,float strength,
                     glm::vec2 uvScale,float emission=0.f,float roughness=.78f) {
            shader.set("uModel",glm::scale(glm::translate(glm::mat4(1),center),size));
            surface(color,texture,strength,uvScale,emission,roughness);
            cube.draw();
        };
        const float roomWidth=2*roomHalfWidth, midY=roomHeight*.5f;
        const glm::vec3 plaster(.64f,.585f,.49f), ceiling(.48f,.445f,.38f);
        const glm::vec3 oak(.34f,.24f,.15f), bronze(.19f,.15f,.10f);
        box({0,-.10f,roomCenter},{roomWidth,.2f,roomDepth},{.46f,.425f,.36f},0,.88f,{2.8f,3.6f},0,.50f);
        box({0,roomHeight+.10f,roomCenter},{roomWidth,.2f,roomDepth},ceiling,4,.65f,{3,4});
        for(float side:{-1.f,1.f}) {
            box({side*(roomHalfWidth+.1f),midY,roomCenter},{.2f,roomHeight,roomDepth},plaster,4,.78f,{5,2});
            box({side*(roomHalfWidth-1.45f),roomHeight-.37f,roomCenter},{2.9f,.74f,roomDepth},
                ceiling,4,.52f,{1,5});
            box({side*(roomHalfWidth-2.96f),roomHeight-.25f,roomCenter},{.09f,.06f,roomDepth-.6f},
                {.97f,.83f,.59f},4,0,{1,1},glm::mix(.90f,.025f,stageBlend));
            box({side*(roomHalfWidth-.04f),.13f,roomCenter},{.08f,.24f,roomDepth},bronze,4,.4f,{1,5});
        }
        box({0,midY,roomFront+.1f},{roomWidth,roomHeight,.2f},plaster,4,.7f,{4,3});
        // Recessed clay wall, with projecting returns that frame the rear collection.
        box({0,midY,roomBack-.1f},{roomWidth,roomHeight,.2f},{.30f,.275f,.235f},4,.75f,{4,2});
        for(float side:{-1.f,1.f}) {
            box({side*7.28f,midY,roomBack+.62f},{2.44f,roomHeight,1.24f},plaster,4,.80f,{1,2});
            box({side*6.04f,midY,roomBack+.58f},{.045f,roomHeight,1.20f},oak,4,.45f,{1,2});
        }
        box({0,roomHeight-.38f,roomBack+.65f},{12.12f,.76f,1.30f},ceiling,4,.6f,{4,1});
        box({0,roomHeight-.80f,roomBack+.30f},{11.90f,.06f,.085f},{.97f,.80f,.55f},
            4,0,{1,1},glm::mix(.8f,.025f,stageBlend));
        for(int i=0;i<kObjectCount;++i) {
            const auto lamp=lampPosition(i);
            const float suspension=roomHeight-lamp.y;
            box(lamp+glm::vec3(0,suspension*.5f,0),{.075f,suspension,.075f},bronze,4,0,{1,1});
            box(lamp+glm::vec3(0,.08f,0),{.36f,.20f,.30f},{.15f,.135f,.105f},4,0,{1,1});
            box(lamp,{.29f,.045f,.24f},{.98f,.88f,.72f},4,0,{1,1},1.5f*spotLevels[i]*lightIntensity);
        }
        for(int i=0;i<static_cast<int>(plinths.size());++i) {
            const auto& p=plinths[i];
            const glm::vec3 baseSize={p.size.x-.17f,plinthReveal,p.size.z-.17f};
            box(p.center+glm::vec3(0,plinthReveal*.5f,0),baseSize,{.13f,.12f,.10f},4,.2f,{2,1});
            shader.set("uModel",plinthModel(i));
            surface(p.color,4,.78f,{p.size.x*.65f,1.3f},0.f,.61f);
            shader.set("uPlinthTop",1);
            plinthMeshes[i].draw();
        }
        for(int i=0;i<kObjectCount;++i) {
            auto& object=objects[i];
            const auto model=potteryModel(i);
            shader.set("uModel",model);shader.set("uColor",object.color);shader.set("uToon",object.toon?1:0);
            shader.set("uTextureStrength",object.texture==0?.9f:1.f);shader.set("uUVScale",glm::vec2(1,1));
            shader.set("uEmission",0.f);shader.set("uRoughness",object.roughness);
            shader.set("uMicroRelief",i==4?.0085f:.0024f);
            shader.set("uCeramic",1);shader.set("uPlinthTop",0);
            const int referenceStyles[6]={5,6,7,9,3,8};
            glBindTexture(GL_TEXTURE_2D,textures[object.texture==0?referenceStyles[i]:object.texture]);
            if(wireframe)glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
            object.mesh.draw();
            glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        }
        auto* draw=ImGui::GetBackgroundDrawList();
        auto label=[&](glm::vec3 point,const char* text,ImFont* font,float fontSize,ImU32 color) -> bool {
            glm::vec4 clip=projection*view*glm::vec4(point,1);
            if(clip.w<=0)return false;
            glm::vec3 ndc=glm::vec3(clip)/clip.w;
            if(std::abs(ndc.x)>.95f||std::abs(ndc.y)>.95f||ndc.z< -1||ndc.z>1)return false;
            float x=(ndc.x*.5f+.5f)*sceneWidth,y=(.5f-ndc.y*.5f)*windowHeight;
            ImVec2 size=font->CalcTextSizeA(fontSize,10000,0,text);
            if(y-size.y*.5f<81||y+size.y*.5f>windowHeight-39)return false;
            draw->AddText(font,fontSize,ImVec2(x-size.x*.5f,y-size.y*.5f),color,text);
            return true;
        };
        const int wallTextAlpha=static_cast<int>(glm::mix(240.f,58.f,stageBlend));
        if(label({0,4.16f,roomBack+.022f},"FORM / FIELD",titleFont,31,IM_COL32(234,216,183,wallTextAlpha)))
            label({0,3.59f,roomBack+.022f},"S T U D I E S   I N   C L A Y",bodyFont,14,IM_COL32(216,199,170,wallTextAlpha));
        for(int i=0;i<kObjectCount;++i) {
            const auto& p=plinths[placements[i].plinth];
            const int textAlpha=static_cast<int>(glm::mix(63.f,222.f,std::min(spotLevels[i],1.f)));
            label({placements[i].xz.x,p.size.y*.62f,p.center.z+p.size.z*.5f+.025f},kNames[i],bodyFont,12,
                i==selected?IM_COL32(251,228,181,textAlpha):IM_COL32(235,223,200,textAlpha));
        }
        glViewport(0,0,fbWidth,fbHeight);
        (void)windowWidth;
    }

    void checkInteractions() {
        const auto require=[](bool condition,const char* message) {
            if(!condition)throw std::runtime_error(std::string("Interaction test failed: ")+message);
        };
        const Camera savedCamera=camera;
        const int savedSelected=selected;
        for(selected=0;selected<kObjectCount;++selected) {
            auto& object=objects[selected];
            object.parameters.heightScale=1.35f;
            object.parameters.widthScale=1.35f;
            object.parameters.radialSegments=16;
            rebuildSelected();
            focusSelected();
            require(!cameraBlocked(camera.position,cameraObstacles()),"focus overlaps an exhibit");
            require(glm::length(camera.forward())>.99f,"focus direction invalid");
            object.toon=true;
            object.color=glm::vec3(.9f,.1f,.3f);
            object.texture=2;
            object.roughness=.5f;
            object.rotation=90.f;
            autoRotate=true;
            resetSelected();
            require(object.parameters.shape==selected&&object.parameters.heightScale==1.f&&
                    object.parameters.widthScale==1.f&&object.parameters.radialSegments==64,
                    "geometry reset");
            require(!object.toon&&!autoRotate&&object.rotation==defaultRotations[selected]&&
                    object.texture==defaultPatterns[selected]&&
                    object.roughness==defaultRoughness[selected]&&
                    glm::distance(object.color,defaultColors[selected])<.001f,"appearance reset");
        }
        selected=savedSelected;
        camera=savedCamera;
        lightIntensity=.35f;
        stageSpotlight=true;
        setFillLightX(-7.f);
        updateLighting(1.f);
        setKeyLight(0.f,lightHeight);
        renderShadows();
        const auto initialLamp=lampPosition(0);
        const auto initialView=lightViews[0];
        setKeyLight(70.f,4.2f);
        renderShadows();
        require(glm::distance(initialLamp,lampPosition(0))>1.f,"key light position did not move");
        require(glm::distance(initialView[3],lightViews[0][3])>.1f,"key shadow camera did not move");
        resetLighting();
        renderShadows();
        for(int column=0;column<4;++column)
            require(glm::distance(initialView[column],lightViews[0][column])<1e-5f,"key shadow camera reset");
        updateLighting(1.f);
        require(lightIntensity==1.f&&fillPosition.x==1.f&&!stageSpotlight&&stageBlend==0.f,
                "lighting reset");
        require(keyAzimuth==0.f&&keyHeight==lightHeight,"key lighting reset");
        for(float level:spotLevels)require(level==1.f,"spotlight restoration");
        std::cout<<"PASS: six enlarged focus views, six pottery resets, lighting reset and moving key shadow camera.\n";
    }

    void run(const std::filesystem::path& smokeDirectory) {
        bool smoke=!smokeDirectory.empty();
        if(smoke)checkInteractions();
        const int firstStageFrame=12, restoreFrame=firstStageFrame+kObjectCount;
        const int singleToonFrame=restoreFrame+1, mixedToonFrame=singleToonFrame+1;
        const int fillBaselineFrame=mixedToonFrame+1;
        const int fillLeftFrame=fillBaselineFrame+1,fillRightFrame=fillLeftFrame+1;
        const int fillRestoreFrame=fillRightFrame+1;
        const int squareCloseupFrame=fillRestoreFrame+1,foldedCloseupFrame=squareCloseupFrame+1;
        const int reliefLeftFrame=foldedCloseupFrame+1,reliefRightFrame=reliefLeftFrame+1;
        const int firstCeramicFrame=reliefRightFrame+1;
        const int keyLeftFrame=firstCeramicFrame+kObjectCount,keyRightFrame=keyLeftFrame+1;
        const int firstReferenceFrame=keyRightFrame+1;
        const int minimumWindowFrame=firstReferenceFrame+kObjectCount+3;
        double previous=glfwGetTime();int frame=0;
        while(!glfwWindowShouldClose(window)) {
            glfwPollEvents();
            if(smoke&&frame==minimumWindowFrame-2) {
                resetCamera();selected=4;resetLighting();
                for(int i=0;i<kObjectCount;++i)objects[i].rotation=defaultRotations[i];
                shadowsDirty=true;
                glfwSetWindowSize(window,1100,760);
            }
            int w,h,fbw,fbh;glfwGetWindowSize(window,&w,&h);glfwGetFramebufferSize(window,&fbw,&fbh);
            if(fbw==0||fbh==0) {glfwWaitEventsTimeout(.05);continue;}
            float sceneWidth=std::max(320.f,static_cast<float>(w)-panelWidth-12);
            int scenePixels=std::max(1,static_cast<int>(sceneWidth*static_cast<float>(fbw)/w));
            double now=glfwGetTime();float dt=std::min(.05f,static_cast<float>(now-previous));previous=now;
            ImGui_ImplOpenGL3_NewFrame();ImGui_ImplGlfw_NewFrame();ImGui::NewFrame();
            input(dt,sceneWidth);
            if(autoRotate) {
                objects[selected].rotation=std::fmod(objects[selected].rotation+dt*22.f,360.f);
                shadowsDirty=true;
            }
            if(smoke&&frame==3)setAllToon(true);
            if(smoke&&frame==6) {
                selected=4;objects[4].parameters.heightScale=1.35f;objects[4].parameters.widthScale=1.25f;
                objects[4].parameters.radialSegments=24;rebuildSelected();
            }
            if(smoke&&frame==9) {
                selected=4;setAllToon(false);
                objects[4].parameters=PotteryParameters{};
                objects[4].parameters.shape=4;
                rebuildSelected();
                focusSelected();
            }
            if(smoke&&frame>=firstStageFrame&&frame<=restoreFrame) {
                stageSpotlight=frame<restoreFrame;
                selected=stageSpotlight?frame-firstStageFrame:4;
                if(frame==firstStageFrame)resetCamera();
            }
            if(smoke&&frame==singleToonFrame)objects[4].toon=true;
            if(smoke&&frame==mixedToonFrame) {
                objects[0].toon=true;
                objects[2].toon=true;
            }
            if(smoke&&frame==fillBaselineFrame) {
                setAllToon(false);
                shadowsDirty=true;
            }
            if(smoke&&frame==fillLeftFrame) {
                focusSelected();
                setFillLightX(-7.f);
            }
            if(smoke&&frame==fillRightFrame)setFillLightX(7.f);
            if(smoke&&frame==fillRestoreFrame) {
                setFillLightX(1.f);
                resetCamera();
            }
            if(smoke&&frame==squareCloseupFrame) {selected=2;focusSelected();}
            if(smoke&&frame==foldedCloseupFrame) {selected=5;focusSelected();}
            if(smoke&&frame==reliefLeftFrame)setFillLightX(-7.f);
            if(smoke&&frame==reliefRightFrame)setFillLightX(7.f);
            if(smoke&&frame>=firstCeramicFrame&&frame<keyLeftFrame) {
                selected=frame-firstCeramicFrame;setFillLightX(1.f);focusSelected();
            }
            if(smoke&&frame==keyLeftFrame) {
                selected=2;focusSelected();setKeyLight(-75.f,4.15f);
            }
            if(smoke&&frame==keyRightFrame)setKeyLight(75.f,4.15f);
            if(smoke&&frame>=firstReferenceFrame&&frame<firstReferenceFrame+kObjectCount) {
                selected=frame-firstReferenceFrame;
                resetLighting();objects[selected].rotation=0;shadowsDirty=true;
                const auto center=objectPosition(selected)+glm::vec3(0,potteryHeight(objects[selected].parameters)*.5f,0);
                camera.position=center+(selected==0?glm::vec3(3.1f,.65f,3.1f):glm::vec3(0,.26f,4.4f));
                camera.resolveCollisions(cameraObstacles());camera.lookAt(center);
            }
            interface(static_cast<float>(w),static_cast<float>(h),sceneWidth);
            // Each smoke capture samples the completed fade, independently of machine speed.
            updateLighting(smoke?1.f:dt);
            render(fbw,fbh,scenePixels,static_cast<float>(w),static_cast<float>(h),sceneWidth);
            ImGui::Render();ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            if(capture) {
                auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                saveFramebufferBMP(base/"screenshots"/("gallery_"+std::to_string(stamp)+".bmp"),fbw,fbh);
                status="Saved in bin/screenshots.";capture=false;
            }
            if(smoke&&(frame==2||frame==5||frame==8||frame==11||
                       (frame>=firstStageFrame&&frame<firstReferenceFrame+kObjectCount)||frame==minimumWindowFrame)) {
                std::string filename=frame==2?"normal.bmp":frame==5?"toon.bmp":
                    frame==8?"regenerated.bmp":frame==11?"glaze-closeup.bmp":"gallery-restored.bmp";
                if(stageSpotlight)filename="stage-0"+std::to_string(selected+1)+".bmp";
                if(frame==singleToonFrame)filename="single-toon.bmp";
                if(frame==mixedToonFrame)filename="mixed-toon.bmp";
                if(frame==fillBaselineFrame)filename="fill-baseline.bmp";
                if(frame==fillLeftFrame)filename="fill-left.bmp";
                if(frame==fillRightFrame)filename="fill-right.bmp";
                if(frame==fillRestoreFrame)filename="fill-restored.bmp";
                if(frame==squareCloseupFrame)filename="square-closeup.bmp";
                if(frame==foldedCloseupFrame)filename="folded-closeup.bmp";
                if(frame==reliefLeftFrame)filename="folded-light-left.bmp";
                if(frame==reliefRightFrame)filename="folded-light-right.bmp";
                if(frame>=firstCeramicFrame&&frame<keyLeftFrame)filename="ceramic-0"+std::to_string(selected+1)+".bmp";
                if(frame==keyLeftFrame)filename="key-left.bmp";
                if(frame==keyRightFrame)filename="key-right.bmp";
                if(frame>=firstReferenceFrame&&frame<firstReferenceFrame+kObjectCount)
                    filename="reference-0"+std::to_string(selected+1)+".bmp";
                if(frame>=minimumWindowFrame-2)filename="minimum-window.bmp";
                saveFramebufferBMP(smokeDirectory/filename,fbw,fbh);
                GLenum error=glGetError();
                if(error!=GL_NO_ERROR)throw std::runtime_error("OpenGL error: "+std::to_string(error));
                std::cout<<"PASS render: "<<filename<<" ("<<fbw<<"x"<<fbh<<")\n";
            }
            glfwSwapBuffers(window);
            if(smoke&&frame>=minimumWindowFrame)break;
            ++frame;
        }
    }
private:
    GLFWwindow* window;
    std::filesystem::path base;
    Shader shader;
    Mesh cube;
    std::array<Exhibit,6> objects;
    std::array<GLuint,10> textures{};
    std::array<Mesh,plinths.size()> plinthMeshes;
    ShadowMaps shadowMaps;
    const glm::mat4 lightProjection=glm::perspective(glm::radians(81.f),1.f,.35f,13.f);
    std::array<glm::mat4,kShadowLayerCount> lightViews{};
    bool shadowsDirty=true;
    Camera camera;
    glm::vec3 fillPosition{1.f,4.8f,7.0f};
    float lightIntensity=1.f,stageBlend=0.f;
    float keyAzimuth=0.f,keyHeight=lightHeight;
    std::array<float,kObjectCount> spotLevels{};
    bool stageSpotlight=false;
    int selected=4,bands=4;
    bool wireframe=false,autoRotate=false,capture=false;
    bool captured=false,firstMouse=true;
    double lastX=0,lastY=0;
    std::array<bool,GLFW_KEY_LAST+1> previousKeys{};
    ImFont* bodyFont=nullptr;
    ImFont* titleFont=nullptr;
    std::string status;
};
void runNavigationTests() {
    const auto require=[](bool condition,const char* message) {
        if(!condition)throw std::runtime_error(std::string("Navigation test failed: ")+message);
    };
    std::vector<Bounds> realPlinths;
    for(const auto& p:plinths) {
        const glm::vec3 half(p.size.x*.5f,0,p.size.z*.5f);
        realPlinths.push_back({p.center-half,p.center+half+glm::vec3(0,p.size.y,0)});
    }
    for(const auto& p:plinths) for(int axis:{0,2}) for(float direction:{-1.f,1.f}) {
        Camera camera;
        camera.position=p.center+glm::vec3(0,.8f,0);
        camera.position[axis]+=direction*(p.size[axis]*.5f+cameraPadding+.3f);
        glm::vec3 movement(0);
        movement[axis]=-direction*(p.size[axis]+2.f);
        camera.move(movement,realPlinths);
        require(!cameraBlocked(camera.position,realPlinths),"walked into a plinth");
        require(direction*(camera.position[axis]-p.center[axis])>=p.size[axis]*.5f+cameraPadding-.001f,
                "crossed through a plinth");
    }
    const std::vector<Bounds> block={{{-1,0,-1},{1,1,1}}};
    Camera camera;
    camera.position={1.5f,.8f,0};
    camera.move({-1,0,2},block);
    require(camera.position.z>1.9f&&!cameraBlocked(camera.position,block),"wall sliding");
    camera.position={0,3,0};
    camera.move({0,-5,0},block);
    require(camera.position.y>=1.f+cameraPadding-.001f,"descended through display top");
    camera.position={-3,3,0};
    camera.move({6,0,0},block);
    require(camera.position.x>2.9f,"flight above display");
    const std::vector<Bounds> expanded={block[0],{{-.8f,1,-.8f},{.8f,3,.8f}}};
    camera.position={0,1.1f,0};
    camera.resolveCollisions(expanded);
    require(!cameraBlocked(camera.position,expanded),"overlapping pottery and plinth recovery");
    camera.position={0,2,2};
    camera.move({0,0,-4},expanded);
    require(camera.position.z>=.8f+cameraPadding-.001f,"walked through pottery");
    camera.position={0,3,0};
    camera.move({100,100,100},{});
    require(camera.position.x<=roomHalfWidth-.45f&&camera.position.y<=roomHeight-.65f&&
            camera.position.z<=roomFront-.45f,"room boundaries");
    std::cout<<"PASS: 16 plinth approaches; sliding, vertical collision, flight, pottery bounds and recovery.\n";
}

std::filesystem::path executableDirectory(const char* arg0) {
#ifdef _WIN32
    wchar_t path[32768]{};
    DWORD n=GetModuleFileNameW(nullptr,path,32768);
    if(n>0&&n<32768)return std::filesystem::path(path).parent_path();
#endif
    return std::filesystem::absolute(arg0).parent_path();
}
}

int main(int argc,char** argv) {
    GLFWwindow* window=nullptr;bool initialized=false;bool ui=false;
    try {
        if(argc>1&&std::string(argv[1])=="--self-test") {
            gallery::runGeometryTests();
            runNavigationTests();
            return 0;
        }
        std::filesystem::path smoke;
        if(argc>1) {
            if(std::string(argv[1])=="--smoke-test"&&argc==3)smoke=std::filesystem::absolute(argv[2]);
            else if(std::string(argv[1])=="--help") {
                std::cout<<"PotteryGallery [--self-test | --smoke-test output-directory]\n";return 0;
            } else throw std::invalid_argument("Unknown arguments. Use --help.");
        }
        glfwSetErrorCallback([](int error,const char* text){std::cerr<<"GLFW "<<error<<": "<<text<<'\n';});
        if(!glfwInit())throw std::runtime_error("GLFW initialization failed. Update your graphics driver.");
        initialized=true;
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
        glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT,GL_TRUE);
#endif
        glfwWindowHint(GLFW_SAMPLES,4);
        if(!smoke.empty())glfwWindowHint(GLFW_VISIBLE,GL_FALSE);
        window=glfwCreateWindow(1440,900,"FORM / FIELD - Interactive 3D Pottery Gallery",nullptr,nullptr);
        if(!window)throw std::runtime_error("OpenGL 3.3 window creation failed. Update your graphics driver.");
        glfwSetWindowSizeLimits(window,1100,760,GLFW_DONT_CARE,GLFW_DONT_CARE);
        glfwMakeContextCurrent(window);glfwSwapInterval(smoke.empty()?1:0);
        if(!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)))throw std::runtime_error("GLAD could not load OpenGL functions.");
        std::cout<<"OpenGL: "<<glGetString(GL_VERSION)<<"\nRenderer: "<<glGetString(GL_RENDERER)<<'\n';
        glEnable(GL_MULTISAMPLE);
        IMGUI_CHECKVERSION();ImGui::CreateContext();ui=true;
        ImGui::StyleColorsDark();
        if(!ImGui_ImplGlfw_InitForOpenGL(window,true))throw std::runtime_error("ImGui GLFW initialization failed.");
        if(!ImGui_ImplOpenGL3_Init("#version 330"))throw std::runtime_error("ImGui OpenGL initialization failed.");
        {Application app(window,executableDirectory(argv[0]));app.run(smoke);}
        ImGui_ImplOpenGL3_Shutdown();ImGui_ImplGlfw_Shutdown();ImGui::DestroyContext();ui=false;
        glfwDestroyWindow(window);glfwTerminate();return 0;
    } catch(const std::exception& e) {
        std::cerr<<"ERROR: "<<e.what()<<'\n';
        if(ui) {ImGui_ImplOpenGL3_Shutdown();ImGui_ImplGlfw_Shutdown();ImGui::DestroyContext();}
        if(window)glfwDestroyWindow(window);
        if(initialized)glfwTerminate();
        return 1;
    }
}
