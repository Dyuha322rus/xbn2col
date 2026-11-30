#pragma once
#include "XbnParser.h"
#include <string>

class Col3Writer {
public:
    static bool Write(const std::string& filename, const XbnCollisionData& data, const std::string& baseModelName);
};