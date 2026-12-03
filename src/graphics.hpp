#pragma once
#include "geometry.hpp"
#include <glad/glad.h>
#include <filesystem>
#include <string>

namespace gallery {
class Mesh {
public:
    Mesh();
    ~Mesh();
    Mesh(const Mesh&)=delete;
    Mesh& operator=(const Mesh&)=delete;
    void upload(const MeshData& data);
    void draw() const;
    std::size_t vertexCount=0;
    std::size_t triangleCount=0;
private:
    GLuint vao=0,vbo=0,ebo=0;
    GLsizei indexCount=0;
};
class Shader {
public:
    explicit Shader(const std::filesystem::path& directory);
    ~Shader();
    void use() const;
    void set(const char* name,const glm::mat4& value) const;
    void set(const char* name,const glm::vec3& value) const;
    void set(const char* name,const glm::vec2& value) const;
    void set(const char* name,float value) const;
    void set(const char* name,const float* values,GLsizei count) const;
    void set(const char* name,int value) const;
private:
    GLuint program=0;
};
constexpr int kFillShadowFaces=6;
constexpr int kShadowLayerCount=kObjectCount+kFillShadowFaces;
class ShadowMaps {
public:
    ShadowMaps();
    ~ShadowMaps();
    ShadowMaps(const ShadowMaps&)=delete;
    ShadowMaps& operator=(const ShadowMaps&)=delete;
    void begin() const;
    void clearLayer(int layer) const;
    void end() const;
    void bind(int unit) const;
private:
    static constexpr int resolution=768;
    GLuint framebuffer=0,texture=0;
};
GLuint makeTexture(int style);
void saveFramebufferBMP(const std::filesystem::path& path,int width,int height);
}
