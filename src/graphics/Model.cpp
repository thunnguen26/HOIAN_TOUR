#include "graphics/Model.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

#include "graphics/GL.h"
#include "graphics/ShaderProgram.h"
#include "graphics/WireframeEdges.h"

namespace vlt {

class Model::Mesh {
public:
    explicit Mesh(ImportedMesh mesh)
        : m_nodeName(std::move(mesh.nodeName)),
          m_nodeTransform(mesh.nodeTransform),
          m_metallic(mesh.metallic),
          m_roughness(mesh.roughness) {
        if (mesh.vertices.empty() || mesh.indices.empty()) {
            throw std::runtime_error("cannot upload an empty mesh");
        }
        if (mesh.vertices.size() % 9 != 0) {
            throw std::runtime_error("mesh vertex data has an invalid stride");
        }
        calculateWorldBounds(mesh.vertices);

        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);
        glGenBuffers(1, &m_ebo);
        glBindVertexArray(m_vao);

        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.vertices.size() *
                                             sizeof(float)),
                     mesh.vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(mesh.indices.size() *
                                             sizeof(std::uint32_t)),
                     mesh.indices.data(), GL_STATIC_DRAW);

        constexpr GLsizei stride = 9 * static_cast<GLsizei>(sizeof(float));
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(3 * sizeof(float)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(6 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glBindVertexArray(0);
        m_indexCount = static_cast<GLsizei>(mesh.indices.size());

        // EBO rieng cho GL_LINES, tai su dung nguyen VBO vi tri (stride 9
        // float, offset 0) nen khong nhan doi du lieu dinh.
        const std::vector<std::uint32_t> edgeIndices =
            buildWireframeEdgeIndices(mesh.vertices, mesh.indices);
        initializeWireframe(edgeIndices);

        // EBO rieng cho debug triangulation, cung tai su dung VBO vi tri.
        initializeTriangleDebug(
            buildTriangleEdgeIndices(mesh.vertices, mesh.indices));
    }

    ~Mesh() {
        if (m_triangleDebugEbo != 0) {
            glDeleteBuffers(1, &m_triangleDebugEbo);
        }
        if (m_triangleDebugVao != 0) {
            glDeleteVertexArrays(1, &m_triangleDebugVao);
        }
        if (m_wireframeEbo != 0) {
            glDeleteBuffers(1, &m_wireframeEbo);
        }
        if (m_wireframeVao != 0) {
            glDeleteVertexArrays(1, &m_wireframeVao);
        }
        if (m_ebo != 0) {
            glDeleteBuffers(1, &m_ebo);
        }
        if (m_vbo != 0) {
            glDeleteBuffers(1, &m_vbo);
        }
        if (m_vao != 0) {
            glDeleteVertexArrays(1, &m_vao);
        }
    }

    void draw(const ShaderProgram& shader, const glm::mat4& viewProjection,
              const glm::vec3& lightDirection,
              const std::string& highlightedNode,
              const MaterialSettings& materials) const {
        shader.setMat4("uMvp", viewProjection * m_nodeTransform);
        shader.setMat4("uModel", m_nodeTransform);
        shader.setMat3(
            "uNormalMatrix",
            glm::transpose(glm::inverse(glm::mat3(m_nodeTransform))));
        shader.setVec3("uLightDirection", lightDirection);
        shader.setFloat("uMetallic", m_metallic);
        shader.setFloat("uRoughness", m_roughness);
        shader.setInt("uHighlighted", m_nodeName == highlightedNode ? 1 : 0);
        shader.setInt("uMaterialEnabled", materials.enabled ? 1 : 0);
        shader.setInt(
            "uMaterialClass",
            static_cast<int>(materialClassForNode(m_nodeName)));
        shader.setFloat("uMossAmount", materials.mossAmount);
        shader.setFloat("uRedWallBloom", materials.redWallBloom);
        shader.setFloat("uArchStain", materials.archStain);
        shader.setFloat("uBumpStrength", materials.bumpStrength);
        shader.setFloat("uRubbleContrast", materials.rubbleContrast);
        shader.setInt("uMaterialQuality", materials.quality);
        glBindVertexArray(m_vao);
        glDrawElements(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr);
    }

    void drawDepth(const ShaderProgram& shader) const {
        shader.setMat4("uModel", m_nodeTransform);
        glBindVertexArray(m_vao);
        glDrawElements(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr);
    }

    void drawWireframe(const ShaderProgram& shader,
                       const glm::mat4& viewProjection) const {
        if (m_wireframeVao == 0) {
            return;
        }
        shader.setMat4("uMvp", viewProjection * m_nodeTransform);
        shader.setVec3("uWireframeColor", m_wireframeColor);
        glBindVertexArray(m_wireframeVao);
        glDrawElements(GL_LINES, m_wireframeIndexCount, GL_UNSIGNED_INT,
                       nullptr);
    }

    void drawTriangleDebug(const ShaderProgram& shader,
                           const glm::mat4& viewProjection) const {
        if (m_triangleDebugVao == 0) {
            return;
        }
        // Dung dung node transform va vertex layout nhu draw()/drawWireframe().
        // Mau dat theo tung node de giong palette cua che do luoi mau cu.
        shader.setMat4("uMvp", viewProjection * m_nodeTransform);
        shader.setVec3("uTriangleDebugColor", m_triangleDebugColor);
        glBindVertexArray(m_triangleDebugVao);
        glDrawElements(GL_LINES, m_triangleDebugIndexCount, GL_UNSIGNED_INT,
                       nullptr);
    }

    void drawDepthView(const ShaderProgram& shader,
                       const glm::mat4& viewProjection) const {
        shader.setMat4("uMvp", viewProjection * m_nodeTransform);
        glBindVertexArray(m_vao);
        glDrawElements(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr);
    }

    std::optional<float> pick(const Ray& ray) const {
        return intersectRayAabb(ray, m_worldBoundsMin, m_worldBoundsMax);
    }

    const std::string& nodeName() const { return m_nodeName; }
    std::size_t triangleCount() const {
        return static_cast<std::size_t>(m_indexCount) / 3;
    }
    std::size_t wireframeEdgeCount() const { return m_wireframeEdgeCount; }
    std::size_t triangleDebugEdgeCount() const {
        return m_triangleDebugEdgeCount;
    }

private:
    void initializeTriangleDebug(
        const std::vector<std::uint32_t>& edgeIndices) {
        if (edgeIndices.empty()) {
            return;
        }
        m_triangleDebugColor = wireframeColorForNode(m_nodeName);
        glGenVertexArrays(1, &m_triangleDebugVao);
        glGenBuffers(1, &m_triangleDebugEbo);
        glBindVertexArray(m_triangleDebugVao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_triangleDebugEbo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(edgeIndices.size() *
                                             sizeof(std::uint32_t)),
                     edgeIndices.data(), GL_STATIC_DRAW);
        constexpr GLsizei stride = 9 * static_cast<GLsizei>(sizeof(float));
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
        m_triangleDebugIndexCount = static_cast<GLsizei>(edgeIndices.size());
        m_triangleDebugEdgeCount = edgeIndices.size() / 2;
    }
    void initializeWireframe(const std::vector<std::uint32_t>& edgeIndices) {
        if (edgeIndices.empty()) {
            return;
        }
        m_wireframeColor = wireframeColorForNode(m_nodeName);
        glGenVertexArrays(1, &m_wireframeVao);
        glGenBuffers(1, &m_wireframeEbo);
        glBindVertexArray(m_wireframeVao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_wireframeEbo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(edgeIndices.size() *
                                             sizeof(std::uint32_t)),
                     edgeIndices.data(), GL_STATIC_DRAW);
        constexpr GLsizei stride = 9 * static_cast<GLsizei>(sizeof(float));
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
        m_wireframeIndexCount = static_cast<GLsizei>(edgeIndices.size());
        m_wireframeEdgeCount = edgeIndices.size() / 2;
    }
    void calculateWorldBounds(const std::vector<float>& vertices) {
        glm::vec3 localMin(std::numeric_limits<float>::max());
        glm::vec3 localMax(std::numeric_limits<float>::lowest());
        for (std::size_t offset = 0; offset < vertices.size(); offset += 9) {
            const glm::vec3 position(vertices[offset], vertices[offset + 1],
                                     vertices[offset + 2]);
            localMin = glm::min(localMin, position);
            localMax = glm::max(localMax, position);
        }

        m_worldBoundsMin = glm::vec3(std::numeric_limits<float>::max());
        m_worldBoundsMax = glm::vec3(std::numeric_limits<float>::lowest());
        for (int mask = 0; mask < 8; ++mask) {
            const glm::vec3 corner(
                (mask & 1) != 0 ? localMax.x : localMin.x,
                (mask & 2) != 0 ? localMax.y : localMin.y,
                (mask & 4) != 0 ? localMax.z : localMin.z);
            const glm::vec3 world =
                glm::vec3(m_nodeTransform * glm::vec4(corner, 1.0f));
            m_worldBoundsMin = glm::min(m_worldBoundsMin, world);
            m_worldBoundsMax = glm::max(m_worldBoundsMax, world);
        }
    }

    std::string m_nodeName;
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_ebo = 0;
    GLsizei m_indexCount = 0;
    GLuint m_wireframeVao = 0;
    GLuint m_wireframeEbo = 0;
    GLsizei m_wireframeIndexCount = 0;
    std::size_t m_wireframeEdgeCount = 0;
    GLuint m_triangleDebugVao = 0;
    GLuint m_triangleDebugEbo = 0;
    GLsizei m_triangleDebugIndexCount = 0;
    std::size_t m_triangleDebugEdgeCount = 0;
    glm::vec3 m_triangleDebugColor{1.0f};
    glm::vec3 m_wireframeColor{1.0f};
    glm::mat4 m_nodeTransform{1.0f};
    float m_metallic = 0.0f;
    float m_roughness = 1.0f;
    glm::vec3 m_worldBoundsMin{0.0f};
    glm::vec3 m_worldBoundsMax{0.0f};
};

Model::Model(ImportedModel model) {
    m_meshes.reserve(model.meshes.size());
    for (ImportedMesh& mesh : model.meshes) {
        m_meshes.push_back(std::make_unique<Mesh>(std::move(mesh)));
    }
}

Model::~Model() = default;

void Model::draw(const ShaderProgram& shader,
                 const glm::mat4& viewProjection,
                 const glm::vec3& cameraPosition,
                 const glm::vec3& lightDirection,
                 const std::string& highlightedNode,
                 const MaterialSettings& materials) const {
    shader.use();
    shader.setVec3("uCameraPosition", cameraPosition);
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        mesh->draw(shader, viewProjection, lightDirection, highlightedNode,
                   materials);
    }
    glBindVertexArray(0);
}

void Model::drawDepth(const ShaderProgram& shader,
                      const glm::mat4& lightSpaceMatrix,
                      const std::string& excludedNode) const {
    shader.use();
    shader.setMat4("uLightSpaceMatrix", lightSpaceMatrix);
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        if (mesh->nodeName() != excludedNode) {
            mesh->drawDepth(shader);
        }
    }
    glBindVertexArray(0);
}

void Model::drawWireframe(const ShaderProgram& shader,
                          const glm::mat4& viewProjection) const {
    shader.use();
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        mesh->drawWireframe(shader, viewProjection);
    }
    glBindVertexArray(0);
}

void Model::drawTriangleDebug(const ShaderProgram& shader,
                              const glm::mat4& viewProjection) const {
    shader.use();
    shader.setFloat("uTriangleDebugOpacity", m_triangleDebugOpacity);
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        mesh->drawTriangleDebug(shader, viewProjection);
    }
    glBindVertexArray(0);
}

void Model::drawDepthView(const ShaderProgram& shader,
                          const glm::mat4& viewProjection) const {
    shader.use();
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        mesh->drawDepthView(shader, viewProjection);
    }
    glBindVertexArray(0);
}

std::size_t Model::triangleDebugEdgeCount() const {
    std::size_t total = 0;
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        total += mesh->triangleDebugEdgeCount();
    }
    return total;
}

std::size_t Model::wireframeEdgeCount() const {
    std::size_t total = 0;
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        total += mesh->wireframeEdgeCount();
    }
    return total;
}

std::optional<ModelHit> Model::pick(const Ray& ray) const {
    std::optional<ModelHit> nearest;
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        const std::optional<float> distance = mesh->pick(ray);
        if (distance && (!nearest || *distance < nearest->distance)) {
            nearest = ModelHit{mesh->nodeName(), *distance};
        }
    }
    return nearest;
}

std::size_t Model::triangleCount() const {
    std::size_t total = 0;
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        total += mesh->triangleCount();
    }
    return total;
}

std::vector<std::pair<std::string, std::size_t>>
Model::triangleCountsByNode() const {
    std::vector<std::pair<std::string, std::size_t>> counts;
    for (const std::unique_ptr<Mesh>& mesh : m_meshes) {
        const auto found = std::find_if(
            counts.begin(), counts.end(),
            [&mesh](const auto& entry) { return entry.first == mesh->nodeName(); });
        if (found == counts.end()) {
            counts.emplace_back(mesh->nodeName(), mesh->triangleCount());
        } else {
            found->second += mesh->triangleCount();
        }
    }
    return counts;
}

}  // namespace vlt
