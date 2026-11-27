#include <iostream>
#include <string>

#include "graphics/MaterialClass.h"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& label) {
    ++g_checks;
    if (condition) {
        std::cout << "[PASS] " << label << '\n';
        return;
    }
    ++g_failures;
    std::cout << "[FAIL] " << label << '\n';
}

}  // namespace

int main() {
    using vlt::MaterialClass;

    check(vlt::materialClassForNode("H01_Masonry") == MaterialClass::Stone,
          "H01 stone base uses the layered stone class");
    check(vlt::materialClassForNode("ENV_Quays") ==
              MaterialClass::StoneRubble,
          "quay walls use the rubble class");
    check(vlt::materialClassForNode("H05_Portals") == MaterialClass::RedWall,
          "red plaster wall uses the red wall class");
    check(vlt::materialClassForNode("H06_RoofTiles") == MaterialClass::RoofTile,
          "roof tiles use the slope-aligned tile class");
    check(vlt::materialClassForNode("H07_Ceramics") == MaterialClass::Ceramic,
          "ridge ceramics do not reuse the roof tile class");
    check(vlt::materialClassForNode("H03_Timber") == MaterialClass::Wood,
          "timber uses the wood class");
    check(vlt::materialClassForNode("H04_Rails") == MaterialClass::Wood,
          "rails use the wood class");
    check(vlt::materialClassForNode("ENV_Water") == MaterialClass::Water,
          "water keeps its own class for phase 4");
    check(vlt::materialClassForNode("ENV_Foliage") == MaterialClass::Generic,
          "unknown nodes fall back to the generic class");

    // Shader compares uMaterialClass against these integers.
    check(static_cast<int>(MaterialClass::Generic) == 0, "Generic is 0");
    check(static_cast<int>(MaterialClass::Stone) == 1, "Stone is 1");
    check(static_cast<int>(MaterialClass::StoneRubble) == 2,
          "StoneRubble is 2");
    check(static_cast<int>(MaterialClass::RedWall) == 3, "RedWall is 3");
    check(static_cast<int>(MaterialClass::RoofTile) == 4, "RoofTile is 4");
    check(static_cast<int>(MaterialClass::Ceramic) == 5, "Ceramic is 5");
    check(static_cast<int>(MaterialClass::Wood) == 6, "Wood is 6");
    check(static_cast<int>(MaterialClass::Water) == 7, "Water is 7");

    std::cout << g_checks - g_failures << "/" << g_checks
              << " checks passed\n";
    return g_failures == 0 ? 0 : 1;
}
