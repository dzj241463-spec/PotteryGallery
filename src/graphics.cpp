#include "graphics.hpp"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace gallery {
Mesh::Mesh() {
    glGenVertexArrays(1,&vao); glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
}
Mesh::~Mesh() { glDeleteBuffers(1,&ebo);glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao); }
void Mesh::upload(const MeshData& data) {
    vertexCount=data.vertices.size();triangleCount=data.indices.size()/3;
    indexCount=static_cast<GLsizei>(data.indices.size());
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(data.vertices.size()*sizeof(Vertex)),data.vertices.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,static_cast<GLsizeiptr>(data.indices.size()*sizeof(std::uint32_t)),data.indices.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,position)));
    glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,normal)));
    glEnableVertexAttribArray(2);glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,uv)));
    glBindVertexArray(0);
}
void Mesh::draw() const { glBindVertexArray(vao);glDrawElements(GL_TRIANGLES,indexCount,GL_UNSIGNED_INT,nullptr); }
namespace {
std::string readText(const std::filesystem::path& file) {
    std::ifstream input(file);
    if(!input) throw std::runtime_error("Cannot open shader: "+file.string());
    std::ostringstream s;s<<input.rdbuf();return s.str();
}
GLuint compile(GLenum type,const std::string& source) {
    GLuint shader=glCreateShader(type);const char* ptr=source.c_str();
    glShaderSource(shader,1,&ptr,nullptr);glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok) {
        char log[4096]{};glGetShaderInfoLog(shader,sizeof(log),nullptr,log);
        glDeleteShader(shader);throw std::runtime_error(std::string("Shader compile failed: ")+log);
    }
    return shader;
}
}
Shader::Shader(const std::filesystem::path& directory) {
    GLuint vertex=compile(GL_VERTEX_SHADER,readText(directory/"gallery.vert"));
    GLuint fragment=0;
    try { fragment=compile(GL_FRAGMENT_SHADER,readText(directory/"gallery.frag")); }
    catch(...) {glDeleteShader(vertex);throw;}
    program=glCreateProgram();glAttachShader(program,vertex);glAttachShader(program,fragment);glLinkProgram(program);
    glDeleteShader(vertex);glDeleteShader(fragment);
    GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok) {
        char log[4096]{};glGetProgramInfoLog(program,sizeof(log),nullptr,log);
        glDeleteProgram(program);program=0;throw std::runtime_error(std::string("Shader link failed: ")+log);
    }
}
Shader::~Shader() {glDeleteProgram(program);}
void Shader::use() const {glUseProgram(program);}
void Shader::set(const char* n,const glm::mat4& v) const {glUniformMatrix4fv(glGetUniformLocation(program,n),1,GL_FALSE,glm::value_ptr(v));}
void Shader::set(const char* n,const glm::vec3& v) const {glUniform3fv(glGetUniformLocation(program,n),1,glm::value_ptr(v));}
void Shader::set(const char* n,const glm::vec2& v) const {glUniform2fv(glGetUniformLocation(program,n),1,glm::value_ptr(v));}
void Shader::set(const char* n,float v) const {glUniform1f(glGetUniformLocation(program,n),v);}
void Shader::set(const char* n,const float* v,GLsizei count) const {glUniform1fv(glGetUniformLocation(program,n),count,v);}
void Shader::set(const char* n,int v) const {glUniform1i(glGetUniformLocation(program,n),v);}

ShadowMaps::ShadowMaps() {
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_DEPTH_COMPONENT24,resolution,resolution,kShadowLayerCount,
                 0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
    glBindTexture(GL_TEXTURE_2D_ARRAY,0);
    glGenFramebuffers(1,&framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glFramebufferTextureLayer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,texture,0,0);
    const bool ready=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    if(!ready) {
        glDeleteFramebuffers(1,&framebuffer);
        glDeleteTextures(1,&texture);
        throw std::runtime_error("Could not create gallery shadow maps");
    }
}
ShadowMaps::~ShadowMaps() {
    glDeleteFramebuffers(1,&framebuffer);
    glDeleteTextures(1,&texture);
}
void ShadowMaps::begin() const {
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY,0);
    glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
    glViewport(0,0,resolution,resolution);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
}
void ShadowMaps::clearLayer(int layer) const {
    glFramebufferTextureLayer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,texture,0,layer);
    glClear(GL_DEPTH_BUFFER_BIT);
}
void ShadowMaps::end() const {glBindFramebuffer(GL_FRAMEBUFFER,0);}
void ShadowMaps::bind(int unit) const {
    glActiveTexture(GL_TEXTURE0+unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
}

namespace {
// Periodic value noise gives both color and height a continuous longitude seam.
float tileNoise(float u,float v,int cellsX,int cellsY) {
    const float x=u*cellsX,y=v*cellsY;
    const int ix=static_cast<int>(x),iy=static_cast<int>(y);
    const float fx=x-ix,fy=y-iy;
    const auto sample=[=](int dx,int dy) {
        auto a=static_cast<std::uint32_t>((ix+dx)%cellsX);
        auto b=static_cast<std::uint32_t>((iy+dy)%cellsY);
        std::uint32_t hash=(a*374761393u+b*668265263u)^0x6c8e9cf5u;
        hash=(hash^(hash>>13))*1274126177u;
        return static_cast<float>((hash^(hash>>16))&65535u)/65535.f;
    };
    const float sx=fx*fx*(3.f-2.f*fx),sy=fy*fy*(3.f-2.f*fy);
    return glm::mix(glm::mix(sample(0,0),sample(1,0),sx),
                    glm::mix(sample(0,1),sample(1,1),sx),sy);
}

// Periodic Voronoi edge distance: stylized glaze crazing generated from code,
// without copying museum photographs into an application texture.
float crackleEdge(float u,float v,int cellsX,int cellsY) {
    const glm::vec2 p(u*cellsX,v*cellsY);
    const glm::ivec2 cell=glm::ivec2(glm::floor(p));
    const auto site=[&](int x,int y) {
        const auto a=static_cast<std::uint32_t>((x%cellsX+cellsX)%cellsX);
        const auto b=static_cast<std::uint32_t>((y%cellsY+cellsY)%cellsY);
        std::uint32_t h=(a*374761393u+b*668265263u)^0x9e3779b9u;
        h=(h^(h>>13))*1274126177u;
        const float jx=.18f+.64f*(h&65535u)/65535.f;
        h=(h^(h>>15))*2246822519u;
        const float jy=.18f+.64f*(h&65535u)/65535.f;
        return glm::vec2(x+jx,y+jy)-p;
    };
    glm::vec2 nearest(0);float best=1e10f;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x) {
        const auto a=site(cell.x+x,cell.y+y);const float d=glm::dot(a,a);
        if(d<best){best=d;nearest=a;}
    }
    float edge=1.f;
    for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x) {
        const auto other=site(cell.x+x,cell.y+y),delta=other-nearest;
        const float len=glm::length(delta);
        if(len>.001f)edge=std::min(edge,glm::dot((nearest+other)*.5f,delta/len));
    }
    return edge;
}
}
GLuint makeTexture(int style) {
    constexpr int size=512;
    constexpr float turn=6.28318530718f;
    std::vector<std::uint16_t> pixels(size*size*4);
    for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
        const float u=(x+.5f)/size,v=(y+.5f)/size;
        const float grain=tileNoise(u,v,142,84);
        glm::vec3 color;
        float height=.5f;
        if(style==0) {
            const float cloud=tileNoise(u,v,7,9);
            const float mottling=tileNoise(u,v,23,18);
            const float vein=std::sin(turn*(3.f*u-2.f*v+.65f*cloud));
            const float edge=static_cast<float>(std::min({x%(size/2),size/2-1-x%(size/2),
                                                          y%(size/2),size/2-1-y%(size/2)}));
            const float slab=((x/(size/2)+y/(size/2))%2)==0?.96f:.91f;
            const float stone=slab+.06f*(cloud-.5f)+.036f*(mottling-.5f)+.017f*(grain-.5f)+.018f*vein;
            color=glm::vec3(stone*glm::mix(.76f,1.f,glm::smoothstep(.0f,3.4f,edge)));
        } else if(style==4) {
            const float lime=tileNoise(u,v,9,11);
            const float plaster=tileNoise(u,v,40,37);
            color=glm::vec3(.91f+.075f*(lime-.5f)+.042f*(plaster-.5f)+.027f*(grain-.5f));
        } else if(style>=5) {
            const float cloud=tileNoise(u,v,8,11),fine=tileNoise(u,v,42,37);
            const int cx=style==9?19:style==8?9:5,cy=style==9?25:style==8?14:8;
            const float edge=crackleEdge(u,v,cx,cy);
            const float cracks=1.f-glm::smoothstep(.006f,.021f,edge);
            const float darkness=style==9?.48f:style==5?.19f:style==8?.12f:.035f;
            color=glm::vec3(.94f+.08f*(cloud-.5f)+.025f*(fine-.5f));
            color*=1.f-darkness*cracks;
            if(style==6) {
                const float weather=glm::smoothstep(.40f,.73f,cloud+.20f*(fine-.5f));
                color*=glm::mix(glm::vec3(1.05f,1.02f,.96f),glm::vec3(.66f,.55f,.40f),weather*.48f);
            }
            if(style==7)color*=glm::vec3(.86f+.19f*cloud,.84f+.16f*cloud,.72f+.12f*cloud);
            if(style==8) {
                const float stain=glm::smoothstep(.61f,.80f,cloud);
                color*=glm::mix(glm::vec3(1),glm::vec3(.82f,.77f,.62f),stain*.35f);
            }
            height=.5f+.025f*(fine-.5f)+.009f*(grain-.5f)-.008f*cracks;
        } else {
            const float pooled=tileNoise(u,v,9,13);
            const float cloud=tileNoise(u,v,37,32);
            const float throwMarks=std::sin(turn*(46.f*v+.18f*pooled));
            const float speckles=glm::smoothstep(.78f,.98f,grain);
            color=glm::vec3(.85f+.18f*pooled+.045f*cloud-.20f*speckles);
            height=.5f+.11f*(cloud-.5f)+.065f*(grain-.5f)+.014f*throwMarks;
            if(style==1) {
                const float bandDistance=std::min(std::abs(v-.31f),std::abs(v-.64f));
                const float band=1.f-glm::smoothstep(.017f,.038f,bandDistance+.011f*(pooled-.5f));
                color*=glm::mix(glm::vec3(1),glm::vec3(.50f,.59f,.63f),band);
                height+=.055f*band;
            } else if(style==2) {
                const float twist=turn*(9.f*u+5.f*v+.15f*pooled);
                const float stroke=glm::smoothstep(.87f,.99f,std::cos(twist));
                color*=glm::mix(glm::vec3(1),glm::vec3(.61f,.71f,.72f),stroke);
                height+=.065f*stroke;
            }
        }
        const int offset=(y*size+x)*4;
        for(int c=0;c<3;++c) pixels[offset+c]=static_cast<std::uint16_t>(std::clamp(color[c],0.f,1.f)*65535.f);
        pixels[offset+3]=static_cast<std::uint16_t>(std::clamp(height,0.f,1.f)*65535.f);
    }
    GLuint id=0;glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16,size,size,0,GL_RGBA,GL_UNSIGNED_SHORT,pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    return id;
}
void saveFramebufferBMP(const std::filesystem::path& file,int w,int h) {
    if(w<=0||h<=0) throw std::invalid_argument("Invalid screenshot size");
    int stride=(w*3+3)&~3;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(stride)*h);
    glPixelStorei(GL_PACK_ALIGNMENT,4);glReadBuffer(GL_BACK);
    glReadPixels(0,0,w,h,GL_BGR,GL_UNSIGNED_BYTE,pixels.data());
    if(!file.parent_path().empty()) std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file,std::ios::binary);
    if(!out) throw std::runtime_error("Cannot write screenshot: "+file.string());
    auto u16=[&](std::uint16_t v){for(int i=0;i<2;++i)out.put(static_cast<char>((v>>(8*i))&255));};
    auto u32=[&](std::uint32_t v){for(int i=0;i<4;++i)out.put(static_cast<char>((v>>(8*i))&255));};
    out.put('B');out.put('M');u32(54+stride*h);u16(0);u16(0);u32(54);
    u32(40);u32(w);u32(h);u16(1);u16(24);u32(0);u32(stride*h);u32(2835);u32(2835);u32(0);u32(0);
    out.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));
    if(!out) throw std::runtime_error("Screenshot write failed");
}
}
