#include "graphics/WireframeEdges.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <unordered_map>
#include <utility>

namespace vlt {
namespace {

// Diem da luong tu hoa: gop cac dinh trung toa do nhung khac index (do normal
// hoac mau khac nhau nen bi tach khi import GLB).
struct GridPoint {
    std::int64_t x = 0;
    std::int64_t y = 0;
    std::int64_t z = 0;

    bool operator==(const GridPoint& other) const {
        return x == other.x && y == other.y && z == other.z;
    }

    bool operator<(const GridPoint& other) const {
        if (x != other.x) {
            return x < other.x;
        }
        if (y != other.y) {
            return y < other.y;
        }
        return z < other.z;
    }
};

// Khoa canh vo huong: hai dau da sap xep nen A-B va B-A trung nhau.
struct EdgeKey {
    GridPoint a;
    GridPoint b;

    bool operator==(const EdgeKey& other) const {
        return a == other.a && b == other.b;
    }
};

struct EdgeKeyHash {
    std::size_t operator()(const EdgeKey& key) const {
        std::size_t seed = std::hash<std::int64_t>{}(key.a.x);
        const auto mix = [&seed](std::int64_t value) {
            seed ^= std::hash<std::int64_t>{}(value) + 0x9e3779b97f4a7c15ULL +
                    (seed << 6) + (seed >> 2);
        };
        mix(key.a.y);
        mix(key.a.z);
        mix(key.b.x);
        mix(key.b.y);
        mix(key.b.z);
        return seed;
    }
};

struct EdgeRecord {
    std::uint32_t firstIndex = 0;
    std::uint32_t secondIndex = 0;
    glm::vec3 firstNormal{0.0f};
    glm::vec3 secondNormal{0.0f};
    int faceCount = 0;
};

GridPoint quantize(const glm::vec3& position, float step) {
    return GridPoint{std::llround(position.x / step),
                     std::llround(position.y / step),
                     std::llround(position.z / step)};
}

EdgeKey makeEdgeKey(const glm::vec3& first, const glm::vec3& second,
                    float step) {
    GridPoint a = quantize(first, step);
    GridPoint b = quantize(second, step);
    if (b < a) {
        std::swap(a, b);
    }
    return EdgeKey{a, b};
}

}  // namespace

std::vector<std::uint32_t> buildWireframeEdgeIndices(
    const std::vector<float>& vertices,
    const std::vector<std::uint32_t>& indices,
    const WireframeEdgeOptions& options) {
    std::vector<std::uint32_t> edgeIndices;
    if (vertices.size() < 9 || indices.size() < 3) {
        return edgeIndices;
    }

    const std::size_t vertexCount = vertices.size() / 9;
    const float step = options.quantization > 0.0f ? options.quantization
                                                   : 1e-4f;
    const float creaseAngle = std::clamp(options.creaseAngleDegrees, 0.0f,
                                         180.0f);
    const float creaseCosine = std::cos(glm::radians(creaseAngle));

    std::unordered_map<EdgeKey, EdgeRecord, EdgeKeyHash> records;
    std::vector<EdgeKey> insertionOrder;
    records.reserve(indices.size());
    insertionOrder.reserve(indices.size());

    const auto positionAt = [&vertices](std::uint32_t index) {
        const std::size_t offset = static_cast<std::size_t>(index) * 9;
        return glm::vec3(vertices[offset], vertices[offset + 1],
                         vertices[offset + 2]);
    };

    const auto registerEdge = [&](std::uint32_t firstIndex,
                                  std::uint32_t secondIndex,
                                  const glm::vec3& firstPosition,
                                  const glm::vec3& secondPosition,
                                  const glm::vec3& faceNormal) {
        const EdgeKey key =
            makeEdgeKey(firstPosition, secondPosition, step);
        const auto inserted = records.try_emplace(key);
        EdgeRecord& record = inserted.first->second;
        if (inserted.second) {
            record.firstIndex = firstIndex;
            record.secondIndex = secondIndex;
            record.firstNormal = faceNormal;
            record.faceCount = 1;
            insertionOrder.push_back(key);
            return;
        }
        if (record.faceCount == 1) {
            record.secondNormal = faceNormal;
        }
        ++record.faceCount;
    };

    for (std::size_t offset = 0; offset + 2 < indices.size(); offset += 3) {
        const std::uint32_t i0 = indices[offset];
        const std::uint32_t i1 = indices[offset + 1];
        const std::uint32_t i2 = indices[offset + 2];
        if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount) {
            continue;
        }
        const glm::vec3 p0 = positionAt(i0);
        const glm::vec3 p1 = positionAt(i1);
        const glm::vec3 p2 = positionAt(i2);
        const glm::vec3 faceNormal = glm::cross(p1 - p0, p2 - p0);
        const float lengthSquared = glm::dot(faceNormal, faceNormal);
        if (!(lengthSquared > 1e-20f)) {
            // Tam giac suy bien (dien tich ~0): khong co phap tuyen dung.
            continue;
        }
        const glm::vec3 unitNormal = faceNormal / std::sqrt(lengthSquared);
        registerEdge(i0, i1, p0, p1, unitNormal);
        registerEdge(i1, i2, p1, p2, unitNormal);
        registerEdge(i2, i0, p2, p0, unitNormal);
    }

    edgeIndices.reserve(insertionOrder.size() * 2);
    for (const EdgeKey& key : insertionOrder) {
        const EdgeRecord& record = records.at(key);
        bool keep = true;
        if (record.faceCount == 2) {
            // Hai mat chung canh: goc giua phap tuyen <= nguong nghia la hai
            // tam giac gan dong phang, canh nay chi la duong cheo tam giac.
            const float alignment =
                glm::dot(record.firstNormal, record.secondNormal);
            keep = alignment < creaseCosine;
        }
        if (!keep) {
            continue;
        }
        edgeIndices.push_back(record.firstIndex);
        edgeIndices.push_back(record.secondIndex);
    }
    return edgeIndices;
}

std::vector<std::uint32_t> buildTriangleEdgeIndices(
    const std::vector<float>& vertices,
    const std::vector<std::uint32_t>& indices,
    float quantization) {
    std::vector<std::uint32_t> edgeIndices;
    if (vertices.size() < 9 || indices.size() < 3) {
        return edgeIndices;
    }

    const std::size_t vertexCount = vertices.size() / 9;
    const float step = quantization > 0.0f ? quantization : 1e-4f;

    // Khoa canh vo huong -> cap index dai dien. Khong luu phap tuyen vi che
    // do debug khong loc canh theo goc.
    struct DebugEdge {
        std::uint32_t firstIndex = 0;
        std::uint32_t secondIndex = 0;
    };
    std::unordered_map<EdgeKey, DebugEdge, EdgeKeyHash> uniqueEdges;
    std::vector<EdgeKey> insertionOrder;
    uniqueEdges.reserve(indices.size());
    insertionOrder.reserve(indices.size());

    const auto positionAt = [&vertices](std::uint32_t index) {
        const std::size_t offset = static_cast<std::size_t>(index) * 9;
        return glm::vec3(vertices[offset], vertices[offset + 1],
                         vertices[offset + 2]);
    };

    const auto registerEdge = [&](std::uint32_t firstIndex,
                                  std::uint32_t secondIndex,
                                  const glm::vec3& firstPosition,
                                  const glm::vec3& secondPosition) {
        const EdgeKey key =
            makeEdgeKey(firstPosition, secondPosition, step);
        const auto inserted = uniqueEdges.try_emplace(key);
        if (inserted.second) {
            inserted.first->second.firstIndex = firstIndex;
            inserted.first->second.secondIndex = secondIndex;
            insertionOrder.push_back(key);
        }
    };

    for (std::size_t offset = 0; offset + 2 < indices.size(); offset += 3) {
        const std::uint32_t i0 = indices[offset];
        const std::uint32_t i1 = indices[offset + 1];
        const std::uint32_t i2 = indices[offset + 2];
        if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount) {
            continue;
        }
        const glm::vec3 p0 = positionAt(i0);
        const glm::vec3 p1 = positionAt(i1);
        const glm::vec3 p2 = positionAt(i2);
        const glm::vec3 faceNormal = glm::cross(p1 - p0, p2 - p0);
        if (!(glm::dot(faceNormal, faceNormal) > 1e-20f)) {
            // Tam giac suy bien: bo qua giong ham loc canh hien co.
            continue;
        }
        registerEdge(i0, i1, p0, p1);
        registerEdge(i1, i2, p1, p2);
        registerEdge(i2, i0, p2, p0);
    }

    edgeIndices.reserve(insertionOrder.size() * 2);
    for (const EdgeKey& key : insertionOrder) {
        const DebugEdge& edge = uniqueEdges.at(key);
        edgeIndices.push_back(edge.firstIndex);
        edgeIndices.push_back(edge.secondIndex);
    }
    return edgeIndices;
}

glm::vec3 wireframeColorForNode(const std::string& nodeName) {
    // Mau tuyen tinh (truoc ACES + gamma cua applyColorTransform). Chon theo
    // nhom vat lieu de doc duoc cau truc mesh, khong gay choi.
    // Da chinh dam hon sau screenshot dau tien: mau nhat bi anh be mat sang
    // lam choa, kho phan biet. Van giu cam giac diu, khong neon.
    if (nodeName == "H01_Masonry") {
        return glm::vec3(0.12f, 0.30f, 0.65f);  // xanh lam da
    }
    if (nodeName == "H02_Deck") {
        return glm::vec3(0.55f, 0.34f, 0.08f);  // vang go san
    }
    if (nodeName == "H03_Timber") {
        return glm::vec3(0.35f, 0.17f, 0.05f);  // nau go dam
    }
    if (nodeName == "H04_Rails") {
        return glm::vec3(0.62f, 0.42f, 0.10f);  // vang go sang
    }
    if (nodeName == "H05_Portals") {
        return glm::vec3(0.62f, 0.12f, 0.08f);  // do gach/coral
    }
    if (nodeName == "H06_RoofTiles") {
        return glm::vec3(0.66f, 0.22f, 0.03f);  // cam dat
    }
    if (nodeName == "H07_Ceramics") {
        return glm::vec3(0.08f, 0.24f, 0.62f);  // xanh coban
    }
    if (nodeName == "H08_Shrine") {
        return glm::vec3(0.72f, 0.20f, 0.18f);  // do diu
    }
    if (nodeName == "H09_Plaque") {
        return glm::vec3(0.38f, 0.12f, 0.60f);  // tim trang tri
    }
    if (nodeName == "H10_DoorEyes") {
        return glm::vec3(0.66f, 0.52f, 0.06f);  // vang trang tri
    }
    if (nodeName == "ENV_Quays") {
        return glm::vec3(0.24f, 0.32f, 0.40f);  // xam xanh
    }
    if (nodeName == "ENV_OldTown") {
        return glm::vec3(0.55f, 0.44f, 0.20f);  // vang kem
    }
    if (nodeName == "ENV_Water") {
        return glm::vec3(0.02f, 0.40f, 0.34f);  // xanh ngoc
    }
    if (nodeName == "ENV_Foliage") {
        return glm::vec3(0.06f, 0.40f, 0.10f);  // xanh la
    }
    return glm::vec3(0.55f, 0.55f, 0.55f);
}

}  // namespace vlt
