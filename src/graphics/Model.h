#pragma once

#include <glm/glm.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "graphics/ModelAsset.h"
#include "world/Picking.h"

namespace vlt {

class ShaderProgram;

struct ModelHit {
    std::string nodeName;
    float distance = 0.0f;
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
              const std::string& highlightedNode = {}) const;
    void drawDepth(const ShaderProgram& shader,
                   const glm::mat4& lightSpaceMatrix,
                   const std::string& excludedNode) const;
    std::optional<ModelHit> pick(const Ray& ray) const;
    std::size_t triangleCount() const;
    std::vector<std::pair<std::string, std::size_t>>
    triangleCountsByNode() const;

private:
    class Mesh;
    std::vector<std::unique_ptr<Mesh>> m_meshes;
};

}  // namespace vlt
