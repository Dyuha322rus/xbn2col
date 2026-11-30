#pragma once
#include <cstdint>
#include <vector>
#include <string>

struct XbnTriangle {
    uint16_t v1, v2, v3;
    uint8_t material;
};

struct XbnVertex {
    float x, y, z;
};

// Отдельный чанк (дочерний phBoundBVH)
struct XbnChunk {
    std::string nameSuffix;
    float centerX = 0.0f;
    float centerY = 0.0f;
    float centerZ = 0.0f;
    std::vector<XbnVertex> vertices;
    std::vector<XbnTriangle> triangles;
};

struct XbnCollisionData {
    std::vector<XbnChunk> chunks;
    float boundingRadius = 0.0f;
};

class XbnParser {
public:
    static bool Parse(const std::string& filename, XbnCollisionData& outData);
};