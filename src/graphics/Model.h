#pragma once

#include <glm/glm.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "graphics/MaterialClass.h"
#include "graphics/ModelAsset.h"
#include "world/Picking.h"

namespace vlt {

class ShaderProgram;

struct ModelHit {
    std::string nodeName;
    float distance = 0.0f;
};

// Tham so vat lieu procedural, chinh duoc tu ImGui (Giai doan 3).
struct MaterialSettings {
    bool enabled = true;
    float mossAmount = 1.0f;
    float redWallBloom = 1.0f;
    float archStain = 1.0f;
    float bumpStrength = 0.04f;
    float rubbleContrast = 1.0f;
    // Muc chat luong (0 = Thap, 1 = Cao): chi doi noi dung shader se chay.
    int quality = 1;
};

// Owns the OpenGL buffers for one imported static model. Construct and destroy
// it while the map's OpenGL context is current.
class Model {
public:
    explicit Model(ImportedModel model);
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    void draw(const ShaderProgram& shader, const glm::mat4& viewProjection,
              const glm::vec3& cameraPosition,
              const glm::vec3& lightDirection,
              const std::string& highlightedNode = {},
              const MaterialSettings& materials = {}) const;
    void drawDepth(const ShaderProgram& shader,
                   const glm::mat4& lightSpaceMatrix,
                   const std::string& excludedNode) const;
    // Ve danh sach canh da loc bang GL_LINES (che do luoi mau).
    void drawWireframe(const ShaderProgram& shader,
                       const glm::mat4& viewProjection) const;
    // Overlay debug: ve toan bo canh tam giac (giu ca duong cheo dong phang).
    void drawTriangleDebug(const ShaderProgram& shader,
                           const glm::mat4& viewProjection) const;
    // Depth-only pre-pass cho che do "Chi luoi mau": ve tam giac chi de ghi
    // depth, khong can shader be mat.
    void drawDepthView(const ShaderProgram& shader,
                       const glm::mat4& viewProjection) const;
    std::optional<ModelHit> pick(const Ray& ray) const;
    std::size_t wireframeEdgeCount() const;
    std::size_t triangleDebugEdgeCount() const;
    std::size_t triangleCount() const;
    std::vector<std::pair<std::string, std::size_t>>
    triangleCountsByNode() const;

private:
    class Mesh;
    std::vector<std::unique_ptr<Mesh>> m_meshes;
    // Do dam cua overlay debug; mau lay theo tung node tu palette luoi mau.
    float m_triangleDebugOpacity = 1.0f;
};

}  // namespace vlt
