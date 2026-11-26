#include <GLFW/glfw3.h>

#include <cmath>
#include <iostream>
#include <string>

#include <glm/glm.hpp>

#include "core/Input.h"
#include "graphics/Camera.h"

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

bool near(float actual, float expected) {
    return std::abs(actual - expected) < 0.001f;
}

}  // namespace

int main() {
    vlt::Camera camera;
    camera.setMoveSpeed(10.0f);
    vlt::Input input;
    input.onKey(GLFW_KEY_W, GLFW_PRESS, 0);
    camera.update(input, 1.0);
    check(near(camera.position().z, -5.0f),
          "W moves forward at the configured speed");

    input.onKey(GLFW_KEY_W, GLFW_RELEASE, 0);
    input.onMouseButton(GLFW_MOUSE_BUTTON_RIGHT, GLFW_PRESS);
    input.onCursorPos(100.0, 100.0);
    camera.update(input, 0.0);
    input.onCursorPos(110.0, 90.0);
    camera.update(input, 0.0);
    check(near(camera.yawDegrees(), -3.0f) &&
              near(camera.pitchDegrees(), 3.0f),
          "right-drag rotates at the shared camera sensitivity");

    vlt::Camera zoomCamera;
    vlt::Input zoomInput;
    const glm::vec3 initialPosition = zoomCamera.position();
    const glm::vec3 initialForward = zoomCamera.forward();
    zoomInput.onScroll(1.0);
    zoomCamera.update(zoomInput, 0.0);
    const glm::vec3 zoomDelta = zoomCamera.position() - initialPosition;
    check(glm::dot(zoomDelta, initialForward) > 0.0f,
          "scroll zooms toward the view direction");

    std::cout << g_checks - g_failures << "/" << g_checks
              << " checks passed\n";
    return g_failures == 0 ? 0 : 1;
}
