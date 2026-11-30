#pragma once
#include <string>

class DffWriter {
public:
    // Создаёт минимальный валидный RenderWare .dff (GTA SA 0x1803FFFF) без геометрии
    static bool WriteDummyDff(const std::string& filename);
};