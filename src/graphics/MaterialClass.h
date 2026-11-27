#pragma once

#include <string>

namespace vlt {

// Loai vat lieu procedural gan cho tung draw call (mot node GLB = mot lop).
// Gia tri duoc gui thang xuong shader qua uniform uMaterialClass, khong doi
// vertex layout va khong can sinh lai GLB.
enum class MaterialClass : int {
    Generic = 0,
    Stone = 1,
    StoneRubble = 2,
    RedWall = 3,
    RoofTile = 4,
    Ceramic = 5,
    Wood = 6,
    Water = 7,
};

// Anh xa theo ten node cua builder: H01 da xep lop, bo ke da hoc, tuong voi
// do H05, ngói H06, gom bo noc H07, go H02/H03/H04. Ten la khong doi trong
// tools/build_hoian_model.cpp nen day la noi duy nhat can sua khi them node.
inline MaterialClass materialClassForNode(const std::string& nodeName) {
    if (nodeName == "H01_Masonry") {
        return MaterialClass::Stone;
    }
    if (nodeName == "ENV_Quays") {
        return MaterialClass::StoneRubble;
    }
    if (nodeName == "H05_Portals") {
        return MaterialClass::RedWall;
    }
    if (nodeName == "H06_RoofTiles") {
        return MaterialClass::RoofTile;
    }
    if (nodeName == "H07_Ceramics") {
        return MaterialClass::Ceramic;
    }
    if (nodeName == "H02_Deck" || nodeName == "H03_Timber" ||
        nodeName == "H04_Rails") {
        return MaterialClass::Wood;
    }
    if (nodeName == "ENV_Water") {
        return MaterialClass::Water;
    }
    return MaterialClass::Generic;
}

inline const char* materialClassName(MaterialClass materialClass) {
    switch (materialClass) {
        case MaterialClass::Stone: return "Stone";
        case MaterialClass::StoneRubble: return "StoneRubble";
        case MaterialClass::RedWall: return "RedWall";
        case MaterialClass::RoofTile: return "RoofTile";
        case MaterialClass::Ceramic: return "Ceramic";
        case MaterialClass::Wood: return "Wood";
        case MaterialClass::Water: return "Water";
        case MaterialClass::Generic: break;
    }
    return "Generic";
}

}  // namespace vlt
