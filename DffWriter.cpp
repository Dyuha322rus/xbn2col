#define _CRT_SECURE_NO_WARNINGS
#include "DffWriter.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <cstdint>

static inline void PushU32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
    buf.push_back((v >> 16) & 0xFF);
    buf.push_back((v >> 24) & 0xFF);
}

static inline void PushFloat(std::vector<uint8_t>& buf, float f) {
    uint32_t raw;
    std::memcpy(&raw, &f, 4);
    PushU32(buf, raw);
}

static void WriteRwHeader(std::vector<uint8_t>& buf, uint32_t type, uint32_t size, uint32_t version = 0x1803FFFF) {
    PushU32(buf, type);
    PushU32(buf, size);
    PushU32(buf, version);
}

bool DffWriter::WriteDummyDff(const std::string& filename) {
    const uint32_t rwVer = 0x1803FFFF; // GTA San Andreas

    // 1. Clump Struct (0x0001): numAtomics=0, numLights=0, numCameras=0 (12 байт)
    std::vector<uint8_t> clumpStruct;
    PushU32(clumpStruct, 0);
    PushU32(clumpStruct, 0);
    PushU32(clumpStruct, 0);

    // 2. FrameList Struct (0x0001): frameCount=1 + 1 RwFrame (56 байт) = 60 байт
    std::vector<uint8_t> frameListStruct;
    PushU32(frameListStruct, 1); // frameCount = 1
    // Единичная матрица 3x3 (Right, Up, At) + Pos (0, 0, 0)
    PushFloat(frameListStruct, 1.0f); PushFloat(frameListStruct, 0.0f); PushFloat(frameListStruct, 0.0f);
    PushFloat(frameListStruct, 0.0f); PushFloat(frameListStruct, 1.0f); PushFloat(frameListStruct, 0.0f);
    PushFloat(frameListStruct, 0.0f); PushFloat(frameListStruct, 0.0f); PushFloat(frameListStruct, 1.0f);
    PushFloat(frameListStruct, 0.0f); PushFloat(frameListStruct, 0.0f); PushFloat(frameListStruct, 0.0f);
    PushU32(frameListStruct, 0xFFFFFFFF); // parentFrame = -1
    PushU32(frameListStruct, 0);          // creationFlags = 0

    // Frame Extension (0x0003): пустой (0 байт)
    std::vector<uint8_t> frameListBody;
    WriteRwHeader(frameListBody, 0x0001, static_cast<uint32_t>(frameListStruct.size()), rwVer);
    frameListBody.insert(frameListBody.end(), frameListStruct.begin(), frameListStruct.end());
    WriteRwHeader(frameListBody, 0x0003, 0, rwVer);

    // 3. GeometryList (0x001A): Struct (numGeometries=0)
    std::vector<uint8_t> geomListStruct;
    PushU32(geomListStruct, 0);
    std::vector<uint8_t> geomListBody;
    WriteRwHeader(geomListBody, 0x0001, static_cast<uint32_t>(geomListStruct.size()), rwVer);
    geomListBody.insert(geomListBody.end(), geomListStruct.begin(), geomListStruct.end());

    // 4. Собираем корневой Clump (0x0010)
    std::vector<uint8_t> clumpBody;
    // Clump Struct
    WriteRwHeader(clumpBody, 0x0001, static_cast<uint32_t>(clumpStruct.size()), rwVer);
    clumpBody.insert(clumpBody.end(), clumpStruct.begin(), clumpStruct.end());
    // FrameList (0x000E)
    WriteRwHeader(clumpBody, 0x000E, static_cast<uint32_t>(frameListBody.size()), rwVer);
    clumpBody.insert(clumpBody.end(), frameListBody.begin(), frameListBody.end());
    // GeometryList (0x001A)
    WriteRwHeader(clumpBody, 0x001A, static_cast<uint32_t>(geomListBody.size()), rwVer);
    clumpBody.insert(clumpBody.end(), geomListBody.begin(), geomListBody.end());
    // Clump Extension (0x0003)
    WriteRwHeader(clumpBody, 0x0003, 0, rwVer);

    std::vector<uint8_t> fileBuf;
    WriteRwHeader(fileBuf, 0x0010, static_cast<uint32_t>(clumpBody.size()), rwVer);
    fileBuf.insert(fileBuf.end(), clumpBody.begin(), clumpBody.end());

    FILE* f = fopen(filename.c_str(), "wb");
    if (!f) return false;
    fwrite(fileBuf.data(), 1, fileBuf.size(), f);
    fclose(f);
    return true;
}