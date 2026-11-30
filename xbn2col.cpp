#define _CRT_SECURE_NO_WARNINGS
#include "XbnParser.h"
#include "Col3Writer.h"
#include "DffWriter.h"
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <iomanip>

namespace fs = std::filesystem;

static std::string MakeSafeChunkModelName(const std::string& baseName, const std::string& chunkSuffix) {
    std::string fullSuffix = chunkSuffix + "_xbn";
    std::string trimmed = baseName;
    if (trimmed.size() + fullSuffix.size() > 21) {
        trimmed = trimmed.substr(0, 21 - fullSuffix.size());
    }
    return trimmed + fullSuffix;
}

int main(int argc, char* argv[]) {
    printf("=== XBN to COL3 + DFF + IDE + IPL Converter ===\n\n");

    fs::path inputPath = (argc >= 2) ? fs::path(argv[1]) : fs::current_path();
    int currentObjectId = 19000;

    if (argc >= 3) {
        currentObjectId = std::stoi(argv[2]);
    }
    else {
        printf("Enter starting Object ID for IDE/IPL (default 19000): ");
        std::string idInput;
        std::getline(std::cin, idInput);
        if (!idInput.empty()) {
            try {
                currentObjectId = std::stoi(idInput);
            }
            catch (...) {
                printf("[WARN] Invalid number, using default ID 19000.\n");
                currentObjectId = 19000;
            }
        }
    }

    float mapOffsetX = (argc >= 4) ? std::stof(argv[3]) : 0.0f;
    float mapOffsetY = (argc >= 5) ? std::stof(argv[4]) : 0.0f;
    float mapOffsetZ = (argc >= 6) ? std::stof(argv[5]) : 0.0f;

    printf("[INFO] Starting ID: %d\n\n", currentObjectId);

    std::vector<fs::path> xbnFiles;
    if (fs::is_regular_file(inputPath)) {
        xbnFiles.push_back(inputPath);
    }
    else if (fs::is_directory(inputPath)) {
        for (const auto& entry : fs::directory_iterator(inputPath)) {
            if (entry.is_regular_file() && entry.path().extension() == ".xbn") {
                xbnFiles.push_back(entry.path());
            }
        }
    }

    if (xbnFiles.empty()) {
        printf("[ERROR] No .xbn files found in: %s\n", inputPath.string().c_str());
        printf("Usage: xbn2col.exe <file_or_folder> [startID=19000] [offsetX=0] [offsetY=0] [offsetZ=0]\n");
        system("pause");
        return 1;
    }

    fs::path baseOutDir = fs::is_regular_file(inputPath) ? inputPath.parent_path() : inputPath;
    fs::path colOutDir = baseOutDir / "output_xbn" / "col";
    fs::path dffOutDir = baseOutDir / "output_xbn" / "dff";
    fs::create_directories(colOutDir);
    fs::create_directories(dffOutDir);

    std::string packName = fs::is_regular_file(inputPath)
        ? inputPath.stem().string() + "_xbn"
        : baseOutDir.filename().string() + "_xbn";

    fs::path idePath = baseOutDir / "output_xbn" / (packName + ".ide");
    fs::path iplPath = baseOutDir / "output_xbn" / (packName + ".ipl");

    std::ofstream ideFile(idePath);
    std::ofstream iplFile(iplPath);

    ideFile << "objs\n";
    iplFile << "inst\n";

    int totalConvertedFiles = 0;
    int totalChunksCreated = 0;
    int startIdSaved = currentObjectId;

    for (const auto& xbnPath : xbnFiles) {
        std::string stem = xbnPath.stem().string();
        printf("[FILE] Processing %s...\n", xbnPath.filename().string().c_str());

        XbnCollisionData colData;
        if (!XbnParser::Parse(xbnPath.string(), colData)) {
            printf("  [WARN] Failed or empty collision in %s, skipping.\n", xbnPath.filename().string().c_str());
            continue;
        }

        // 1. Сохраняем .col с припиской _xbn
        fs::path outColFile = colOutDir / (stem + "_xbn.col");
        if (!Col3Writer::Write(outColFile.string(), colData, stem)) {
            printf("  [ERROR] Could not write %s\n", outColFile.string().c_str());
            continue;
        }

        // 2. Для каждого BVH-чанка создаём пустой .dff и строки в .ide / .ipl
        for (const auto& chunk : colData.chunks) {
            std::string modelName = MakeSafeChunkModelName(stem, chunk.nameSuffix);
            fs::path outDffFile = dffOutDir / (modelName + ".dff");
            DffWriter::WriteDummyDff(outDffFile.string());

            // Запись в .ide: ID, ModelName, TxdName, DrawDistance, Flags
            ideFile << currentObjectId << ", " << modelName << ", generic, 300, 0\n";

            // Запись в .ipl: ID, ModelName, Interior, PosX, PosY, PosZ, RotX, RotY, RotZ, RotW, LOD
            iplFile << std::fixed << std::setprecision(4)
                << currentObjectId << ", " << modelName << ", 0, "
                << (chunk.centerX + mapOffsetX) << ", "
                << (chunk.centerY + mapOffsetY) << ", "
                << (chunk.centerZ + mapOffsetZ) << ", "
                << "0.0, 0.0, 0.0, 1.0, -1\n";

            currentObjectId++;
            totalChunksCreated++;
        }

        totalConvertedFiles++;
    }

    ideFile << "end\n";
    iplFile << "end\n";
    ideFile.close();
    iplFile.close();

    printf("\n=== Batch Conversion Complete! ===\n");
    printf("Processed XBN files: %d\n", totalConvertedFiles);
    if (totalChunksCreated > 0) {
        printf("Created COL/DFF objects: %d (IDs: %d .. %d)\n",
            totalChunksCreated, startIdSaved, currentObjectId - 1);
    }
    printf("Output folder: %s\n", (baseOutDir / "output_xbn").string().c_str());
    printf("IDE file:      %s\n", idePath.string().c_str());
    printf("IPL file:      %s\n", iplPath.string().c_str());

    printf("\nPress Enter to exit...");
    printf("\n");
    system("pause");
    return 0;
}