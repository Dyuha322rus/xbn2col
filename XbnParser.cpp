#define _CRT_SECURE_NO_WARNINGS
#include "XbnParser.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
#include <set>

static inline uint8_t ReadU8(const uint8_t* buf, size_t off) {
    return buf[off];
}

static inline uint16_t ReadU16BE(const uint8_t* buf, size_t off) {
    return (uint16_t(buf[off]) << 8) | uint16_t(buf[off + 1]);
}

static inline int16_t ReadS16BE(const uint8_t* buf, size_t off) {
    return static_cast<int16_t>(ReadU16BE(buf, off));
}

static inline uint32_t ReadU32BE(const uint8_t* buf, size_t off) {
    return (uint32_t(buf[off]) << 24) |
        (uint32_t(buf[off + 1]) << 16) |
        (uint32_t(buf[off + 2]) << 8) |
        uint32_t(buf[off + 3]);
}

static inline float ReadFloatBE(const uint8_t* buf, size_t off) {
    uint32_t raw = ReadU32BE(buf, off);
    float res;
    std::memcpy(&res, &raw, 4);
    return res;
}

static inline size_t ResolvePtr(uint32_t ptr, size_t baseOffset = 0x10) {
    if ((ptr & 0xF0000000) == 0x50000000) {
        return baseOffset + (ptr & 0x0FFFFFFF);
    }
    return 0;
}

static void AddRageBoxAsTriangles(XbnChunk& chunk, uint16_t i0, uint16_t i1, uint16_t i2, uint16_t i3, uint8_t matId) {
    const XbnVertex& p0 = chunk.vertices.at(i0);
    const XbnVertex& p1 = chunk.vertices.at(i1);
    const XbnVertex& p2 = chunk.vertices.at(i2);
    const XbnVertex& p3 = chunk.vertices.at(i3);

    float cx = (p0.x + p1.x + p2.x + p3.x) * 0.25f;
    float cy = (p0.y + p1.y + p2.y + p3.y) * 0.25f;
    float cz = (p0.z + p1.z + p2.z + p3.z) * 0.25f;

    XbnVertex h1 = { (p1.x + p2.x - p0.x - p3.x) * 0.25f, (p1.y + p2.y - p0.y - p3.y) * 0.25f, (p1.z + p2.z - p0.z - p3.z) * 0.25f };
    XbnVertex h2 = { (p2.x + p3.x - p0.x - p1.x) * 0.25f, (p2.y + p3.y - p0.y - p1.y) * 0.25f, (p2.z + p3.z - p0.z - p1.z) * 0.25f };
    XbnVertex h3 = { (p1.x + p3.x - p0.x - p2.x) * 0.25f, (p1.y + p3.y - p0.y - p2.y) * 0.25f, (p1.z + p3.z - p0.z - p2.z) * 0.25f };

    float crossX = h1.y * h2.z - h1.z * h2.y;
    float crossY = h1.z * h2.x - h1.x * h2.z;
    float crossZ = h1.x * h2.y - h1.y * h2.x;
    float det = crossX * h3.x + crossY * h3.y + crossZ * h3.z;

    if (std::fabs(det) < 0.001f) {
        std::vector<XbnVertex> pts;
        pts.push_back(p0);
        pts.push_back(p1);
        pts.push_back(p2);
        pts.push_back(p3);

        XbnVertex u = { p0.x - cx, p0.y - cy, p0.z - cz };
        XbnVertex e1 = { p1.x - p0.x, p1.y - p0.y, p1.z - p0.z };
        XbnVertex e2 = { p2.x - p0.x, p2.y - p0.y, p2.z - p0.z };
        float nx = e1.y * e2.z - e1.z * e2.y;
        float ny = e1.z * e2.x - e1.x * e2.z;
        float nz = e1.x * e2.y - e1.y * e2.x;
        XbnVertex v = { ny * u.z - nz * u.y, nz * u.x - nx * u.z, nx * u.y - ny * u.x };

        std::sort(pts.begin(), pts.end(), [&](const XbnVertex& a, const XbnVertex& b) {
            float ax = a.x - cx, ay = a.y - cy, az = a.z - cz;
            float bx = b.x - cx, by = b.y - cy, bz = b.z - cz;
            float angA = std::atan2(ax * v.x + ay * v.y + az * v.z, ax * u.x + ay * u.y + az * u.z);
            float angB = std::atan2(bx * v.x + by * v.y + bz * v.z, bx * u.x + by * u.y + bz * u.z);
            return angA < angB;
            });

        auto lenSq = [](const XbnVertex& v) { return v.x * v.x + v.y * v.y + v.z * v.z; };
        if (lenSq(h1) > 45.0f * 45.0f || lenSq(h2) > 45.0f * 45.0f || lenSq(h3) > 45.0f * 45.0f) {
            return; // Отбрасываем фантомные гигантские боксы (> 90 м)
        }

        uint16_t base = static_cast<uint16_t>(chunk.vertices.size());
        chunk.vertices.push_back(pts.at(0));
        chunk.vertices.push_back(pts.at(1));
        chunk.vertices.push_back(pts.at(2));
        chunk.vertices.push_back(pts.at(3));

        chunk.triangles.push_back({ uint16_t(base + 0), uint16_t(base + 1), uint16_t(base + 2), matId });
        chunk.triangles.push_back({ uint16_t(base + 0), uint16_t(base + 2), uint16_t(base + 3), matId });
        chunk.triangles.push_back({ uint16_t(base + 0), uint16_t(base + 2), uint16_t(base + 1), matId });
        chunk.triangles.push_back({ uint16_t(base + 0), uint16_t(base + 3), uint16_t(base + 2), matId });
        return;
    }

    if (det < 0.0f) {
        std::swap(h1, h2);
    }

    uint16_t base = static_cast<uint16_t>(chunk.vertices.size());
    for (int sz = -1; sz <= 1; sz += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            for (int sx = -1; sx <= 1; sx += 2) {
                XbnVertex v;
                v.x = cx + sx * h1.x + sy * h2.x + sz * h3.x;
                v.y = cy + sx * h1.y + sy * h2.y + sz * h3.y;
                v.z = cz + sx * h1.z + sy * h2.z + sz * h3.z;
                chunk.vertices.push_back(v);
            }
        }
    }

    const std::vector<uint16_t> boxFaces = {
        0,2,3, 0,3,1,
        4,5,7, 4,7,6,
        0,1,5, 0,5,4,
        2,6,7, 2,7,3,
        0,4,6, 0,6,2,
        1,3,7, 1,7,5
    };

    for (size_t f = 0; f < 36; f += 3) {
        uint16_t a = base + boxFaces.at(f + 0);
        uint16_t b = base + boxFaces.at(f + 1);
        uint16_t c = base + boxFaces.at(f + 2);
        XbnTriangle t = { a, b, c, matId };
        chunk.triangles.push_back(t);
    }
}

static void AddCapsuleAsTriangles(XbnChunk& chunk, uint16_t i0, uint16_t i1, float radius, uint8_t matId) {
    const XbnVertex& a = chunk.vertices.at(i0);
    const XbnVertex& b = chunk.vertices.at(i1);

    float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 1e-4f) { dx = 0; dy = 0; dz = 1; }
    else { dx /= len; dy /= len; dz /= len; }

    if (len > 85.0f || radius > 15.0f) {
        return; // Отбрасываем фантомные гигантские капсулы
    }

    float ux = (std::fabs(dz) < 0.9f) ? -dy : 0.0f;
    float uy = (std::fabs(dz) < 0.9f) ? dx : -dz;
    float uz = (std::fabs(dz) < 0.9f) ? 0.0f : dy;
    float uLen = std::sqrt(ux * ux + uy * uy + uz * uz);
    ux = (ux / uLen) * radius; uy = (uy / uLen) * radius; uz = (uz / uLen) * radius;

    float vx = (dy * uz - dz * uy);
    float vy = (dz * ux - dx * uz);
    float vz = (dx * uy - dy * ux);

    uint16_t base = static_cast<uint16_t>(chunk.vertices.size());
    const std::vector<float> dirs = { 1.0f, 0.0f,  0.0f, 1.0f,  -1.0f, 0.0f,  0.0f, -1.0f };
    for (int end = 0; end < 2; ++end) {
        const XbnVertex& p = (end == 0) ? a : b;
        for (size_t k = 0; k < 4; ++k) {
            float cu = dirs.at(k * 2 + 0);
            float cv = dirs.at(k * 2 + 1);
            XbnVertex v;
            v.x = p.x + cu * ux + cv * vx;
            v.y = p.y + cu * uy + cv * vy;
            v.z = p.z + cu * uz + cv * vz;
            chunk.vertices.push_back(v);
        }
    }

    for (uint16_t k = 0; k < 4; ++k) {
        uint16_t next = (k + 1) % 4;
        XbnTriangle t1 = { uint16_t(base + k), uint16_t(base + 4 + next), uint16_t(base + next), matId };
        XbnTriangle t2 = { uint16_t(base + k), uint16_t(base + 4 + k), uint16_t(base + 4 + next), matId };
        chunk.triangles.push_back(t1);
        chunk.triangles.push_back(t2);
    }
}

static void CompactChunkVertices(XbnChunk& chunk) {
    std::vector<int32_t> remap(chunk.vertices.size(), -1);
    std::vector<XbnVertex> newVerts;
    newVerts.reserve(chunk.vertices.size());

    auto mapVert = [&](uint16_t& vIdx) {
        if (remap.at(vIdx) == -1) {
            remap.at(vIdx) = static_cast<int32_t>(newVerts.size());
            newVerts.push_back(chunk.vertices.at(vIdx));
        }
        vIdx = static_cast<uint16_t>(remap.at(vIdx));
        };

    for (auto& t : chunk.triangles) {
        mapVert(t.v1);
        mapVert(t.v2);
        mapVert(t.v3);
    }
    chunk.vertices = std::move(newVerts);
}

bool XbnParser::Parse(const std::string& filename, XbnCollisionData& outData) {
    FILE* f = fopen(filename.c_str(), "rb");
    if (!f) return false;

    fseek(f, 0, SEEK_END);
    size_t fileSize = ftell(f);
    fseek(f, 0, SEEK_SET);

    std::vector<uint8_t> data(fileSize);
    if (fread(data.data(), 1, fileSize, f) != fileSize) {
        fclose(f);
        return false;
    }
    fclose(f);

    if (fileSize < 0x100 || memcmp(data.data(), "RSC7", 4) != 0) {
        printf("[ERROR] Invalid RSC7 header!\n");
        return false;
    }

    const size_t baseOffset = 0x10;
    const size_t rootOff = 0x10;

    uint8_t rootType = ReadU8(data.data(), rootOff + 0x08);
    outData.boundingRadius = ReadFloatBE(data.data(), rootOff + 0x0C);

    std::vector<size_t> childOffsets;
    size_t transformsArrayOff = 0;
    bool isComposite = (rootType == 10);

    if (isComposite) {
        uint32_t childrenPtr = ReadU32BE(data.data(), rootOff + 0x60);
        uint32_t transformsPtr = ReadU32BE(data.data(), rootOff + 0x64);
        uint16_t childrenCount = ReadU16BE(data.data(), rootOff + 0x78);

        size_t childrenArrayOff = ResolvePtr(childrenPtr, baseOffset);
        transformsArrayOff = ResolvePtr(transformsPtr, baseOffset);

        if (childrenArrayOff == 0 || childrenArrayOff + childrenCount * 4 > fileSize) {
            return false;
        }
        for (uint16_t c = 0; c < childrenCount; ++c) {
            uint32_t childPtr = ReadU32BE(data.data(), childrenArrayOff + c * 4);
            childOffsets.push_back(ResolvePtr(childPtr, baseOffset));
        }
    }
    else if (rootType == 4 || rootType == 8) {
        childOffsets.push_back(rootOff);
    }
    else {
        printf("[ERROR] Unsupported root bound type: %u\n", rootType);
        return false;
    }

    for (uint16_t c = 0; c < static_cast<uint16_t>(childOffsets.size()); ++c) {
        size_t childOff = childOffsets.at(c);
        if (childOff == 0 || childOff + 0xCC > fileSize) continue;

        uint8_t childType = ReadU8(data.data(), childOff + 0x08);
        if (childType != 4 && childType != 8) continue;

        std::vector<float> mat(16, 0.0f);
        bool hasTransform = false;
        if (isComposite && transformsArrayOff != 0 && transformsArrayOff + (c + 1) * 64 <= fileSize) {
            size_t tOff = transformsArrayOff + c * 64;
            for (size_t k = 0; k < 16; ++k) {
                mat.at(k) = ReadFloatBE(data.data(), tOff + k * 4);
            }
            if (std::fabs(mat.at(0) - 1.0f) > 1e-4f || std::fabs(mat.at(5) - 1.0f) > 1e-4f ||
                std::fabs(mat.at(10) - 1.0f) > 1e-4f || std::fabs(mat.at(12)) > 1e-4f ||
                std::fabs(mat.at(13)) > 1e-4f || std::fabs(mat.at(14)) > 1e-4f) {
                hasTransform = true;
            }
        }

        uint32_t polygonsPtr = ReadU32BE(data.data(), childOff + 0x6C);

        float qX = ReadFloatBE(data.data(), childOff + 0x70);
        float qY = ReadFloatBE(data.data(), childOff + 0x74);
        float qZ = ReadFloatBE(data.data(), childOff + 0x78);
        float offX = ReadFloatBE(data.data(), childOff + 0x80);
        float offY = ReadFloatBE(data.data(), childOff + 0x84);
        float offZ = ReadFloatBE(data.data(), childOff + 0x88);
        uint32_t verticesPtr = ReadU32BE(data.data(), childOff + 0x90);
        uint32_t polygonsCount = ReadU32BE(data.data(), childOff + 0x9C);
        uint32_t verticesCount = ReadU32BE(data.data(), childOff + 0xA0);
        uint32_t matTablePtr = ReadU32BE(data.data(), childOff + 0xB0);
        uint32_t polyMatsPtr = ReadU32BE(data.data(), childOff + 0xC4);
        uint8_t matTableCount = ReadU8(data.data(), childOff + 0xC8);
        size_t vertsOff = ResolvePtr(verticesPtr, baseOffset);
        size_t polysOff = ResolvePtr(polygonsPtr, baseOffset);
        size_t matTableOff = ResolvePtr(matTablePtr, baseOffset);
        size_t polyMatsOff = ResolvePtr(polyMatsPtr, baseOffset);
        uint32_t bvhPtr = ReadU32BE(data.data(), childOff + 0xD0);
        size_t bvhOff = ResolvePtr(bvhPtr, baseOffset);

        size_t nearestEnd = fileSize;
        std::vector<size_t> candidates = { vertsOff, polyMatsOff, matTableOff, bvhOff };
        for (size_t ptrOff : candidates) {
            if (ptrOff > polysOff && ptrOff < nearestEnd) {
                nearestEnd = ptrOff;
            }
        }

        if (nearestEnd > polysOff && nearestEnd < fileSize) {
            uint32_t realPolyCount = static_cast<uint32_t>((nearestEnd - polysOff) / 16);
            if (realPolyCount > polygonsCount && realPolyCount < 50000) {
                polygonsCount = realPolyCount;
            }
        }

        printf("  [Bound %u] Type=%u | Polys=%u | Verts=%u\n",
            c, childType, polygonsCount, verticesCount);

        if (vertsOff == 0 || polysOff == 0 ||
            vertsOff + verticesCount * 6 > fileSize ||
            polysOff + polygonsCount * 16 > fileSize) {
            continue;
        }
        size_t maxPossibleVerts = (polysOff > vertsOff)
            ? (polysOff - vertsOff) / 6
            : (fileSize - vertsOff) / 6;
        uint32_t totalVertsToRead = verticesCount;
        auto checkIdx = [&](uint16_t raw) {
            uint32_t idx = raw & 0x7FFF;
            if (idx < maxPossibleVerts && idx + 1 > totalVertsToRead) {
                totalVertsToRead = idx + 1;
            }
            };
        for (uint32_t p = 0; p < polygonsCount; ++p) {
            size_t pPos = polysOff + p * 16;
            checkIdx(ReadU16BE(data.data(), pPos + 0));
            checkIdx(ReadU16BE(data.data(), pPos + 4));
            checkIdx(ReadU16BE(data.data(), pPos + 6));
            checkIdx(ReadU16BE(data.data(), pPos + 8));
            checkIdx(ReadU16BE(data.data(), pPos + 10));
        }
        if (vertsOff + totalVertsToRead * 6 > fileSize) {
            totalVertsToRead = static_cast<uint32_t>((fileSize - vertsOff) / 6);
        }
        XbnChunk chunk;
        chunk.nameSuffix = "_" + std::to_string(c);
        float minX = 1e9f, minY = 1e9f, minZ = 1e9f;
        float maxX = -1e9f, maxY = -1e9f, maxZ = -1e9f;
        for (uint32_t v = 0; v < totalVertsToRead; ++v) {
            size_t vPos = vertsOff + v * 6;
            int16_t vx = ReadS16BE(data.data(), vPos + 0);
            int16_t vy = ReadS16BE(data.data(), vPos + 2);
            int16_t vz = ReadS16BE(data.data(), vPos + 4);
            float lx = vx * qX + offX;
            float ly = vy * qY + offY;
            float lz = vz * qZ + offZ;
            XbnVertex vert;
            if (hasTransform) {
                vert.x = lx * mat.at(0) + ly * mat.at(4) + lz * mat.at(8) + mat.at(12);
                vert.y = lx * mat.at(1) + ly * mat.at(5) + lz * mat.at(9) + mat.at(13);
                vert.z = lx * mat.at(2) + ly * mat.at(6) + lz * mat.at(10) + mat.at(14);
            }
            else {
                vert.x = lx;
                vert.y = ly;
                vert.z = lz;
            }
            minX = std::min(minX, vert.x); minY = std::min(minY, vert.y); minZ = std::min(minZ, vert.z);
            maxX = std::max(maxX, vert.x); maxY = std::max(maxY, vert.y); maxZ = std::max(maxZ, vert.z);
            chunk.vertices.push_back(vert);
        }
        chunk.centerX = (minX + maxX) * 0.5f;
        chunk.centerY = (minY + maxY) * 0.5f;
        chunk.centerZ = (minZ + maxZ) * 0.5f;
        for (auto& v : chunk.vertices) {
            v.x -= chunk.centerX;
            v.y -= chunk.centerY;
            v.z -= chunk.centerZ;
        }
        uint32_t cntTri = 0, cntBox = 0, cntCap = 0;
        std::set<uint8_t> foundGta5Mats;
        for (uint32_t p = 0; p < polygonsCount; ++p) {
            size_t pPos = polysOff + p * 16;
            uint32_t w0 = ReadU32BE(data.data(), pPos + 0);
            uint16_t u0 = ReadU16BE(data.data(), pPos + 0);
            uint16_t u2 = ReadU16BE(data.data(), pPos + 4);
            uint16_t u3 = ReadU16BE(data.data(), pPos + 6);
            uint16_t u4 = ReadU16BE(data.data(), pPos + 8);
            uint16_t u5 = ReadU16BE(data.data(), pPos + 10);
            uint32_t tail32 = ReadU32BE(data.data(), pPos + 12);
            uint8_t gta5MatId = 0;
            if (polyMatsOff != 0 && polyMatsOff + p < fileSize && matTableOff != 0) {
                uint8_t rawMatIdx = ReadU8(data.data(), polyMatsOff + p);
                if (rawMatIdx < matTableCount && matTableOff + size_t(rawMatIdx) * 8 + 8 <= fileSize) {
                    gta5MatId = ReadU8(data.data(), matTableOff + size_t(rawMatIdx) * 8 + 7);
                }
            }
            foundGta5Mats.insert(gta5MatId);
            // Capsule
            if (u5 == 0xFFFF && tail32 == 0xFFFFFFFF) {
                uint16_t i0 = u0 & 0x7FFF;
                uint16_t i1 = u4 & 0x7FFF;
                float rad = ReadFloatBE(data.data(), pPos + 4);
                if (i0 < totalVertsToRead && i1 < totalVertsToRead && rad > 0.005f && rad < 50.0f) {
                    AddCapsuleAsTriangles(chunk, i0, i1, rad, gta5MatId);
                    cntCap++;
                }
                continue;
            }
            // Box
            if ((tail32 == 0xFFFFFFFF && u5 != 0xFFFF) || ((w0 & 0xFF00FFFF) == 0x00000003)) {
                uint16_t i0 = u2 & 0x7FFF, i1 = u3 & 0x7FFF, i2 = u4 & 0x7FFF, i3 = u5 & 0x7FFF;
                if (i0 < totalVertsToRead && i1 < totalVertsToRead && i2 < totalVertsToRead && i3 < totalVertsToRead) {
                    AddRageBoxAsTriangles(chunk, i0, i1, i2, i3, gta5MatId);
                    cntBox++;
                }
                continue;
            }
            // Обычный треугольник
            if ((w0 & 0xFFFF0000) != 0) {
                float area = std::fabs(ReadFloatBE(data.data(), pPos + 0));
                if (area > 0.0001f && area < 50000.0f) {
                    uint16_t v1 = u2 & 0x7FFF;
                    uint16_t v2 = u3 & 0x7FFF;
                    uint16_t v3 = u4 & 0x7FFF;
                    if (v1 < totalVertsToRead && v2 < totalVertsToRead && v3 < totalVertsToRead &&
                        v1 != v2 && v2 != v3 && v1 != v3) {
                        const auto& pA = chunk.vertices.at(v1);
                        const auto& pB = chunk.vertices.at(v2);
                        const auto& pC = chunk.vertices.at(v3);

                        float abx = pB.x - pA.x, aby = pB.y - pA.y, abz = pB.z - pA.z;
                        float acx = pC.x - pA.x, acy = pC.y - pA.y, acz = pC.z - pA.z;
                        float cx = aby * acz - abz * acy;
                        float cy = abz * acx - abx * acz;
                        float cz = abx * acy - aby * acx;
                        float doubleArea = std::sqrt(cx * cx + cy * cy + cz * cz);

                        float maxDistSq = std::max({
                            abx * abx + aby * aby + abz * abz,
                            acx * acx + acy * acy + acz * acz,
                            (pC.x - pB.x) * (pC.x - pB.x) + (pC.y - pB.y) * (pC.y - pB.y) + (pC.z - pB.z) * (pC.z - pB.z)
                            });

                        if (doubleArea > 0.002f && maxDistSq < 85.0f * 85.0f) {
                            XbnTriangle tri = { v1, v2, v3, gta5MatId };
                            chunk.triangles.push_back(tri);
                            cntTri++;
                        }
                        continue;
                    }
                }
            }
        }
        CompactChunkVertices(chunk);
        printf("  [Child %u] MatsCount=%u | Verts: %zu | Tris: %u, Boxes: %u, Capsules: %u | GTA5 Mats:",
            c, matTableCount, chunk.vertices.size(), cntTri, cntBox, cntCap);
        for (uint8_t m : foundGta5Mats) printf(" %u", m);
        printf("\n");
        if (!chunk.triangles.empty() && chunk.vertices.size() >= 3) {
            outData.chunks.push_back(std::move(chunk));
        }
    }
    return !outData.chunks.empty();
}
