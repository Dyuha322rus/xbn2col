#define _CRT_SECURE_NO_WARNINGS
#include "Col3Writer.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <vector>

static inline void WriteU8(std::vector<uint8_t>& buf, uint8_t v) { buf.push_back(v); }
static inline void WriteU16LE(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
}
static inline void WriteS16LE(std::vector<uint8_t>& buf, int16_t v) {
    WriteU16LE(buf, static_cast<uint16_t>(v));
}
static inline void WriteU32LE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
    buf.push_back((v >> 16) & 0xFF);
    buf.push_back((v >> 24) & 0xFF);
}
static inline void WriteFloatLE(std::vector<uint8_t>& buf, float f) {
    uint32_t raw;
    std::memcpy(&raw, &f, 4);
    WriteU32LE(buf, raw);
}

static uint8_t MapGta5ToSaMaterial(uint8_t gta5Mat) {
    if (gta5Mat == 0) return 0;

    if (gta5Mat >= 1 && gta5Mat <= 17) {
        switch (gta5Mat) {
        case 1:
        case 2:
        case 3:
        case 8:  return 2;
        case 4:
        case 5:
        case 6:
        case 7:  return 1;
        case 9:
        case 10:
        case 11:
        case 12:
        case 16:
        case 17: return 19;
        case 13: return 5;
        case 14:
        case 15: return 6;
        }
    }

    if (gta5Mat >= 18 && gta5Mat <= 45) {
        if (gta5Mat <= 24) return 28;
        if (gta5Mat <= 30) return 27;
        if (gta5Mat <= 34) return 26;
        if (gta5Mat == 35 || gta5Mat == 36 || gta5Mat == 43) return 22;
        return 24;
    }

    if (gta5Mat >= 46 && gta5Mat <= 54) {
        if (gta5Mat == 46 || gta5Mat == 49) return 11;
        if (gta5Mat == 47 || gta5Mat == 48) return 9;
        if (gta5Mat == 50 || gta5Mat == 52) return 14;
        return 42;
    }

    if (gta5Mat >= 55 && gta5Mat <= 68) {
        if (gta5Mat == 61 || gta5Mat == 62 || gta5Mat == 64 || gta5Mat == 65) return 58;
        if (gta5Mat >= 58 && gta5Mat <= 60 || gta5Mat == 63 || gta5Mat == 66) return 51;
        return 52;
    }

    if (gta5Mat >= 69 && gta5Mat <= 80) {
        if (gta5Mat >= 74 && gta5Mat <= 77) return 44;
        return 42;
    }

    if (gta5Mat >= 81 && gta5Mat <= 111) {
        if (gta5Mat == 81 || gta5Mat == 82) return 5;
        if (gta5Mat == 83 || gta5Mat == 96) return 42;
        if (gta5Mat >= 97 && gta5Mat <= 100 || gta5Mat == 109) return 35;
        if (gta5Mat == 101 || gta5Mat == 102) return 2;
        return 65;
    }

    if (gta5Mat >= 112 && gta5Mat <= 115) return 45;

    if (gta5Mat >= 116 && gta5Mat <= 124) {
        if (gta5Mat >= 120) return 45;
        return 52;
    }

    if (gta5Mat >= 125 && gta5Mat <= 128) return 38;

    switch (gta5Mat) {
    case 172: return 52;
    case 173: return 38;
    case 174: return 6;
    case 175: return 5;
    case 177:
    case 178: return 42;
    case 179: return 19;
    case 180: return 14;
    case 181: return 52;
    default:  return 0;
    }
}

struct TFaceGroup {
    float minX, minY, minZ;
    float maxX, maxY, maxZ;
    uint16_t startFace;
    uint16_t endFace;
};

static void BuildCol3Block(const XbnChunk& chunk, const std::string& modelName, std::vector<uint8_t>& outBuf) {
    float minX = 1e9f, minY = 1e9f, minZ = 1e9f;
    float maxX = -1e9f, maxY = -1e9f, maxZ = -1e9f;

    for (const auto& v : chunk.vertices) {
        minX = std::min(minX, v.x); minY = std::min(minY, v.y); minZ = std::min(minZ, v.z);
        maxX = std::max(maxX, v.x); maxY = std::max(maxY, v.y); maxZ = std::max(maxZ, v.z);
    }

    float cx = (minX + maxX) * 0.5f;
    float cy = (minY + maxY) * 0.5f;
    float cz = (minZ + maxZ) * 0.5f;

    float maxDistSq = 0.0f;
    for (const auto& v : chunk.vertices) {
        float dx = v.x - cx, dy = v.y - cy, dz = v.z - cz;
        maxDistSq = std::max(maxDistSq, dx * dx + dy * dy + dz * dz);
    }
    float radius = std::sqrt(maxDistSq) + 1.0f;

    // Сортируем треугольники по пространству (по X, затем по Y) для эффективных FaceGroups
    std::vector<XbnTriangle> sortedTris = chunk.triangles;
    std::sort(sortedTris.begin(), sortedTris.end(), [&](const XbnTriangle& a, const XbnTriangle& b) {
        float ax = chunk.vertices[a.v1].x + chunk.vertices[a.v2].x + chunk.vertices[a.v3].x;
        float bx = chunk.vertices[b.v1].x + chunk.vertices[b.v2].x + chunk.vertices[b.v3].x;
        if (std::fabs(ax - bx) > 1.0f) return ax < bx;
        float ay = chunk.vertices[a.v1].y + chunk.vertices[a.v2].y + chunk.vertices[a.v3].y;
        float by = chunk.vertices[b.v1].y + chunk.vertices[b.v2].y + chunk.vertices[b.v3].y;
        return ay < by;
        });

    // Формируем FaceGroups (по 64 треугольника в группе)
    std::vector<TFaceGroup> faceGroups;
    const size_t groupSize = 64;
    for (size_t start = 0; start < sortedTris.size(); start += groupSize) {
        size_t end = std::min(start + groupSize, sortedTris.size());
        TFaceGroup fg = { 1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f,
                          static_cast<uint16_t>(start), static_cast<uint16_t>(end - 1) };
        for (size_t k = start; k < end; ++k) {
            uint16_t idxs[3] = { sortedTris[k].v1, sortedTris[k].v2, sortedTris[k].v3 };
            for (int m = 0; m < 3; ++m) {
                const auto& v = chunk.vertices[idxs[m]];
                fg.minX = std::min(fg.minX, v.x); fg.minY = std::min(fg.minY, v.y); fg.minZ = std::min(fg.minZ, v.z);
                fg.maxX = std::max(fg.maxX, v.x); fg.maxY = std::max(fg.maxY, v.y); fg.maxZ = std::max(fg.maxZ, v.z);
            }
        }
        faceGroups.push_back(fg);
    }

    std::vector<uint8_t> body;

    // 1. ModelName (22 байта) + ModelID (2 байта)
    char nameBuf[22] = { 0 };
    std::strncpy(nameBuf, modelName.c_str(), 21);
    for (int i = 0; i < 22; ++i) WriteU8(body, static_cast<uint8_t>(nameBuf[i]));
    WriteU16LE(body, 0);

    // 2. TBounds (40 байт)
    WriteFloatLE(body, minX - 1.0f); WriteFloatLE(body, minY - 1.0f); WriteFloatLE(body, minZ - 1.0f);
    WriteFloatLE(body, maxX + 1.0f); WriteFloatLE(body, maxY + 1.0f); WriteFloatLE(body, maxZ + 1.0f);
    WriteFloatLE(body, cx);          WriteFloatLE(body, cy);          WriteFloatLE(body, cz);
    WriteFloatLE(body, radius);

    // 3. Заголовок COL3 (36 байт)
    uint16_t numFaces = static_cast<uint16_t>(sortedTris.size());
    uint32_t flags = faceGroups.empty() ? 2 : 10; // 2 (notEmpty) | 8 (hasFaceGroups)

    uint32_t offSpheres = 116;
    uint32_t offBoxes = 116;
    uint32_t offLines = 116;
    uint32_t offVertices = 116;

    size_t vertsBytes = chunk.vertices.size() * 6;
    size_t vertsPaddedBytes = (vertsBytes + 3) & ~size_t(3);
    size_t fgBytes = faceGroups.empty() ? 0 : (faceGroups.size() * 28 + 4);
    uint32_t offFaces = static_cast<uint32_t>(offVertices + vertsPaddedBytes + fgBytes);
    uint32_t offTriPlanes = 0;

    WriteU16LE(body, 0);        // numSpheres
    WriteU16LE(body, 0);        // numBoxes
    WriteU16LE(body, numFaces); // numFaces
    WriteU8(body, 0);           // numLines
    WriteU8(body, 0);           // padding
    WriteU32LE(body, flags);
    WriteU32LE(body, offSpheres);
    WriteU32LE(body, offBoxes);
    WriteU32LE(body, offLines);
    WriteU32LE(body, offVertices);
    WriteU32LE(body, offFaces);
    WriteU32LE(body, offTriPlanes);

    // Поля тени (COL3)
    WriteU32LE(body, 0); // numShadowFaces
    WriteU32LE(body, 0); // offShadowVertices
    WriteU32LE(body, 0); // offShadowFaces

    // 4. Массив вершин (int16 * 128)
    for (const auto& v : chunk.vertices) {
        int32_t ix = static_cast<int32_t>(std::lround(v.x * 128.0f));
        int32_t iy = static_cast<int32_t>(std::lround(v.y * 128.0f));
        int32_t iz = static_cast<int32_t>(std::lround(v.z * 128.0f));
        ix = std::max(-32767, std::min(32767, ix));
        iy = std::max(-32767, std::min(32767, iy));
        iz = std::max(-32767, std::min(32767, iz));
        WriteS16LE(body, static_cast<int16_t>(ix));
        WriteS16LE(body, static_cast<int16_t>(iy));
        WriteS16LE(body, static_cast<int16_t>(iz));
    }
    while (body.size() % 4 != 0) WriteU8(body, 0);

    // 4.5. Массив FaceGroups (в COL3 записывается перед offFaces: сначала группы, затем uint32 count)
    if (!faceGroups.empty()) {
        for (const auto& fg : faceGroups) {
            WriteFloatLE(body, fg.minX); WriteFloatLE(body, fg.minY); WriteFloatLE(body, fg.minZ);
            WriteFloatLE(body, fg.maxX); WriteFloatLE(body, fg.maxY); WriteFloatLE(body, fg.maxZ);
            WriteU16LE(body, fg.startFace);
            WriteU16LE(body, fg.endFace);
        }
        WriteU32LE(body, static_cast<uint32_t>(faceGroups.size()));
    }

    // 5. Массив полигонов TFace
    for (const auto& t : sortedTris) {
        WriteU16LE(body, t.v1);
        WriteU16LE(body, t.v3);
        WriteU16LE(body, t.v2);
        WriteU8(body, MapGta5ToSaMaterial(t.material));
        WriteU8(body, 0xFF);
    }
    while (body.size() % 4 != 0) WriteU8(body, 0);

    // Записываем заголовок COL3
    outBuf.push_back('C'); outBuf.push_back('O'); outBuf.push_back('L'); outBuf.push_back('3');
    WriteU32LE(outBuf, static_cast<uint32_t>(body.size()));
    outBuf.insert(outBuf.end(), body.begin(), body.end());
}

bool Col3Writer::Write(const std::string& filename, const XbnCollisionData& data, const std::string& baseModelName) {
    std::vector<uint8_t> finalBuffer;

    for (size_t i = 0; i < data.chunks.size(); ++i) {
        std::string suffix = data.chunks.at(i).nameSuffix + "_xbn";
        std::string trimmedBase = baseModelName;
        if (trimmedBase.size() + suffix.size() > 21) {
            trimmedBase = trimmedBase.substr(0, 21 - suffix.size());
        }
        std::string chunkName = trimmedBase + suffix;
        BuildCol3Block(data.chunks.at(i), chunkName, finalBuffer);
        printf("[INFO] Added COL3 block '%s' (world pos: %.2f, %.2f, %.2f)\n",
            chunkName.c_str(),
            data.chunks.at(i).centerX,
            data.chunks.at(i).centerY,
            data.chunks.at(i).centerZ);
    }
    if (finalBuffer.empty()) return false;
    FILE* f = fopen(filename.c_str(), "wb");
    if (!f) return false;
    fwrite(finalBuffer.data(), 1, finalBuffer.size(), f);
    fclose(f);
    return true;
}