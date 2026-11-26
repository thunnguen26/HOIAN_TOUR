#include "graphics/DirectionalShadowMap.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

#include "core/Log.h"
#include "graphics/GL.h"

namespace vlt {

DirectionalShadowMap::~DirectionalShadowMap() {
    if (m_depthTexture != 0) {
        glDeleteTextures(1, &m_depthTexture);
    }
    if (m_framebuffer != 0) {
        glDeleteFramebuffers(1, &m_framebuffer);
    }
}

bool DirectionalShadowMap::initialize(int resolution) {
    glGenFramebuffers(1, &m_framebuffer);
    glGenTextures(1, &m_depthTexture);
    if (m_framebuffer == 0 || m_depthTexture == 0) {
        VLT_LOG_ERROR("Failed to allocate directional shadow map objects.");
        return false;
    }

    if (!setResolution(resolution)) {
        glDeleteTextures(1, &m_depthTexture);
        glDeleteFramebuffers(1, &m_framebuffer);
        m_depthTexture = 0;
        m_framebuffer = 0;
        return false;
    }
    return true;
}

bool DirectionalShadowMap::setResolution(int resolution) {
    if (resolution != 2048 && resolution != 4096) {
        VLT_LOG_ERROR("Unsupported shadow map resolution: %d.", resolution);
        return false;
    }

    GLint maximumTextureSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumTextureSize);
    if (resolution > maximumTextureSize) {
        VLT_LOG_ERROR(
            "Shadow map resolution %d exceeds GL_MAX_TEXTURE_SIZE %d.",
            resolution, maximumTextureSize);
        return false;
    }

    GLint previousDrawFramebuffer = 0;
    GLint previousReadFramebuffer = 0;
    GLint previousTexture = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDrawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);

    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glBindTexture(GL_TEXTURE_2D, m_depthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, resolution,
                 resolution, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE,
                    GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    const GLfloat borderColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                           m_depthTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,
                      static_cast<GLuint>(previousDrawFramebuffer));
    glBindFramebuffer(GL_READ_FRAMEBUFFER,
                      static_cast<GLuint>(previousReadFramebuffer));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        VLT_LOG_ERROR("Directional shadow framebuffer is incomplete (0x%x).",
                      static_cast<unsigned int>(status));
        return false;
    }
    m_resolution = resolution;
    return true;
}

void DirectionalShadowMap::bindForWriting() const {
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glViewport(0, 0, m_resolution, m_resolution);
}

void DirectionalShadowMap::bindTexture(unsigned int textureUnit) const {
    glActiveTexture(GL_TEXTURE0 + textureUnit);
    glBindTexture(GL_TEXTURE_2D, m_depthTexture);
}

float DirectionalShadowMap::texelWorldSize(float regionRadius) const {
    return m_resolution > 0
               ? (2.0f * regionRadius) / static_cast<float>(m_resolution)
               : 0.0f;
}

glm::mat4 DirectionalShadowMap::lightSpaceMatrix(
    const glm::vec3& center, const glm::vec3& directionToLight,
    float regionRadius) const {
    const glm::vec3 lightDirection = glm::normalize(directionToLight);
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    if (std::abs(glm::dot(lightDirection, up)) > 0.98f) {
        up = glm::vec3(0.0f, 0.0f, 1.0f);
    }

    const float eyeOffset = regionRadius + 1.0f;
    glm::mat4 lightView =
        glm::lookAt(center + lightDirection * eyeOffset, center, up);
    const float worldTexel = texelWorldSize(regionRadius);
    if (worldTexel > 0.0f) {
        const glm::vec4 centerInLight =
            lightView * glm::vec4(center, 1.0f);
        const float snappedX =
            std::round(centerInLight.x / worldTexel) * worldTexel;
        const float snappedY =
            std::round(centerInLight.y / worldTexel) * worldTexel;
        lightView[3][0] += snappedX - centerInLight.x;
        lightView[3][1] += snappedY - centerInLight.y;
    }

    const glm::mat4 lightProjection =
        glm::ortho(-regionRadius, regionRadius, -regionRadius, regionRadius,
                   0.1f, 2.0f * eyeOffset);
    return lightProjection * lightView;
}

}  // namespace vlt
