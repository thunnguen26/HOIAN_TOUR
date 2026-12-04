#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "graphics/WireframeEdges.h"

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

struct MeshData {
    std::vector<float> vertices;
    std::vector<std::uint32_t> indices;
};

std::uint32_t addVertex(MeshData& mesh, float x, float y, float z,
                        const glm::vec3& normal = glm::vec3(0.0f, 0.0f, 1.0f),
                        const glm::vec3& color = glm::vec3(0.7f, 0.5f, 0.3f)) {
    const std::uint32_t index =
        static_cast<std::uint32_t>(mesh.vertices.size() / 9);
    mesh.vertices.insert(mesh.vertices.end(),
                         {x, y, z, normal.x, normal.y, normal.z, color.x,
                          color.y, color.z});
    return index;
}

std::size_t edgeCount(const std::vector<std::uint32_t>& edgeIndices) {
    return edgeIndices.size() / 2;
}

// Kiem tra mot cap vi tri (da luong tu hoa) co mat trong ket qua hay khong.
bool hasEdgeBetween(const MeshData& mesh,
                    const std::vector<std::uint32_t>& edgeIndices,
                    const glm::vec3& first, const glm::vec3& second) {
    const auto positionOf = [&mesh](std::uint32_t index) {
        const std::size_t offset = static_cast<std::size_t>(index) * 9;
        return glm::vec3(mesh.vertices[offset], mesh.vertices[offset + 1],
                         mesh.vertices[offset + 2]);
    };
    const auto samePosition = [](const glm::vec3& a, const glm::vec3& b) {
        return glm::length(a - b) < 1e-3f;
    };
    for (std::size_t offset = 0; offset + 1 < edgeIndices.size();
         offset += 2) {
        const glm::vec3 a = positionOf(edgeIndices[offset]);
        const glm::vec3 b = positionOf(edgeIndices[offset + 1]);
        if ((samePosition(a, first) && samePosition(b, second)) ||
            (samePosition(a, second) && samePosition(b, first))) {
            return true;
        }
    }
    return false;
}

// Hai tam giac chung canh (0,0,0)-(0,1,0); dinh thu ba cua tam giac thu hai
// quay quanh truc Y mot goc "degrees" nen phap tuyen lech dung goc do.
MeshData makeCreasePatch(float degrees) {
    const float radians = glm::radians(degrees);
    MeshData mesh;
    const std::uint32_t v0 = addVertex(mesh, 0.0f, 0.0f, 0.0f);
    const std::uint32_t v1 = addVertex(mesh, 0.0f, 1.0f, 0.0f);
    const std::uint32_t v2 = addVertex(mesh, 1.0f, 0.0f, 0.0f);
    const std::uint32_t v3 = addVertex(mesh, std::cos(radians), 0.0f,
                                       -std::sin(radians));
    mesh.indices = {v0, v1, v2, v0, v1, v3};
    return mesh;
}

}  // namespace

int main() {
    using vlt::WireframeEdgeOptions;

    // 1. Quad phang tu hai tam giac: bo duong cheo, giu 4 canh bien.
    {
        MeshData mesh;
        addVertex(mesh, 0.0f, 0.0f, 0.0f);
        addVertex(mesh, 1.0f, 0.0f, 0.0f);
        addVertex(mesh, 1.0f, 1.0f, 0.0f);
        addVertex(mesh, 0.0f, 1.0f, 0.0f);
        mesh.indices = {0, 1, 2, 0, 2, 3};
        const auto edges = vlt::buildWireframeEdgeIndices(mesh.vertices,
                                                          mesh.indices);
        check(edgeCount(edges) == 4,
              "flat quad keeps exactly the four boundary edges");
        check(!hasEdgeBetween(mesh, edges, glm::vec3(0.0f, 0.0f, 0.0f),
                              glm::vec3(1.0f, 1.0f, 0.0f)),
              "flat quad drops the shared diagonal edge");
    }

    // 2. Dinh trung toa do nhung khac index/normal/color van duoc ghep cap.
    {
        MeshData mesh;
        const std::uint32_t v0 = addVertex(mesh, 0.0f, 0.0f, 0.0f,
                                           glm::vec3(0, 0, 1),
                                           glm::vec3(0.9f, 0.1f, 0.1f));
        const std::uint32_t v1 = addVertex(mesh, 1.0f, 0.0f, 0.0f);
        const std::uint32_t v2 = addVertex(mesh, 1.0f, 1.0f, 0.0f,
                                           glm::vec3(0, 0, 1),
                                           glm::vec3(0.1f, 0.9f, 0.1f));
        const std::uint32_t v3 = addVertex(mesh, 0.0f, 0.0f, 0.0f,
                                           glm::vec3(0, 1, 0),
                                           glm::vec3(0.1f, 0.1f, 0.9f));
        const std::uint32_t v4 = addVertex(mesh, 1.0f, 1.0f, 0.0f,
                                           glm::vec3(1, 0, 0),
                                           glm::vec3(0.9f, 0.9f, 0.1f));
        const std::uint32_t v5 = addVertex(mesh, 0.0f, 1.0f, 0.0f);
        mesh.indices = {v0, v1, v2, v3, v4, v5};
        const auto edges = vlt::buildWireframeEdgeIndices(mesh.vertices,
                                                          mesh.indices);
        check(edgeCount(edges) == 4,
              "split vertices with identical positions still form one quad");
        check(!hasEdgeBetween(mesh, edges, glm::vec3(0.0f, 0.0f, 0.0f),
                              glm::vec3(1.0f, 1.0f, 0.0f)),
              "split-vertex quad also drops the diagonal");
    }

    // 2b. Lech toa do duoi buoc luong tu hoa (1e-4) van la cung mot diem.
    {
        MeshData mesh;
        addVertex(mesh, 0.0f, 0.0f, 0.0f);
        addVertex(mesh, 1.0f, 0.0f, 0.0f);
        addVertex(mesh, 1.0f, 1.0f, 0.0f);
        addVertex(mesh, 0.00003f, 0.0f, 0.0f);
        addVertex(mesh, 1.0f, 1.0f, 0.0f);
        addVertex(mesh, 0.0f, 1.0f, 0.0f);
        mesh.indices = {0, 1, 2, 3, 4, 5};
        const auto edges = vlt::buildWireframeEdgeIndices(mesh.vertices,
                                                          mesh.indices);
        check(edgeCount(edges) == 4,
              "positions within the quantization step are treated as shared");
    }

    // 3. Goc gap: 90 va 30 do giu, 5 do bi loc voi nguong 13 do.
    {
        WireframeEdgeOptions options;
        options.creaseAngleDegrees = 13.0f;
        const MeshData patch90 = makeCreasePatch(90.0f);
        const auto edges90 = vlt::buildWireframeEdgeIndices(
            patch90.vertices, patch90.indices, options);
        check(edgeCount(edges90) == 5,
              "90-degree crease keeps the shared edge");
        check(hasEdgeBetween(patch90, edges90, glm::vec3(0.0f, 0.0f, 0.0f),
                             glm::vec3(0.0f, 1.0f, 0.0f)),
              "90-degree crease edge is present");

        const MeshData patch30 = makeCreasePatch(30.0f);
        const auto edges30 = vlt::buildWireframeEdgeIndices(
            patch30.vertices, patch30.indices, options);
        check(edgeCount(edges30) == 5,
              "30-degree crease above the threshold keeps the shared edge");

        const MeshData patch5 = makeCreasePatch(5.0f);
        const auto edges5 = vlt::buildWireframeEdgeIndices(
            patch5.vertices, patch5.indices, options);
        check(edgeCount(edges5) == 4,
              "5-degree crease below the threshold is filtered out");
        check(!hasEdgeBetween(patch5, edges5, glm::vec3(0.0f, 0.0f, 0.0f),
                              glm::vec3(0.0f, 1.0f, 0.0f)),
              "5-degree crease shared edge is absent");
    }

    // 4. Canh bien va canh non-manifold (3 tam giac chung canh) duoc giu.
    {
        MeshData mesh;
        const std::uint32_t v0 = addVertex(mesh, 0.0f, 0.0f, 0.0f);
        const std::uint32_t v1 = addVertex(mesh, 0.0f, 1.0f, 0.0f);
        const std::uint32_t v2 = addVertex(mesh, 1.0f, 0.0f, 0.0f);
        const std::uint32_t v3 = addVertex(mesh, -1.0f, 0.0f, 0.0f);
        const std::uint32_t v4 = addVertex(mesh, 0.0f, 0.0f, 1.0f);
        mesh.indices = {v0, v1, v2, v0, v1, v3, v0, v1, v4};
        const auto edges = vlt::buildWireframeEdgeIndices(mesh.vertices,
                                                          mesh.indices);
        check(edgeCount(edges) == 7,
              "non-manifold shared edge plus six boundary edges are kept");
        check(hasEdgeBetween(mesh, edges, glm::vec3(0.0f, 0.0f, 0.0f),
                             glm::vec3(0.0f, 1.0f, 0.0f)),
              "non-manifold edge is present in the output");
    }

    // 5. Tam giac suy bien va index loi duoc xu ly an toan.
    {
        MeshData degenerate;
        addVertex(degenerate, 0.0f, 0.0f, 0.0f);
        addVertex(degenerate, 0.0f, 0.0f, 0.0f);
        addVertex(degenerate, 1.0f, 0.0f, 0.0f);
        degenerate.indices = {0, 1, 2};
        const auto degenerateEdges = vlt::buildWireframeEdgeIndices(
            degenerate.vertices, degenerate.indices);
        check(degenerateEdges.empty(),
              "zero-area triangle produces no edges");

        MeshData invalid;
        addVertex(invalid, 0.0f, 0.0f, 0.0f);
        addVertex(invalid, 1.0f, 0.0f, 0.0f);
        addVertex(invalid, 1.0f, 1.0f, 0.0f);
        invalid.indices = {0, 1, 99};
        const auto invalidEdges = vlt::buildWireframeEdgeIndices(
            invalid.vertices, invalid.indices);
        check(invalidEdges.empty(),
              "out-of-range triangle index is skipped without crashing");

        MeshData mixed = invalid;
        mixed.indices = {0, 1, 2, 0, 1, 99};
        const auto mixedEdges = vlt::buildWireframeEdgeIndices(
            mixed.vertices, mixed.indices);
        check(edgeCount(mixedEdges) == 3,
              "valid triangles survive next to an invalid one");
    }

    // 6. Debug triangulation: giu du ba canh cua moi tam giac, ke ca duong
    // cheo dong phang ma bo loc feature-edge o tren da loai.
    {
        MeshData single;
        addVertex(single, 0.0f, 0.0f, 0.0f);
        addVertex(single, 1.0f, 0.0f, 0.0f);
        addVertex(single, 0.0f, 1.0f, 0.0f);
        single.indices = {0, 1, 2};
        const auto singleEdges =
            vlt::buildTriangleEdgeIndices(single.vertices, single.indices);
        check(edgeCount(singleEdges) == 3,
              "debug mode gives a single triangle its three edges");
    }

    {
        // Cung hinh vuong voi test feature-edge: 4 canh bien + 1 duong cheo.
        MeshData mesh;
        addVertex(mesh, 0.0f, 0.0f, 0.0f);
        addVertex(mesh, 1.0f, 0.0f, 0.0f);
        addVertex(mesh, 1.0f, 1.0f, 0.0f);
        addVertex(mesh, 0.0f, 1.0f, 0.0f);
        mesh.indices = {0, 1, 2, 0, 2, 3};
        const auto debugEdges =
            vlt::buildTriangleEdgeIndices(mesh.vertices, mesh.indices);
        check(edgeCount(debugEdges) == 5,
              "debug quad keeps four boundary edges and the diagonal (5 total)");
        check(hasEdgeBetween(mesh, debugEdges, glm::vec3(0.0f, 0.0f, 0.0f),
                             glm::vec3(1.0f, 1.0f, 0.0f)),
              "debug quad keeps the shared diagonal edge");
        const auto filteredEdges = vlt::buildWireframeEdgeIndices(
            mesh.vertices, mesh.indices);
        check(edgeCount(filteredEdges) == 4,
              "feature-edge filter still drops the diagonal (old behavior)");
    }

    {
        // Dinh trung toa do nhung bi tach do normal/mau: van chung mot canh.
        MeshData mesh;
        const std::uint32_t v0 = addVertex(mesh, 0.0f, 0.0f, 0.0f,
                                           glm::vec3(0, 0, 1),
                                           glm::vec3(0.9f, 0.1f, 0.1f));
        const std::uint32_t v1 = addVertex(mesh, 1.0f, 0.0f, 0.0f);
        const std::uint32_t v2 = addVertex(mesh, 1.0f, 1.0f, 0.0f,
                                           glm::vec3(0, 0, 1),
                                           glm::vec3(0.1f, 0.9f, 0.1f));
        const std::uint32_t v3 = addVertex(mesh, 0.0f, 0.0f, 0.0f,
                                           glm::vec3(0, 1, 0),
                                           glm::vec3(0.1f, 0.1f, 0.9f));
        const std::uint32_t v4 = addVertex(mesh, 1.0f, 1.0f, 0.0f,
                                           glm::vec3(1, 0, 0),
                                           glm::vec3(0.9f, 0.9f, 0.1f));
        const std::uint32_t v5 = addVertex(mesh, 0.0f, 1.0f, 0.0f);
        mesh.indices = {v0, v1, v2, v3, v4, v5};
        const auto debugEdges =
            vlt::buildTriangleEdgeIndices(mesh.vertices, mesh.indices);
        check(edgeCount(debugEdges) == 5,
              "debug mode merges split vertices into one shared diagonal");
        check(hasEdgeBetween(mesh, debugEdges, glm::vec3(0.0f, 0.0f, 0.0f),
                             glm::vec3(1.0f, 1.0f, 0.0f)),
              "split-vertex diagonal is present exactly once in debug output");
    }

    {
        MeshData degenerate;
        addVertex(degenerate, 0.0f, 0.0f, 0.0f);
        addVertex(degenerate, 0.0f, 0.0f, 0.0f);
        addVertex(degenerate, 1.0f, 0.0f, 0.0f);
        degenerate.indices = {0, 1, 2};
        const auto degenerateEdges = vlt::buildTriangleEdgeIndices(
            degenerate.vertices, degenerate.indices);
        check(degenerateEdges.empty(),
              "debug mode skips zero-area triangles safely");

        MeshData invalid;
        addVertex(invalid, 0.0f, 0.0f, 0.0f);
        addVertex(invalid, 1.0f, 0.0f, 0.0f);
        addVertex(invalid, 1.0f, 1.0f, 0.0f);
        invalid.indices = {0, 1, 99};
        const auto invalidEdges = vlt::buildTriangleEdgeIndices(
            invalid.vertices, invalid.indices);
        check(invalidEdges.empty(),
              "debug mode skips out-of-range triangle indices safely");

        MeshData mixed = invalid;
        mixed.indices = {0, 1, 2, 0, 1, 99};
        const auto mixedEdges =
            vlt::buildTriangleEdgeIndices(mixed.vertices, mixed.indices);
        check(edgeCount(mixedEdges) == 3,
              "debug mode keeps valid triangles next to an invalid one");
    }

    // 7. Anh xa mau theo node: on dinh, phan biet, nam trong [0,1].
    {
        const char* nodes[] = {
            "H01_Masonry", "H02_Deck",     "H03_Timber",    "H04_Rails",
            "H05_Portals", "H06_RoofTiles", "H07_Ceramics", "H08_Shrine",
            "H09_Plaque",  "H10_DoorEyes", "ENV_Quays",    "ENV_OldTown",
            "ENV_Water",   "ENV_Foliage"};
        constexpr std::size_t nodeCount = sizeof(nodes) / sizeof(nodes[0]);
        std::vector<glm::vec3> colors;
        bool stable = true;
        bool inRange = true;
        for (std::size_t index = 0; index < nodeCount; ++index) {
            const glm::vec3 color = vlt::wireframeColorForNode(nodes[index]);
            stable = stable &&
                     color == vlt::wireframeColorForNode(nodes[index]);
            inRange = inRange && color.x >= 0.0f && color.x <= 1.0f &&
                      color.y >= 0.0f && color.y <= 1.0f && color.z >= 0.0f &&
                      color.z <= 1.0f &&
                      (color.x + color.y + color.z) > 0.05f;
            colors.push_back(color);
        }
        check(stable, "node wireframe colors are stable between calls");
        check(inRange, "node wireframe colors are visible and in range");
        bool distinct = true;
        for (std::size_t i = 0; i < colors.size() && distinct; ++i) {
            for (std::size_t j = i + 1; j < colors.size(); ++j) {
                if (glm::length(colors[i] - colors[j]) < 0.05f) {
                    distinct = false;
                    break;
                }
            }
        }
        check(distinct, "every modeled node gets a distinguishable color");
        check(vlt::wireframeColorForNode("unknown_node") ==
                  vlt::wireframeColorForNode("other_unknown"),
              "unknown nodes share the same fallback color");
        check(vlt::wireframeColorForNode("unknown_node") !=
                  vlt::wireframeColorForNode("H01_Masonry"),
              "fallback color differs from known node colors");
    }

    std::cout << g_checks - g_failures << "/" << g_checks
              << " checks passed\n";
    return g_failures == 0 ? 0 : 1;
}
