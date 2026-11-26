#pragma once

#include <imgui.h>

#include <cmath>

#include <glm/glm.hpp>

#include "core/Input.h"
#include "graphics/Camera.h"
#include "graphics/GL.h"
#include "world/MapData.h"

namespace vlt {

inline void setCameraViewpoint(Camera& camera,
                               const MapViewpoint& viewpoint) {
    const glm::vec3 position(viewpoint.position.x, viewpoint.position.y,
                             viewpoint.position.z);
    const glm::vec3 target(viewpoint.target.x, viewpoint.target.y,
                           viewpoint.target.z);
    const glm::vec3 direction = glm::normalize(target - position);
    camera.setPosition(position);
    camera.setFieldOfView(viewpoint.fieldOfViewDegrees);
    camera.setYawPitch(
        glm::degrees(std::atan2(-direction.x, -direction.z)),
        glm::degrees(std::asin(glm::clamp(direction.y, -1.0f, 1.0f))));
}

inline glm::vec3 movementAxes(const Input& input) {
    return glm::vec3(
        static_cast<float>(input.isKeyDown(GLFW_KEY_W)) -
            static_cast<float>(input.isKeyDown(GLFW_KEY_S)),
        static_cast<float>(input.isKeyDown(GLFW_KEY_D)) -
            static_cast<float>(input.isKeyDown(GLFW_KEY_A)),
        static_cast<float>(input.isKeyDown(GLFW_KEY_E)) -
            static_cast<float>(input.isKeyDown(GLFW_KEY_Q)));
}

inline float movementSpeedMultiplier(const Input& input) {
    return input.isKeyDown(GLFW_KEY_LEFT_SHIFT) ||
                   input.isKeyDown(GLFW_KEY_RIGHT_SHIFT)
               ? 3.0f
               : 1.0f;
}

inline glm::vec3 drawMovementControls(float& speed) {
    glm::vec3 movement(0.0f);
    if (!ImGui::CollapsingHeader("DI CHUYỂN",
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        return movement;
    }

    ImGui::TextDisabled("Giữ nút để đi; Shift tăng tốc gấp 3.");
    ImGui::SliderFloat("Tốc độ", &speed, 12.0f, 180.0f, "%.0f m/s");
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float contentWidth = ImGui::GetContentRegionAvail().x;
    const float buttonWidth = (contentWidth - spacing * 2.0f) / 3.0f;
    if (ImGui::Button("36 m/s", ImVec2(buttonWidth, 28.0f))) {
        speed = 36.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("72 m/s", ImVec2(buttonWidth, 28.0f))) {
        speed = 72.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("120 m/s", ImVec2(buttonWidth, 28.0f))) {
        speed = 120.0f;
    }

    const ImVec2 content = ImGui::GetContentRegionAvail();
    const float cellWidth = (content.x - spacing * 2.0f) / 3.0f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                         (content.x - cellWidth) * 0.5f);
    ImGui::Button("W  Tiến", ImVec2(cellWidth, 34.0f));
    if (ImGui::IsItemActive()) {
        movement.x += 1.0f;
    }
    ImGui::Button("A  Trái", ImVec2(cellWidth, 34.0f));
    if (ImGui::IsItemActive()) {
        movement.y -= 1.0f;
    }
    ImGui::SameLine();
    ImGui::Button("S  Lùi", ImVec2(cellWidth, 34.0f));
    if (ImGui::IsItemActive()) {
        movement.x -= 1.0f;
    }
    ImGui::SameLine();
    ImGui::Button("D  Phải", ImVec2(cellWidth, 34.0f));
    if (ImGui::IsItemActive()) {
        movement.y += 1.0f;
    }
    const float verticalWidth = (content.x - spacing) * 0.5f;
    ImGui::Button("E  Lên", ImVec2(verticalWidth, 34.0f));
    if (ImGui::IsItemActive()) {
        movement.z += 1.0f;
    }
    ImGui::SameLine();
    ImGui::Button("Q  Xuống", ImVec2(verticalWidth, 34.0f));
    if (ImGui::IsItemActive()) {
        movement.z -= 1.0f;
    }
    ImGui::TextDisabled("WASD: ngang / tiến lùi   ·   Q/E: lên xuống");
    return movement;
}

}  // namespace vlt
