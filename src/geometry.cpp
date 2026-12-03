#include "geometry.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace gallery {
namespace {
constexpr float pi = 3.14159265358979323846f;
constexpr float profiles[6][8] = {
    {.32f,.45f,.45f,.45f,.45f,.45f,.34f,.34f},
    {.28f,.50f,.58f,.54f,.37f,.22f,.22f,.33f},
    {.31f,.47f,.54f,.56f,.48f,.33f,.31f,.34f},
    {.32f,.48f,.59f,.57f,.48f,.32f,.30f,.34f},
    {.28f,.53f,.59f,.42f,.20f,.17f,.17f,.23f},
    {.29f,.48f,.55f,.52f,.37f,.23f,.22f,.25f}
};
constexpr float heights[6] = {2.10f,2.22f,2.52f,1.82f,2.10f,2.05f};
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error("Geometry test failed: " + message);
}
void validate(const PotteryParameters& p) {
    if (p.shape < 0 || p.shape >= 6 || !std::isfinite(p.heightScale) ||
        !std::isfinite(p.widthScale) || p.heightScale < .5f || p.heightScale > 1.5f ||
        p.widthScale < .5f || p.widthScale > 1.5f ||
        p.radialSegments < 8 || p.radialSegments > 256 ||
        p.verticalSegments < 8 || p.verticalSegments > 256)
        throw std::invalid_argument("Invalid pottery parameters");
}
}
const char* const kNames[6] = {"01  Longquan cong vase", "02  Double-dragon vase", "03  Lotus zun",
    "04  Ge octagonal vase", "05  Original long neck", "06  Melon-lobed ewer"};
const char* const kDescriptions[6] = {"Longquan reference: square body and tiered ribs.",
    "National Museum reference: white glaze and twin dragon handles.",
    "National Museum reference: overlapping lotus-petal relief.",
    "Palace Museum reference: eight planes and hollow tubular ears.",
    "Original gallery pottery, retained for a smooth-surface comparison.",
    "Nanping Museum reference: six lobes, curved spout and double handle."};

namespace {
struct ProfileSample {
    float radius;
    float slope; // Derivative with respect to normalized height.
};

ProfileSample sampleProfile(int shape, float t) {
    t = std::clamp(t, 0.f, 1.f);
    // Catmull-Rom interpolation smooths eight editable silhouette samples.
    float s = t * 7.f;
    int i = std::min(static_cast<int>(s), 6);
    float u = s - static_cast<float>(i);
    auto sample = [shape](int j) { return profiles[shape][std::clamp(j, 0, 7)]; };
    const float a = sample(i-1), b = sample(i), c = sample(i+1), d = sample(i+2);
    const float linear = -a+c, quadratic = 2*a-5*b+4*c-d, cubic = -a+3*b-3*c+d;
    float r = b + .5f*u*(linear + u*(quadratic + u*cubic));
    float slope = 3.5f*(linear + u*(2*quadratic + u*3*cubic));
    return r > .12f ? ProfileSample{r,slope} : ProfileSample{.12f,0.f};
}
}

namespace { float referenceRadius(int shape,float t); }

float profileRadius(int shape, float t) {
    if (shape < 0 || shape >= 6) throw std::invalid_argument("Invalid shape");
    return shape==4?sampleProfile(shape,t).radius:referenceRadius(shape,t);
}
float potteryHeight(const PotteryParameters& p) {
    validate(p);
    return heights[p.shape] * p.heightScale;
}

namespace {
// Each patch stores separate boundary normals so hard panel edges remain visible.
template<class Surface>
void appendPatch(MeshData& mesh,int columns,int rows,const Surface& surface,bool inward=false) {
    const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
    for(int j=0;j<=rows;++j) for(int i=0;i<=columns;++i) {
        const float u=static_cast<float>(i)/columns,v=static_cast<float>(j)/rows;
        const float loU=std::max(0.f,u-.0003f),hiU=std::min(1.f,u+.0003f);
        const float loV=std::max(0.f,v-.0003f),hiV=std::min(1.f,v+.0003f);
        const auto du=surface(hiU,v)-surface(loU,v);
        const auto dv=surface(u,hiV)-surface(u,loV);
        auto normal=glm::normalize(glm::cross(dv,du));
        if(inward)normal=-normal;
        mesh.vertices.push_back({surface(u,v),normal,{u,v}});
    }
    for(int j=0;j<rows;++j) for(int i=0;i<columns;++i) {
        const auto a=first+j*(columns+1)+i,b=a+columns+1;
        if(inward)mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
        else mesh.indices.insert(mesh.indices.end(),{a,b,a+1,a+1,b,b+1});
    }
    // Normals must follow the triangles actually sampled, particularly on small
    // floral relief. Differential normals can disagree with a coarse triangle.
    std::vector<glm::vec3> sums((rows+1)*(columns+1),glm::vec3(0));
    const auto add=[&](std::uint32_t a,std::uint32_t b,std::uint32_t c) {
        const auto n=glm::cross(mesh.vertices[b].position-mesh.vertices[a].position,
                                mesh.vertices[c].position-mesh.vertices[a].position);
        sums[a-first]+=n;sums[b-first]+=n;sums[c-first]+=n;
    };
    for(int j=0;j<rows;++j)for(int i=0;i<columns;++i) {
        const auto a=first+j*(columns+1)+i,b=a+columns+1;
        if(inward){add(a,a+1,b);add(a+1,b+1,b);}
        else{add(a,b,a+1);add(a+1,b,b+1);}
    }
    for(int j=0;j<=rows;++j) {
        const int a=j*(columns+1),b=a+columns;
        if(glm::distance(mesh.vertices[first+a].position,mesh.vertices[first+b].position)<1e-6f)
            sums[a]=sums[b]=sums[a]+sums[b];
    }
    for(int i=0;i<=columns;++i) {
        const int b=rows*(columns+1)+i;
        if(glm::distance(mesh.vertices[first+i].position,mesh.vertices[first+b].position)<1e-6f)
            sums[i]=sums[b]=sums[i]+sums[b];
    }
    for(std::size_t i=0;i<sums.size();++i)
        if(glm::length(sums[i])>1e-10f)mesh.vertices[first+i].normal=glm::normalize(sums[i]);
}

void appendCap(MeshData& mesh,const std::vector<glm::vec3>& ring,glm::vec3 normal) {
    glm::vec3 center(0);
    for(std::size_t i=0;i+1<ring.size();++i)center+=ring[i];
    center/=static_cast<float>(ring.size()-1);
    const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({center,normal,{.5f,.5f}});
    for(std::size_t i=0;i<ring.size();++i)
        mesh.vertices.push_back({ring[i],normal,{static_cast<float>(i)/(ring.size()-1),1.f}});
    for(std::uint32_t i=0;i+1<ring.size();++i) {
        const auto a=first+1+i,b=a+1;
        if(glm::dot(glm::cross(ring[i]-center,ring[i+1]-center),normal)>0)
            mesh.indices.insert(mesh.indices.end(),{first,a,b});
        else mesh.indices.insert(mesh.indices.end(),{first,b,a});
    }
}

void appendEllipsoid(MeshData& mesh,glm::vec3 center,glm::vec3 radii,
                     const glm::mat3& frame,int segments) {
    const int stacks=std::max(6,segments/2);
    const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
    for(int j=0;j<=stacks;++j) for(int i=0;i<=segments;++i) {
        const float u=static_cast<float>(i)/segments,v=static_cast<float>(j)/stacks;
        const float angle=2*pi*u,latitude=pi*(v-.5f);
        const glm::vec3 sphere(std::cos(latitude)*std::cos(angle),std::sin(latitude),
                               std::cos(latitude)*std::sin(angle));
        mesh.vertices.push_back({center+frame*(radii*sphere),
            glm::normalize(frame*(sphere/radii)),{u,v}});
    }
    for(int j=0;j<stacks;++j) for(int i=0;i<segments;++i) {
        const auto a=first+j*(segments+1)+i,b=a+segments+1;
        if(j>0)mesh.indices.insert(mesh.indices.end(),{a,b,a+1});
        if(j+1<stacks)mesh.indices.insert(mesh.indices.end(),{a+1,b,b+1});
    }
}

float gaussian(float value,float width) {return std::exp(-value*value/(width*width));}

// Measured silhouette stations from the original museum photographs. The
// samples use normalized full object height (including the lid/dragon heads).
// They are a photo-based approximation, not a measured 3D museum asset.
float referenceRadius(int shape,float t) {
    static const std::vector<glm::vec2> knots[6]={
        {{0,.26f},{.018f,.275f},{.035f,.275f},{.048f,.365f},{.945f,.365f},
         {.955f,.29f},{.972f,.265f},{1,.26f}},
        {{0,.225f},{.025f,.225f},{.07f,.235f},{.15f,.32f},{.26f,.42f},
         {.39f,.505f},{.48f,.515f},{.55f,.49f},{.61f,.425f},{.65f,.33f},
         {.69f,.205f},{.72f,.135f},{.76f,.11f},{.81f,.11f},{.835f,.14f},
         {.85f,.205f},{.87f,.22f},{.885f,.22f}},
        {{0,.37f},{.018f,.38f},{.04f,.32f},{.07f,.235f},{.11f,.235f},
         {.15f,.30f},{.20f,.405f},{.27f,.50f},{.34f,.565f},{.39f,.585f},
         {.45f,.55f},{.51f,.485f},{.56f,.405f},{.605f,.285f},{.64f,.23f},
         {.68f,.215f},{.74f,.225f},{.79f,.25f},{.83f,.27f},{.885f,.30f}},
        {{0,.255f},{.025f,.255f},{.12f,.245f},{.155f,.25f},{.20f,.29f},
         {.28f,.36f},{.38f,.39f},{.46f,.38f},{.55f,.34f},{.65f,.265f},
         {.72f,.235f},{.79f,.24f},{.87f,.25f},{1,.265f}},
        {},
        {{0,.255f},{.025f,.26f},{.06f,.265f},{.12f,.32f},{.23f,.415f},
         {.37f,.49f},{.49f,.515f},{.57f,.50f},{.63f,.435f},{.67f,.30f},
         {.69f,.18f},{.72f,.175f},{.84f,.175f},{.87f,.18f}}
    };
    const auto& k=knots[shape];
    if(t<=k.front().x)return k.front().y;
    if(t>=k.back().x)return k.back().y;
    std::size_t i=0;while(i+1<k.size()&&t>k[i+1].x)++i;
    const float dt=k[i+1].x-k[i].x,u=(t-k[i].x)/dt;
    const auto secant=[&](std::size_t j){return (k[j+1].y-k[j].y)/(k[j+1].x-k[j].x);};
    const auto slope=[&](std::size_t j) {
        if(j==0)return secant(0);
        if(j+1==k.size())return secant(j-1);
        const float a=secant(j-1),b=secant(j);
        return a*b<=0?0.f:2*a*b/(a+b); // Monotone Hermite avoids rim overshoot.
    };
    return (2*u*u*u-3*u*u+1)*k[i].y+(u*u*u-2*u*u+u)*dt*slope(i)
         +(-2*u*u*u+3*u*u)*k[i+1].y+(u*u*u-u*u)*dt*slope(i+1);
}

float rosette(float angle,float t,float center,float level,float width,float height,int petals) {
    const glm::vec2 d(std::remainder(angle-center,2*pi)/width,(t-level)/height);
    const float r=glm::length(d),a=std::atan2(d.y,d.x);
    const float outline=.62f+.14f*std::cos(petals*a);
    return gaussian(r-outline,.17f)+.65f*gaussian(r,.22f);
}

glm::vec3 ceramicPoint(int shape,int face,float u,float t,bool inside) {
    const float angle=2*pi*u;
    float radius=referenceRadius(shape,t)-(inside?.045f:0.f);
    if(shape==0) {
        const float c=std::cos(angle),sn=std::sin(angle);
        const float square=std::pow(std::pow(std::abs(c),18.f)+std::pow(std::abs(sn),18.f),-1.f/18.f);
        const float body=glm::smoothstep(.035f,.050f,t)*(1-glm::smoothstep(.945f,.960f,t));
        radius*=glm::mix(1.f,square,body);
        if(!inside) {
            const float across=std::abs(std::tan(std::remainder(angle,pi*.5f)));
            const float corner=glm::smoothstep(.38f,.52f,across);
            for(int rib=0;rib<17;++rib)
                radius+=.018f*gaussian(t-(.070f+rib*.0535f),.0085f)*corner*body;
            radius+=.008f*gaussian(across-.43f,.055f)*body;
            radius+=.012f*(gaussian(t-.052f,.008f)+gaussian(t-.943f,.008f));
        }
    }
    if(shape==1&&!inside) {
        for(int ring=0;ring<9;++ring)radius+=.011f*gaussian(t-(.705f+.014f*ring),.0038f);
        for(int flower=0;flower<6;++flower) {
            radius+=.010f*rosette(angle,t,2*pi*flower/6.f,.635f,.40f,.065f,8);
            radius+=.006f*rosette(angle,t,2*pi*flower/6.f,.855f,.33f,.023f,6);
        }
    }
    if(shape==2&&!inside) {
        radius+=.043f*gaussian(t-(.39f+.006f*std::cos(18*angle)),.014f);
        for(float band:{.026f,.12f,.645f,.678f,.758f,.815f,.875f})
            radius+=.014f*gaussian(t-band,.006f);
        for(int flower=0;flower<6;++flower) {
            radius+=.012f*rosette(angle,t,2*pi*flower/6.f,.732f,.36f,.034f,8);
            radius+=.009f*rosette(angle,t,2*pi*(flower+.5f)/6.f,.636f,.32f,.028f,7);
        }
    }
    if(shape==5) {
        // Narrow raised fillets, not a sinusoidally corrugated entire pot.
        const float body=glm::smoothstep(.035f,.10f,t)*(1-glm::smoothstep(.63f,.69f,t));
        const float lobe=std::pow(.5f+.5f*std::cos(6*angle),14.f);
        radius+=.025f*lobe*body;
    }
    if(shape==3) {
        if(!inside)radius+=.011f*(gaussian(t-.70f,.008f)+gaussian(t-.77f,.008f));
        const float a=2*pi*(face+.5f)/8.f,b=a+2*pi/8.f;
        const auto edge=glm::mix(glm::vec2(std::cos(a),std::sin(a)),
                                 glm::vec2(std::cos(b),std::sin(b)),u);
        return {edge.x*radius,t*heights[shape],edge.y*radius*.77f};
    }
    return {radius*std::cos(angle),t*heights[shape],radius*std::sin(angle)};
}

// Nonlinear surface mapping with the actual Jacobian inverse-transpose. This
// keeps sculpted petals attached to the changing vessel radius along their length.
template<class Mapping>
void appendMappedEllipsoid(MeshData& mesh,int detail,const Mapping& mapping) {
    const auto first=mesh.vertices.size();
    appendEllipsoid(mesh,{0,0,0},{1,1,1},glm::mat3(1),detail);
    for(auto i=first;i<mesh.vertices.size();++i) {
        auto& v=mesh.vertices[i];const auto p=v.position;
        constexpr float e=.0005f;
        const glm::mat3 jacobian((mapping(p+glm::vec3(e,0,0))-mapping(p-glm::vec3(e,0,0)))/(2*e),
            (mapping(p+glm::vec3(0,e,0))-mapping(p-glm::vec3(0,e,0)))/(2*e),
            (mapping(p+glm::vec3(0,0,e))-mapping(p-glm::vec3(0,0,e)))/(2*e));
        v.position=mapping(p);
        v.normal=glm::normalize(glm::transpose(glm::inverse(jacobian))*v.normal);
    }
}

void appendLotusPetal(MeshData& mesh,float angle,float level,float halfHeight,
                      float width,float relief,bool downward,int detail) {
    appendMappedEllipsoid(mesh,detail,[&](glm::vec3 p) {
        const float y=level*heights[2]+p.y*halfHeight;
        const float taper=1.f+(downward?.48f:-.48f)*p.y;
        const float bodyRadius=referenceRadius(2,y/heights[2]);
        const float theta=angle-p.x*width*taper/std::max(.14f,bodyRadius);
        const float tip=downward?(1-p.y):(1+p.y);
        const float radius=bodyRadius+.008f+relief*p.z+.008f*tip*tip+
            .006f*gaussian(p.x,.12f)*(1-p.y*p.y);
        return glm::vec3(radius*std::cos(theta),y,radius*std::sin(theta));
    });
}

glm::vec3 cubic(glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d,float t) {
    const float s=1-t;return s*s*s*a+3*s*s*t*b+3*s*t*t*c+t*t*t*d;
}

// Revolved fitted accessory profile (caps and pedestal collars), closed at ends.
template<class Radius>
void appendLathe(MeshData& mesh,float bottom,float top,int detail,const Radius& radius) {
    const int columns=detail*2,rows=48;
    const auto surface=[&](float u,float t) {
        const float angle=2*pi*u,r=radius(t);
        return glm::vec3(r*std::cos(angle),glm::mix(bottom,top,t),r*std::sin(angle));
    };
    appendPatch(mesh,columns,rows,surface);
    for(float end:{0.f,1.f}) {
        std::vector<glm::vec3> ring;
        for(int i=0;i<=columns;++i)ring.push_back(surface(float(i)/columns,end));
        appendCap(mesh,ring,{0,end==0?-1.f:1.f,0});
    }
}

void appendLoop(MeshData& mesh,glm::vec3 center,float angle,float major,float minor,int detail) {
    const glm::vec3 side(-std::sin(angle),0,std::cos(angle)),up(0,1,0);
    const glm::vec3 normal=glm::cross(side,up);
    appendPatch(mesh,std::max(8,detail/2),detail*2,[&](float u,float v) {
        const float a=2*pi*u,b=2*pi*v;
        const auto radial=std::cos(b)*side+std::sin(b)*up;
        return center+major*radial+minor*(std::cos(a)*normal-std::sin(a)*radial);
    });
}

void appendPrismaticEar(MeshData& mesh,float x,float bottom,float top) {
    const glm::vec2 corners[]={{-.044f,-.052f},{.044f,-.052f},{.058f,-.038f},
        {.058f,.038f},{.044f,.052f},{-.044f,.052f},{-.058f,.038f},{-.058f,-.038f}};
    const auto point=[&](int face,float u,float t,bool inner) {
        const auto q=glm::mix(corners[face],corners[(face+1)%8],u)*(inner?.54f:1.f);
        return glm::vec3(x+q.x,glm::mix(bottom,top,t),q.y);
    };
    for(int face=0;face<8;++face) {
        appendPatch(mesh,1,1,[&](float u,float v){return point(face,u,v,false);});
        appendPatch(mesh,1,1,[&](float u,float v){return point(face,u,v,true);},true);
        for(float end:{0.f,1.f})appendPatch(mesh,1,1,[&](float u,float v) {
            return glm::mix(point(face,u,end,false),point(face,u,end,true),v);
        },end==0);
    }
}

// Planar centerline sweep. Recompute normals from the sampled surface, including
// variable tube thickness; the spout has an inner wall and an annular lip.
template<class Path,class Radius>
void appendTube(MeshData& mesh,int detail,const Path& path,const Radius& radius,bool hollow=false) {
    const int columns=std::max(10,detail/2),rows=std::max(24,detail*2);
    const auto tangent=[&](float t) {
        return glm::normalize(path(std::min(1.f,t+.0005f))-path(std::max(0.f,t-.0005f)));
    };
    const auto surface=[&](float u,float t,bool inner) {
        const glm::vec3 axis(0,0,1),across=glm::normalize(glm::cross(axis,tangent(t)));
        const float angle=2*pi*u,r=radius(t)*(inner?.66f:1.f);
        return path(t)+r*(std::cos(angle)*axis+std::sin(angle)*across);
    };
    appendPatch(mesh,columns,rows,[&](float u,float t){return surface(u,t,false);});
    if(hollow) {
        appendPatch(mesh,columns,rows,[&](float u,float t){return surface(u,t,true);},true);
        for(float end:{0.f,1.f})appendPatch(mesh,columns,1,[&](float u,float v){
            return glm::mix(surface(u,end,false),surface(u,end,true),v);
        },end==0.f);
    } else for(float end:{0.f,1.f}) {
        std::vector<glm::vec3> ring;
        for(int i=0;i<=columns;++i)ring.push_back(surface(float(i)/columns,end,false));
        appendCap(mesh,ring,tangent(end)*(end==0?-1.f:1.f));
    }
}

MeshData makeChineseCeramic(const PotteryParameters& p) {
    MeshData mesh;
    const int faces=p.shape==3?8:1;
    const int columns=faces==8?std::max(2,(p.radialSegments+7)/8):
        (p.shape==1||p.shape==2)?std::max(256,p.radialSegments*3):std::max(96,p.radialSegments*2);
    const int rows=p.shape==0?std::max(256,p.verticalSegments*4):
        p.shape==3?std::max(96,p.verticalSegments*2):std::max(256,p.verticalSegments*3);
    const float bodyTop=p.shape==1?.885f:p.shape==2?.885f:p.shape==5?.87f:1.f;
    const float floor=.065f/heights[p.shape];
    const auto contour=[&](int face,float u,float t,bool inside) {
        return ceramicPoint(p.shape,face,u,t,inside);
    };
    for(int face=0;face<faces;++face) {
        const auto first=mesh.vertices.size();
        appendPatch(mesh,columns,rows,[&](float u,float t){return contour(face,u,t*bodyTop,false);});
        appendPatch(mesh,columns,rows,[&](float u,float t){return contour(face,u,floor+t*(bodyTop-floor),true);},true);
        appendPatch(mesh,columns,1,[&](float u,float v){
            return glm::mix(contour(face,u,bodyTop,false),contour(face,u,bodyTop,true),v);
        });
        for(auto i=first;i<mesh.vertices.size();++i)
            mesh.vertices[i].uv.x=(face+mesh.vertices[i].uv.x)/faces;
    }
    for(bool inside:{false,true}) {
        std::vector<glm::vec3> ring;
        for(int face=0;face<faces;++face)for(int i=0;i<columns;++i)
            ring.push_back(contour(face,float(i)/columns,inside?floor:0,inside));
        ring.push_back(ring.front());
        appendCap(mesh,ring,{0,inside?1.f:-1.f,0});
    }
    const int detail=std::clamp(p.radialSegments/2,12,32);
    if(p.shape==1)for(float sign:{-1.f,1.f}) {
        const auto path=[&](float t) {
            auto q=cubic({.25f,1.42f,0},{.49f,2.15f,0},{.34f,2.26f,0},{.13f,2.035f,0},t);
            q.x*=sign;return q;
        };
        appendTube(mesh,detail,path,[](float t){return .030f+.007f*std::sin(pi*t);});
        for(float t:{.08f,.27f,.49f,.69f}) {
            auto q=path(t);q.x+=sign*.025f;
            appendEllipsoid(mesh,q,{.025f,.032f,.032f},glm::mat3(1),detail);
        }
        appendEllipsoid(mesh,{sign*.22f,2.09f,0},{.077f,.064f,.060f},glm::mat3(1),detail);
        appendEllipsoid(mesh,{sign*.165f,2.065f,0},{.075f,.031f,.045f},glm::mat3(1),detail);
        // Lower jaw meets the flared lip: the dragons grip the vessel mouth.
        appendEllipsoid(mesh,{sign*.205f,2.000f,0},{.060f,.036f,.043f},glm::mat3(1),detail);
        for(float z:{-.055f,.055f}) {
            appendEllipsoid(mesh,{sign*.235f,2.115f,z},{.012f,.013f,.007f},glm::mat3(1),12);
            appendTube(mesh,detail,[&](float t) {
                return cubic({sign*.285f,2.115f,z},{sign*.25f,2.135f,z},
                    {sign*.195f,2.125f,z},{sign*.17f,2.09f,z},t);
            },[](float){return .008f;});
            appendTube(mesh,detail,[&](float t) {
                auto q=cubic({.23f,2.13f,z},{.30f,2.21f,z},{.37f,2.20f,z},{.40f,2.17f,z},t);
                q.x*=sign;return q;
            },[](float t){return .017f-.010f*t;});
        }
    }
    if(p.shape==2) {
        // The original has downward overlapping shoulder petals and upward lower
        // petals. They lie close to the vase rather than forming outward spikes.
        for(int petal=0;petal<18;++petal) {
            const float a=2*pi*petal/18.f;
            appendLotusPetal(mesh,a,.480f,.235f,.105f,.027f,true,detail);
            appendLotusPetal(mesh,a+pi/18,.545f,.170f,.092f,.027f,true,detail);
            appendLotusPetal(mesh,a,.591f,.095f,.065f,.023f,true,detail);
            appendLotusPetal(mesh,a+pi/18,.261f,.225f,.092f,.023f,false,detail);
            appendLotusPetal(mesh,a,.125f,.105f,.062f,.021f,false,detail);
        }
        // Six paired suspension loops at the neck/shoulder, plus two bridge ears.
        for(int ear=0;ear<6;++ear) {
            const float a=2*pi*ear/6.f;
            const glm::vec3 forward(std::cos(a),0,std::sin(a));
            for(float offset:{-.021f,.021f})
                appendLoop(mesh,forward*.295f+glm::vec3(-std::sin(a)*offset,1.585f,std::cos(a)*offset),
                    a,.055f,.014f,detail);
        }
        for(float sign:{-1.f,1.f})appendTube(mesh,detail,[&](float t) {
            return cubic({sign*.28f,2.06f,0},{sign*.40f,2.045f,0},
                         {sign*.40f,2.15f,0},{sign*.30f,2.17f,0},t);
        },[](float){return .020f;});
        // Shallow crown-shaped cover with a raised lotus bud group.
        appendLathe(mesh,2.225f,2.375f,detail,[](float t){return .305f+.040f*std::sin(pi*t)-.145f*t;});
        for(int leaf=0;leaf<12;++leaf) {
            const float a=2*pi*leaf/12.f;
            const glm::vec3 f(std::cos(a),0,std::sin(a)),side(f.z,0,-f.x);
            appendMappedEllipsoid(mesh,detail,[&](glm::vec3 q) {
                return f*(.20f+.035f*q.y+.020f*q.z)+side*(.057f*q.x*(1-.48f*q.y))+
                    glm::vec3(0,2.365f+.095f*q.y,0);
            });
        }
        appendEllipsoid(mesh,{0,2.421f,0},{.082f,.095f,.082f},glm::mat3(1),detail);
    }
    if(p.shape==3)for(float sign:{-1.f,1.f})
        appendPrismaticEar(mesh,sign*.268f,1.18f,1.52f);
    if(p.shape==5) {
        appendTube(mesh,detail,[](float t) {
            return cubic({.425f,1.21f,0},{.49f,1.43f,0},{.45f,1.66f,0},{.735f,1.735f,0},t);
        },[](float t){return .092f-.054f*t;},true);
        for(float z:{-.028f,.028f})appendTube(mesh,detail,[&](float t) {
            if(t<.58f)return cubic({-.43f,.66f,z},{-.58f,1.19f,z},{-.69f,1.78f,z},{-.47f,1.71f,z},t/.58f);
            return cubic({-.47f,1.71f,z},{-.30f,1.68f,z},{-.25f,1.51f,z},{-.25f,1.40f,z},(t-.58f)/.42f);
        },[](float){return .025f;});
        appendLathe(mesh,1.779f,1.954f,detail,[](float t) {
            return .205f*std::pow(1-t,.63f)+.020f;
        });
        appendTube(mesh,detail,[](float t) {
            return glm::vec3(.065f*std::sin(2*pi*t),1.966f+.045f*(1-std::cos(2*pi*t))*.5f,
                             .022f*std::sin(4*pi*t));
        },[](float){return .010f;});
    }
    const glm::vec3 scale(p.widthScale,p.heightScale,p.widthScale);
    for(auto& vertex:mesh.vertices) {
        vertex.position*=scale;
        vertex.normal=glm::normalize(vertex.normal/scale);
    }
    return mesh;
}

}

MeshData makePottery(const PotteryParameters& p) {
    validate(p);
    if(p.shape!=4)return makeChineseCeramic(p);
    MeshData mesh;
    const int radial = p.radialSegments, vertical = p.verticalSegments;
    const float height = potteryHeight(p), thickness = .065f * p.widthScale;
    const float baseThickness = .065f * p.heightScale;
    auto radius = [&p](float t) { return profileRadius(p.shape, t) * p.widthScale; };
    auto appendSurface = [&](bool inner) {
        std::uint32_t start = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int j = 0; j <= vertical; ++j) {
            float f = static_cast<float>(j) / vertical;
            float y = inner ? baseThickness + f*(height-baseThickness) : f*height;
            float t = y / height;
            const auto profile = sampleProfile(p.shape,t);
            float derivative = profile.slope*p.widthScale/height;
            float r = profile.radius*p.widthScale - (inner ? thickness : 0.f);
            for (int i = 0; i <= radial; ++i) {
                float u = static_cast<float>(i) / radial;
                float angle = u*2*pi, c = std::cos(angle), s = std::sin(angle);
                glm::vec3 n = glm::normalize(glm::vec3(c,-derivative,s));
                if (inner) n = -n;
                mesh.vertices.push_back({{r*c,y,r*s}, n, {u,t}});
            }
        }
        for (int j = 0; j < vertical; ++j) for (int i = 0; i < radial; ++i) {
            std::uint32_t a=start+j*(radial+1)+i, b=a+radial+1;
            if (!inner) mesh.indices.insert(mesh.indices.end(), {a,b,a+1,a+1,b,b+1});
            else mesh.indices.insert(mesh.indices.end(), {a,a+1,b,a+1,b+1,b});
        }
    };
    appendSurface(false);
    appendSurface(true);
    // Separate rim vertices retain the sharp edge and its upward normals.
    std::uint32_t rim = static_cast<std::uint32_t>(mesh.vertices.size());
    for (int i=0; i<=radial; ++i) {
        float u=static_cast<float>(i)/radial, a=u*2*pi;
        for (int inside=0; inside<2; ++inside) {
            float r=radius(1.f)-inside*thickness;
            mesh.vertices.push_back({{r*std::cos(a),height,r*std::sin(a)}, {0,1,0}, {u,static_cast<float>(inside)}});
        }
    }
    for(int i=0;i<radial;++i) {
        std::uint32_t a=rim+2*i;
        mesh.indices.insert(mesh.indices.end(), {a,a+1,a+2,a+2,a+1,a+3});
    }
    auto appendDisk = [&](float y, float r, bool up) {
        std::uint32_t center=static_cast<std::uint32_t>(mesh.vertices.size());
        glm::vec3 normal(0,up?1.f:-1.f,0);
        mesh.vertices.push_back({{0,y,0},normal,{.5f,.5f}});
        for (int i=0;i<=radial;++i) {
            float a=2*pi*static_cast<float>(i)/radial;
            mesh.vertices.push_back({{r*std::cos(a),y,r*std::sin(a)},normal,
                {.5f+.5f*std::cos(a),.5f+.5f*std::sin(a)}});
        }
        for (int i=0;i<radial;++i) {
            if(up) mesh.indices.insert(mesh.indices.end(),{center,center+2+i,center+1+i});
            else mesh.indices.insert(mesh.indices.end(),{center,center+1+i,center+2+i});
        }
    };
    appendDisk(0.f,radius(0.f),false);
    appendDisk(baseThickness,radius(baseThickness/height)-thickness,true);
    return mesh;
}

MeshData makeCube() {
    MeshData result;
    const glm::vec3 normal[6]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    const glm::vec3 tangent[6]={{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
    const glm::vec3 bitangent[6]={{0,1,0},{0,1,0},{0,0,-1},{0,0,1},{0,1,0},{0,1,0}};
    const glm::vec2 uv[4]={{0,0},{1,0},{1,1},{0,1}};
    for(int f=0;f<6;++f) {
        std::uint32_t first=static_cast<std::uint32_t>(result.vertices.size());
        for(auto t:uv) result.vertices.push_back({normal[f]*.5f+tangent[f]*(t.x-.5f)+bitangent[f]*(t.y-.5f), normal[f],t});
        result.indices.insert(result.indices.end(),{first,first+1,first+2,first,first+2,first+3});
    }
    return result;
}

MeshData makeBeveledBox(glm::vec3 size,float radius) {
    MeshData data;
    const auto cube=makeCube();
    const glm::vec3 half=size*.5f;
    const glm::vec3 core=half-glm::vec3(radius);
    const auto axisSteps=[radius](float extent) {
        return std::array<float,8>{0.f,.28f*radius/extent,.62f*radius/extent,radius/extent,
            1.f-radius/extent,1.f-.62f*radius/extent,1.f-.28f*radius/extent,1.f};
    };
    for(int face=0;face<6;++face) {
        const auto& corner=cube.vertices[face*4];
        const glm::vec3 origin=corner.position*size;
        const glm::vec3 dx=(cube.vertices[face*4+1].position-corner.position)*size;
        const glm::vec3 dy=(cube.vertices[face*4+3].position-corner.position)*size;
        const auto xs=axisSteps(glm::length(dx)),ys=axisSteps(glm::length(dy));
        const std::uint32_t first=static_cast<std::uint32_t>(data.vertices.size());
        for(float y:ys) for(float x:xs) {
            const glm::vec3 point=origin+x*dx+y*dy;
            const glm::vec3 inner=glm::clamp(point,-core,core);
            const glm::vec3 normal=glm::normalize(point-inner);
            data.vertices.push_back({inner+radius*normal,normal,{x,y}});
        }
        const std::uint32_t count=static_cast<std::uint32_t>(xs.size());
        for(std::uint32_t y=0;y+1<count;++y) for(std::uint32_t x=0;x+1<count;++x) {
            const auto a=first+y*count+x;
            data.indices.insert(data.indices.end(),{a,a+1,a+count+1,a,a+count+1,a+count});
        }
    }
    return data;
}

void runGeometryTests() {
    std::array<float,6> signatures{};
    for(int shape=0;shape<6;++shape) {
        const glm::vec2 scales[]={{.65f,.65f},{1,1},{1.35f,1.35f},{.65f,1.35f},{1.35f,.65f}};
        for(int state=0;state<5;++state) {
            PotteryParameters p{shape,scales[state].x,scales[state].y,state==3?16:state==4?96:48,40};
            auto m=makePottery(p);
            require(!m.vertices.empty() && m.indices.size()%3==0,"empty or invalid triangle list");
            for(const auto& v:m.vertices) {
                require(std::isfinite(v.position.x)&&std::isfinite(v.position.y)&&std::isfinite(v.position.z),"non-finite position");
                require(std::abs(glm::length(v.normal)-1.f)<.001f,"non-unit normal");
                require(v.position.y>=0 && v.position.y<=potteryHeight(p)+.001f,"height bounds");
            }
            for(std::size_t i=0;i<m.indices.size();i+=3) {
                for(int k=0;k<3;++k) require(m.indices[i+k]<m.vertices.size(),"index out of range");
                const auto& a=m.vertices[m.indices[i]]; const auto& b=m.vertices[m.indices[i+1]]; const auto& c=m.vertices[m.indices[i+2]];
                glm::vec3 cross=glm::cross(b.position-a.position,c.position-a.position);
                require(glm::length(cross)>1e-8f,"degenerate triangle");
                require(glm::dot(cross,a.normal+b.normal+c.normal)>0,"inverted triangle winding: shape "+
                    std::to_string(shape)+" state "+std::to_string(state)+" triangle "+std::to_string(i/3));
            }
            // The duplicate longitude endpoints must meet exactly at the seam.
            for(int j=0;j<=p.verticalSegments&&shape==4;++j) {
                auto a=m.vertices[j*(p.radialSegments+1)].position;
                auto b=m.vertices[j*(p.radialSegments+1)+p.radialSegments].position;
                require(glm::distance(a,b)<1e-5f,"open longitude seam");
            }
        }
        for(int j=1;j<10;++j) signatures[shape]+=profileRadius(shape,j/10.f)*j;
    }
    for(int i=0;i<6;++i) for(int j=i+1;j<6;++j)
        require(std::abs(signatures[i]-signatures[j])>.05f,"duplicate silhouettes");
    auto a=makePottery({0,1.f,1.f,32,24}); auto b=makePottery({0,1.3f,.7f,32,24});
    require(glm::distance(a.vertices[100].position,b.vertices[100].position)>.05f,"parameter change did not rebuild geometry");
    require(glm::length(ceramicPoint(0,0,.125f,.4f,false))>
            glm::length(ceramicPoint(0,0,0,.4f,false))+.03f,"cong contour became circular");
    for(int j=0;j<=48;++j)for(bool inside:{false,true}) {
        const float t=float(j)/48;
        for(int face=0;face<8;++face)
            require(glm::distance(ceramicPoint(3,face,1,t,inside),ceramicPoint(3,(face+1)%8,0,t,inside))<1e-5f,
                    "open octagonal panel edge");
        for(int shape:{0,1,2,5})
            require(glm::distance(ceramicPoint(shape,0,0,t,inside),ceramicPoint(shape,0,1,t,inside))<1e-5f,
                    "open ceramic seam");
    }
    const auto low=makePottery({2,1,1,16,48}),high=makePottery({2,1,1,96,48});
    require(low.vertices.size()<high.vertices.size(),"ceramic detail control");
    const auto octagon=makePottery({3,1,1,64,48});
    constexpr int rows=96,columns=8;
    constexpr int faceStride=2*(rows+1)*(columns+1)+2*(columns+1);
    const auto& edgeA=octagon.vertices[48*(columns+1)+columns];
    const auto& edgeB=octagon.vertices[faceStride+48*(columns+1)];
    require(glm::distance(edgeA.position,edgeB.position)<1e-5f,"octagonal seam positions");
    require(glm::dot(edgeA.normal,edgeB.normal)<.9f,"octagonal crease normals lost");
    std::cout<<"PASS: square contour, ceramic detail, octagonal seam closure and crease normals.\n";
    bool rejected=false;
    try { makePottery({8,1.f,1.f,32,24}); } catch(const std::invalid_argument&) { rejected=true; }
    require(rejected,"invalid input accepted");
    std::cout<<"PASS: 30 pottery meshes; normals, indices, triangle winding, seams, distinct profiles and parameter rebuild.\n";
}
}

