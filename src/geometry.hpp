#pragma once
#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

namespace gallery {
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
};
struct PotteryParameters {
    int shape = 0;
    float heightScale = 1.f;
    float widthScale = 1.f;
    int radialSegments = 64;
    int verticalSegments = 48;
};
constexpr int kObjectCount = 6;
extern const char* const kNames[kObjectCount];
extern const char* const kDescriptions[kObjectCount];
float potteryHeight(const PotteryParameters& parameters);
float profileRadius(int shape, float t);
MeshData makePottery(const PotteryParameters& parameters);
MeshData makeCube();
MeshData makeBeveledBox(glm::vec3 size,float radius);
void runGeometryTests();
}
