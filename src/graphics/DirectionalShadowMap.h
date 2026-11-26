#pragma once

#include <glm/glm.hpp>

namespace vlt {

class DirectionalShadowMap {
public:
    DirectionalShadowMap() = default;
    ~DirectionalShadowMap();

    DirectionalShadowMap(const DirectionalShadowMap&) = delete;
    DirectionalShadowMap& operator=(const DirectionalShadowMap&) = delete;

    bool initialize(int resolution);
    bool setResolution(int resolution);
    void bindForWriting() const;
    void bindTexture(unsigned int textureUnit) const;

    int resolution() const { return m_resolution; }
    unsigned int depthTexture() const { return m_depthTexture; }
    float texelWorldSize(float regionRadius) const;
    glm::mat4 lightSpaceMatrix(const glm::vec3& center,
                               const glm::vec3& directionToLight,
                               float regionRadius) const;

private:
    unsigned int m_framebuffer = 0;
    unsigned int m_depthTexture = 0;
    int m_resolution = 0;
};

}  // namespace vlt
