#include "graphics/Camera.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

#include "core/Input.h"
#include "graphics/GL.h"

namespace vlt {
namespace {
constexpr float kMouseSensitivity = 0.3f;  // degrees per pixel
constexpr float kMinPitch = -89.0f;
constexpr float kMaxPitch = 89.0f;

float clampPitch(float pitch) {
    return std::clamp(pitch, kMinPitch, kMaxPitch);
}
}  // namespace

void Camera::setYawPitch(float yawDegrees, float pitchDegrees) {
    m_yaw = yawDegrees;
    m_pitch = clampPitch(pitchDegrees);
}

void Camera::setAspectRatio(float aspectRatio) {
    if (aspectRatio > 0.0f) {
        m_aspectRatio = aspectRatio;
    }
}

void Camera::setFieldOfView(float degrees) {
    m_fieldOfView = std::clamp(degrees, 10.0f, 100.0f);
}

void Camera::move(float forwardAmount, float rightAmount, float verticalAmount,
                  double deltaSeconds, float speedMultiplier) {
    const glm::vec3 lookDirection = forward();
    const glm::vec3 horizontalForward =
        glm::normalize(glm::vec3(lookDirection.x, 0.0f, lookDirection.z));
    glm::vec3 movement =
        horizontalForward * forwardAmount +
        right() * rightAmount +
        glm::vec3(0.0f, verticalAmount, 0.0f);
    if (glm::length(movement) > 0.0f) {
        movement = glm::normalize(movement);
        m_position += movement * m_moveSpeed * speedMultiplier *
                      static_cast<float>(std::max(deltaSeconds, 0.0));
    }
}

glm::vec3 Camera::forward() const {
    const float yawRadians = glm::radians(m_yaw);
    const float pitchRadians = glm::radians(m_pitch);
    const float cosPitch = std::cos(pitchRadians);
    return glm::normalize(glm::vec3(-std::sin(yawRadians) * cosPitch,
                                    std::sin(pitchRadians),
                                    -std::cos(yawRadians) * cosPitch));
}

glm::vec3 Camera::right() const {
    return glm::normalize(glm::cross(forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

void Camera::update(const Input& input, double deltaSeconds,
                    bool allowMouseLook) {
    if (allowMouseLook && input.isMouseButtonDown(GLFW_MOUSE_BUTTON_RIGHT)) {
        if (!m_looking) {
            // Start from the current cursor position so the view does not jump.
            m_looking = true;
            m_lastMouseX = input.mouseX();
            m_lastMouseY = input.mouseY();
        } else {
            const double dx = input.mouseX() - m_lastMouseX;
            const double dy = input.mouseY() - m_lastMouseY;
            m_lastMouseX = input.mouseX();
            m_lastMouseY = input.mouseY();

            m_yaw -= static_cast<float>(dx) * kMouseSensitivity;
            m_pitch = clampPitch(m_pitch - static_cast<float>(dy) * kMouseSensitivity);
        }
    } else {
        m_looking = false;
    }

    if (allowMouseLook && input.scrollDelta() != 0.0) {
        const float distanceFromOrigin =
            std::max(glm::length(m_position), 10.0f);
        m_position += forward() *
                      (static_cast<float>(input.scrollDelta()) *
                       distanceFromOrigin * 0.12f);
    }

    float speedMultiplier = 1.0f;
    if (input.isKeyDown(GLFW_KEY_LEFT_SHIFT) || input.isKeyDown(GLFW_KEY_RIGHT_SHIFT)) {
        speedMultiplier = 3.0f;
    }

    const float forwardAmount =
        static_cast<float>(input.isKeyDown(GLFW_KEY_W)) -
        static_cast<float>(input.isKeyDown(GLFW_KEY_S));
    const float rightAmount =
        static_cast<float>(input.isKeyDown(GLFW_KEY_D)) -
        static_cast<float>(input.isKeyDown(GLFW_KEY_A));
    const float verticalAmount =
        static_cast<float>(input.isKeyDown(GLFW_KEY_E)) -
        static_cast<float>(input.isKeyDown(GLFW_KEY_Q));
    move(forwardAmount, rightAmount, verticalAmount, deltaSeconds,
         speedMultiplier);
}

glm::mat4 Camera::viewMatrix() const {
    return glm::lookAt(m_position, m_position + forward(),
                       glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Camera::projectionMatrix() const {
    return glm::perspective(glm::radians(m_fieldOfView), m_aspectRatio, 0.1f, 5000.0f);
}

}  // namespace vlt
