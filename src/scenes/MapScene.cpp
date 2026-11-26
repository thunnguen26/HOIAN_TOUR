#include "scenes/MapScene.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

#include <imgui.h>

#include "core/Input.h"
#include "core/Log.h"
#include "core/SceneManager.h"
#include "graphics/GL.h"
#include "graphics/HotspotRenderer.h"
#include "graphics/ImageWriter.h"
#include "graphics/Model.h"
#include "graphics/ModelAsset.h"
#include "graphics/ShaderProgram.h"
#include "scenes/MainMenuScene.h"
#include "ui/ImGuiLayer.h"
#include "ui/MapControls.h"
#include "world/MapLoader.h"
#include "world/Picking.h"

namespace vlt {
namespace {

constexpr const char* kVertexShader = R"(#version 330 core
layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;

uniform mat4 uMvp;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;

out vec3 vNormal;
out vec3 vColor;
out vec3 vWorldPosition;

void main() {
    vNormal = normalize(uNormalMatrix * aNormal);
    vColor = aColor;
    vWorldPosition = (uModel * vec4(aPosition, 1.0)).xyz;
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
)";

constexpr const char* kFragmentShader = R"(#version 330 core
in vec3 vNormal;
in vec3 vColor;
in vec3 vWorldPosition;
uniform vec3 uLightDirection;
uniform vec3 uCameraPosition;
uniform float uMetallic;
uniform float uRoughness;
uniform int uHighlighted;
out vec4 FragColor;

const float kPi = 3.14159265359;

float distributionGGX(vec3 normal, vec3 halfway, float roughness) {
    float alpha = roughness * roughness;
    float alphaSquared = alpha * alpha;
    float normalHalfway = max(dot(normal, halfway), 0.0);
    float denominator = normalHalfway * normalHalfway *
                        (alphaSquared - 1.0) + 1.0;
    return alphaSquared / max(kPi * denominator * denominator, 0.0001);
}

float geometrySchlickGGX(float normalView, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return normalView / max(normalView * (1.0 - k) + k, 0.0001);
}

float geometrySmith(vec3 normal, vec3 view, vec3 light, float roughness) {
    float normalView = max(dot(normal, view), 0.0);
    float normalLight = max(dot(normal, light), 0.0);
    return geometrySchlickGGX(normalView, roughness) *
           geometrySchlickGGX(normalLight, roughness);
}

vec3 fresnelSchlick(float viewHalfway, vec3 reflectanceAtZero) {
    return reflectanceAtZero +
           (1.0 - reflectanceAtZero) *
               pow(1.0 - clamp(viewHalfway, 0.0, 1.0), 5.0);
}

float hashPosition(vec3 position) {
    vec3 permuted = fract(position * 0.1031);
    permuted += dot(permuted, permuted.yzx + 33.33);
    return fract((permuted.x + permuted.y) * permuted.z);
}

float valueNoise(vec3 position) {
    vec3 cell = floor(position);
    vec3 offset = fract(position);
    offset = offset * offset * (3.0 - 2.0 * offset);
    float lower = mix(
        mix(hashPosition(cell), hashPosition(cell + vec3(1.0, 0.0, 0.0)),
            offset.x),
        mix(hashPosition(cell + vec3(0.0, 1.0, 0.0)),
            hashPosition(cell + vec3(1.0, 1.0, 0.0)), offset.x),
        offset.y);
    float upper = mix(
        mix(hashPosition(cell + vec3(0.0, 0.0, 1.0)),
            hashPosition(cell + vec3(1.0, 0.0, 1.0)), offset.x),
        mix(hashPosition(cell + vec3(0.0, 1.0, 1.0)),
            hashPosition(cell + vec3(1.0, 1.0, 1.0)), offset.x),
        offset.y);
    return mix(lower, upper, offset.z);
}

void main() {
    vec3 normal = normalize(vNormal);
    vec3 view = normalize(uCameraPosition - vWorldPosition);
    vec3 light = normalize(uLightDirection);
    vec3 halfway = normalize(view + light);
    vec3 albedo = max(vColor, vec3(0.0));
    float metallic = clamp(uMetallic, 0.0, 1.0);
    float roughness = clamp(uRoughness, 0.04, 1.0);
    float surfaceGrain = valueNoise(vWorldPosition * 0.75);
    float textureWeight = mix(0.05, 0.13, roughness) *
                          (1.0 - 0.65 * metallic);
    albedo *= 1.0 + (surfaceGrain - 0.5) * textureWeight;
    roughness = clamp(
        roughness + (surfaceGrain - 0.5) * 0.08 * roughness, 0.04, 1.0);
    float normalLight = max(dot(normal, light), 0.0);
    float normalView = max(dot(normal, view), 0.0);
    vec3 reflectanceAtZero = mix(vec3(0.04), albedo, metallic);
    float distribution =
        distributionGGX(normal, halfway, roughness);
    float geometry = geometrySmith(normal, view, light, roughness);
    vec3 fresnel = fresnelSchlick(max(dot(halfway, view), 0.0),
                                  reflectanceAtZero);
    vec3 specular = distribution * geometry * fresnel /
                    max(4.0 * normalView * normalLight, 0.001);
    vec3 diffuseWeight = (vec3(1.0) - fresnel) * (1.0 - metallic);
    vec3 radiance = vec3(2.2, 2.15, 2.0);
    vec3 direct = (diffuseWeight * albedo / kPi + specular) *
                  radiance * normalLight;
    vec3 ambientDiffuse =
        albedo * vec3(0.28, 0.30, 0.34) * (1.0 - metallic);
    vec3 ambientSpecular =
        reflectanceAtZero * vec3(0.20, 0.22, 0.25);
    vec3 ambient = ambientDiffuse + ambientSpecular;
    vec3 shaded = ambient + direct;
    shaded = shaded / (shaded + vec3(1.0));
    shaded = pow(shaded, vec3(1.0 / 2.2));
    if (uHighlighted != 0) {
        shaded = mix(shaded, vec3(1.0, 0.78, 0.22), 0.45);
    }
    FragColor = vec4(shaded, 1.0);
}
)";

constexpr float kHotspotPickRadius = 4.0f;
constexpr int kCaptureWidth = 1600;
constexpr int kCaptureHeight = 900;

}  // namespace

MapScene::MapScene(std::string mapId, std::filesystem::path assetRoot,
                   SceneManager& sceneManager)
    : m_sceneManager(sceneManager),
      m_mapId(std::move(mapId)),
      m_assetRoot(std::move(assetRoot)),
      m_manifestPath(m_assetRoot / "maps" / m_mapId / "map.json") {}

MapScene::~MapScene() = default;

void MapScene::onLoad() {
    VLT_LOG_INFO("Opening map '%s' from '%s'.", m_mapId.c_str(),
                 m_manifestPath.string().c_str());

    m_mapLoaded = false;
    m_selectedPartIndex.reset();
    m_selectedHotspotIndex.reset();
    MapLoadOptions options;
    options.verifyAssetFiles = true;
    const MapLoadResult load =
        loadMapManifest(m_manifestPath, m_assetRoot, m_mapId, options);

    if (!load.ok) {
        for (const std::string& error : load.errors) {
            VLT_LOG_ERROR("%s", error.c_str());
        }
        if (load.errors.empty()) {
            VLT_LOG_ERROR("Map '%s': manifest validation failed.",
                          m_mapId.c_str());
        }
        VLT_LOG_ERROR("Map '%s' was not loaded; press Esc to return to menu.",
                      m_mapId.c_str());
        return;
    }

    m_mapData = load.data;
    if (m_mapData.renderer != "model") {
        VLT_LOG_ERROR(
            "Map '%s' uses renderer '%s', which cannot be opened as a GLB map.",
            m_mapId.c_str(), m_mapData.renderer.c_str());
        return;
    }
    try {
        const std::filesystem::path modelPath =
            resolveMapAsset(m_assetRoot, m_mapId, m_mapData.model);
        ImportedModel importedModel = loadModelAsset(modelPath);
        for (const MapPart& part : m_mapData.parts) {
            if (!importedModel.hasUniqueNode(part.node)) {
                throw std::runtime_error(
                    "part '" + part.id +
                    "' references a missing or ambiguous model node '" +
                    part.node + "'");
            }
        }

        m_camera.setPosition(glm::vec3(m_mapData.startCamera.position.x,
                                       m_mapData.startCamera.position.y,
                                       m_mapData.startCamera.position.z));
        m_camera.setYawPitch(m_mapData.startCamera.yawDegrees,
                             m_mapData.startCamera.pitchDegrees);
        m_camera.setMoveSpeed(m_moveSpeed);

        m_shader =
            std::make_unique<ShaderProgram>(kVertexShader, kFragmentShader);
        m_model = std::make_unique<Model>(std::move(importedModel));
        m_hotspotRenderer =
            std::make_unique<HotspotRenderer>(m_mapData.hotspots);
        m_ui = std::make_unique<ImGuiLayer>();
        m_ui->initialize(glfwGetCurrentContext());
        m_mapLoaded = true;

        VLT_LOG_INFO(
            "Loaded map '%s' (schema %d): %s / %s, %s — %zu viewpoints, "
            "%zu parts, %zu hotspots; imported model '%s'.",
            m_mapData.id.c_str(), m_mapData.schemaVersion,
            m_mapData.metadata.nameVi.c_str(), m_mapData.metadata.nameEn.c_str(),
            m_mapData.metadata.location.c_str(), m_mapData.viewpoints.size(),
            m_mapData.parts.size(), m_mapData.hotspots.size(),
            m_mapData.model.c_str());
        glEnable(GL_DEPTH_TEST);
        VLT_LOG_INFO(
            "Controls: WASD/QE move, Shift speeds up, right mouse looks, "
            "1-9 selects a viewpoint, Esc returns to the menu.");
    } catch (const std::exception& error) {
        m_ui.reset();
        m_hotspotRenderer.reset();
        m_model.reset();
        m_shader.reset();
        VLT_LOG_ERROR("Map '%s' initialization failed: %s", m_mapId.c_str(),
                      error.what());
    }
}

void MapScene::onUnload() {
    VLT_LOG_INFO("Closing map '%s'.", m_mapId.c_str());
    destroyCaptureFramebuffer();
    m_ui.reset();
    m_hotspotRenderer.reset();
    m_model.reset();
    m_shader.reset();
    m_mapLoaded = false;
    m_selectedPartIndex.reset();
    m_selectedHotspotIndex.reset();
}

void MapScene::update(double deltaSeconds, const Input& input) {
    if (input.wasKeyPressed(GLFW_KEY_ESCAPE)) {
        m_sceneManager.requestScene(
            std::make_unique<MainMenuScene>(m_sceneManager, m_assetRoot));
        return;
    }

    if (m_mapLoaded) {
        m_frameTimeMilliseconds = deltaSeconds * 1000.0;
        m_fps = deltaSeconds > 0.0 ? 1.0 / deltaSeconds : 0.0;

        if (input.wasKeyPressed(GLFW_KEY_F11)) {
            captureAllViews("baseline");
        } else if (input.wasKeyPressed(GLFW_KEY_F12)) {
            captureCurrentView("capture");
        }

        if (m_captureAllActive) {
            if (m_captureViewIndex < 4 &&
                m_captureViewIndex < m_mapData.viewpoints.size()) {
                setCameraViewpoint(m_camera,
                                   m_mapData.viewpoints[m_captureViewIndex]);
                m_captureFramePending = true;
            }
            return;
        }
        if (m_captureSinglePending) {
            m_captureFramePending = true;
            return;
        }

        const bool captureMouse =
            m_ui != nullptr && m_ui->wantsMouseCapture();
        m_camera.update(input, deltaSeconds, !captureMouse);
        m_camera.move(m_uiMovement.x, m_uiMovement.y, m_uiMovement.z,
                      deltaSeconds, movementSpeedMultiplier(input));
        for (const MapViewpoint& viewpoint : m_mapData.viewpoints) {
            const int key = GLFW_KEY_1 + viewpoint.key - 1;
            if (input.wasKeyPressed(key)) {
                setCameraViewpoint(m_camera, viewpoint);
                break;
            }
        }
        if (input.wasMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT) &&
            !captureMouse) {
            pickFromCursor(input);
        }
    }
}

void MapScene::pickFromCursor(const Input& input) {
    if (m_model == nullptr) {
        return;
    }

    GLFWwindow* window = glfwGetCurrentContext();
    if (window == nullptr) {
        return;
    }
    int windowWidth = 0;
    int windowHeight = 0;
    glfwGetWindowSize(window, &windowWidth, &windowHeight);
    int viewportValues[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewportValues);
    if (windowWidth <= 0 || windowHeight <= 0 || viewportValues[2] <= 0 ||
        viewportValues[3] <= 0) {
        return;
    }

    const float x = static_cast<float>(
        input.mouseX() * static_cast<double>(viewportValues[2]) / windowWidth);
    const float y = static_cast<float>(
        viewportValues[3] -
        input.mouseY() * static_cast<double>(viewportValues[3]) / windowHeight);
    const glm::vec4 viewport(
        static_cast<float>(viewportValues[0]),
        static_cast<float>(viewportValues[1]),
        static_cast<float>(viewportValues[2]),
        static_cast<float>(viewportValues[3]));
    const glm::mat4 view = m_camera.viewMatrix();
    const glm::mat4 projection = m_camera.projectionMatrix();
    const glm::vec3 nearPoint =
        glm::unProject(glm::vec3(x, y, 0.0f), view, projection, viewport);
    const glm::vec3 farPoint =
        glm::unProject(glm::vec3(x, y, 1.0f), view, projection, viewport);
    const Ray ray{m_camera.position(), glm::normalize(farPoint - nearPoint)};

    const std::optional<ModelHit> modelHit = m_model->pick(ray);
    float nearestDistance =
        modelHit ? modelHit->distance : std::numeric_limits<float>::max();
    std::optional<std::size_t> hotspotHit;
    for (std::size_t index = 0; index < m_mapData.hotspots.size(); ++index) {
        const MapHotspot& hotspot = m_mapData.hotspots[index];
        const std::optional<float> distance = intersectRaySphere(
            ray,
            glm::vec3(hotspot.position.x, hotspot.position.y,
                      hotspot.position.z),
            kHotspotPickRadius);
        if (distance && *distance < nearestDistance) {
            nearestDistance = *distance;
            hotspotHit = index;
        }
    }

    m_selectedPartIndex.reset();
    m_selectedHotspotIndex = hotspotHit;
    if (hotspotHit) {
        const MapHotspot& hotspot = m_mapData.hotspots[*hotspotHit];
        VLT_LOG_INFO("Selected hotspot '%s': %s", hotspot.id.c_str(),
                     hotspot.nameVi.c_str());
        return;
    }

    if (modelHit) {
        for (std::size_t index = 0; index < m_mapData.parts.size(); ++index) {
            if (m_mapData.parts[index].node == modelHit->nodeName) {
                m_selectedPartIndex = index;
                const MapPart& part = m_mapData.parts[index];
                VLT_LOG_INFO("Selected part '%s': %s", part.id.c_str(),
                             part.nameVi.c_str());
                return;
            }
        }
    }
    VLT_LOG_INFO("Selection cleared.");
}

void MapScene::render() {
    int viewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewport);
    if (viewport[2] > 0 && viewport[3] > 0) {
        m_camera.setAspectRatio(static_cast<float>(viewport[2]) /
                                static_cast<float>(viewport[3]));
    }

    const float restoreAspectRatio =
        viewport[2] > 0 && viewport[3] > 0
            ? static_cast<float>(viewport[2]) / static_cast<float>(viewport[3])
            : 16.0f / 9.0f;
    if (m_captureFramePending) {
        capturePendingFrame(restoreAspectRatio);
    }
    renderSceneContents();
}

void MapScene::renderSceneContents() {
    if (!m_mapLoaded) {
        glClearColor(0.35f, 0.05f, 0.05f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        return;
    }

    glClearColor(0.52f, 0.62f, 0.74f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    if (m_shader && m_model) {
        glEnable(GL_DEPTH_TEST);
        const glm::mat4 viewProjection =
            m_camera.projectionMatrix() * m_camera.viewMatrix();
        const glm::vec3 lightDirection =
            glm::normalize(glm::vec3(-0.4f, 1.0f, 0.35f));
        const std::string highlightedNode =
            m_selectedPartIndex
                ? m_mapData.parts[*m_selectedPartIndex].node
                : std::string();
        m_model->draw(*m_shader, viewProjection, m_camera.position(),
                      lightDirection, highlightedNode);
        if (m_hotspotRenderer) {
            m_hotspotRenderer->draw(
                viewProjection,
                m_selectedHotspotIndex.value_or(
                    std::numeric_limits<std::size_t>::max()));
        }
    }
}

void MapScene::captureAllViews(const std::string& prefix) {
    if (!m_mapLoaded || m_mapData.viewpoints.size() < 4) {
        VLT_LOG_ERROR(
            "Cannot capture four viewpoints: map is not loaded or has fewer "
            "than four views.");
        return;
    }
    if (m_captureAllActive || m_captureSinglePending) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }

    std::error_code error;
    const std::filesystem::path outputDirectory =
        m_assetRoot.parent_path() / "docs" / "progress";
    std::filesystem::create_directories(outputDirectory, error);
    if (error) {
        VLT_LOG_ERROR("Cannot create screenshot directory '%s': %s",
                      outputDirectory.string().c_str(), error.message().c_str());
        return;
    }

    m_capturePrefix = prefix;
    m_captureViewIndex = 0;
    m_captureAllActive = true;
    VLT_LOG_INFO("Capturing four views at %dx%d (fixed 16:9).",
                 kCaptureWidth, kCaptureHeight);
}

void MapScene::captureCurrentView(const std::string& name) {
    if (!m_mapLoaded) {
        return;
    }
    if (m_captureAllActive || m_captureSinglePending) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }

    std::error_code error;
    const std::filesystem::path outputDirectory =
        m_assetRoot.parent_path() / "docs" / "progress";
    std::filesystem::create_directories(outputDirectory, error);
    if (error) {
        VLT_LOG_ERROR("Cannot create screenshot directory '%s': %s",
                      outputDirectory.string().c_str(), error.message().c_str());
        return;
    }

    m_captureSingleName = name;
    m_captureSinglePending = true;
    VLT_LOG_INFO("Capturing current view at %dx%d (fixed 16:9).",
                 kCaptureWidth, kCaptureHeight);
}

bool MapScene::ensureCaptureFramebuffer() {
    if (m_captureFramebuffer != 0) {
        return true;
    }

    GLint previousDrawFramebuffer = 0;
    GLint previousReadFramebuffer = 0;
    GLint previousTexture = 0;
    GLint previousRenderbuffer = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDrawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &previousRenderbuffer);

    glGenFramebuffers(1, &m_captureFramebuffer);
    glGenTextures(1, &m_captureColorTexture);
    glGenRenderbuffers(1, &m_captureDepthBuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_captureFramebuffer);

    glBindTexture(GL_TEXTURE_2D, m_captureColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kCaptureWidth, kCaptureHeight, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           m_captureColorTexture, 0);

    glBindRenderbuffer(GL_RENDERBUFFER, m_captureDepthBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, kCaptureWidth,
                          kCaptureHeight);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                              GL_RENDERBUFFER, m_captureDepthBuffer);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,
                      static_cast<GLuint>(previousDrawFramebuffer));
    glBindFramebuffer(GL_READ_FRAMEBUFFER,
                      static_cast<GLuint>(previousReadFramebuffer));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    glBindRenderbuffer(GL_RENDERBUFFER,
                       static_cast<GLuint>(previousRenderbuffer));

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        VLT_LOG_ERROR("Screenshot framebuffer is incomplete (0x%x).",
                      static_cast<unsigned int>(status));
        destroyCaptureFramebuffer();
        return false;
    }
    return true;
}

void MapScene::destroyCaptureFramebuffer() {
    if (m_captureDepthBuffer != 0) {
        glDeleteRenderbuffers(1, &m_captureDepthBuffer);
        m_captureDepthBuffer = 0;
    }
    if (m_captureColorTexture != 0) {
        glDeleteTextures(1, &m_captureColorTexture);
        m_captureColorTexture = 0;
    }
    if (m_captureFramebuffer != 0) {
        glDeleteFramebuffers(1, &m_captureFramebuffer);
        m_captureFramebuffer = 0;
    }
}

void MapScene::capturePendingFrame(float restoreAspectRatio) {
    if (!ensureCaptureFramebuffer()) {
        m_captureAllActive = false;
        m_captureSinglePending = false;
        m_captureFramePending = false;
        return;
    }

    GLint previousDrawFramebuffer = 0;
    GLint previousReadFramebuffer = 0;
    GLint previousViewport[4] = {0, 0, 0, 0};
    GLint previousPackAlignment = 4;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDrawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
    glGetIntegerv(GL_VIEWPORT, previousViewport);
    glGetIntegerv(GL_PACK_ALIGNMENT, &previousPackAlignment);

    glBindFramebuffer(GL_FRAMEBUFFER, m_captureFramebuffer);
    glViewport(0, 0, kCaptureWidth, kCaptureHeight);
    m_camera.setAspectRatio(static_cast<float>(kCaptureWidth) /
                            static_cast<float>(kCaptureHeight));
    renderSceneContents();

    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kCaptureWidth) *
        static_cast<std::size_t>(kCaptureHeight) * 4);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, kCaptureWidth, kCaptureHeight, GL_RGBA,
                 GL_UNSIGNED_BYTE, pixels.data());

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,
                      static_cast<GLuint>(previousDrawFramebuffer));
    glBindFramebuffer(GL_READ_FRAMEBUFFER,
                      static_cast<GLuint>(previousReadFramebuffer));
    glViewport(previousViewport[0], previousViewport[1], previousViewport[2],
               previousViewport[3]);
    glPixelStorei(GL_PACK_ALIGNMENT, previousPackAlignment);
    m_camera.setAspectRatio(restoreAspectRatio);

    std::string filename;
    if (m_captureAllActive) {
        filename = m_capturePrefix + "_view" +
                   std::to_string(m_captureViewIndex + 1) + ".png";
    } else {
        filename = m_captureSingleName + ".png";
    }
    if (!saveCapture(filename, pixels)) {
        VLT_LOG_ERROR("Failed to write screenshot '%s'.", filename.c_str());
        m_captureAllActive = false;
        m_captureSinglePending = false;
        m_captureFramePending = false;
        return;
    }
    VLT_LOG_INFO("Saved screenshot '%s' (%dx%d).", filename.c_str(),
                 kCaptureWidth, kCaptureHeight);

    m_captureFramePending = false;
    if (m_captureAllActive) {
        ++m_captureViewIndex;
        if (m_captureViewIndex >= 4) {
            m_captureAllActive = false;
            VLT_LOG_INFO("Four-view screenshot capture complete.");
        }
    } else {
        m_captureSinglePending = false;
    }
}

bool MapScene::saveCapture(
    const std::string& filename,
    const std::vector<std::uint8_t>& pixels) const {
    const std::filesystem::path path =
        m_assetRoot.parent_path() / "docs" / "progress" / filename;
    if (!writePng(path, kCaptureWidth, kCaptureHeight, pixels)) {
        return false;
    }
    return true;
}

void MapScene::renderUI() {
    if (!m_mapLoaded || m_ui == nullptr) {
        return;
    }

    m_uiMovement = glm::vec3(0.0f);
    m_ui->newFrame();
    const std::string windowTitle =
        "THAM QUAN  |  " + m_mapData.metadata.nameVi;
    ImGui::SetNextWindowPos(ImVec2(14.0f, 14.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(390.0f, 650.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.96f);
    ImGui::Begin(windowTitle.c_str());

    ImGui::TextColored(ImVec4(0.38f, 0.82f, 0.77f, 1.0f),
                       "CẨM NANG THAM QUAN");
    ImGui::TextWrapped("%s", m_mapData.metadata.nameVi.c_str());
    ImGui::TextDisabled("%s  ·  %s", m_mapData.metadata.nameEn.c_str(),
                        m_mapData.metadata.location.c_str());
    if (!m_mapData.metadata.description.empty()) {
        ImGui::TextWrapped("%s", m_mapData.metadata.description.c_str());
    }
    ImGui::Separator();

    ImGui::Text("FPS: %.1f  |  Frame time: %.2f ms", m_fps,
                m_frameTimeMilliseconds);
    ImGui::Text("Tổng tam giác: %zu",
                m_model != nullptr ? m_model->triangleCount() : 0);
    if (m_model != nullptr) {
        for (const auto& nodeCount : m_model->triangleCountsByNode()) {
            ImGui::Text("%s: %zu tam giác", nodeCount.first.c_str(),
                        nodeCount.second);
        }
    }
    if (ImGui::Button("Chụp 4 góc chuẩn (F11)")) {
        captureAllViews("baseline");
    }
    ImGui::TextDisabled("F12: chụp góc hiện tại; ảnh bỏ qua ImGui.");
    ImGui::Separator();

    m_uiMovement = drawMovementControls(m_moveSpeed);
    m_camera.setMoveSpeed(m_moveSpeed);
    ImGui::TextDisabled(
        "Chuột phải: xoay nhìn | Cuộn: zoom | WASD/QE: di chuyển");

    if (ImGui::CollapsingHeader("GÓC NHÌN", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (std::size_t index = 0; index < m_mapData.viewpoints.size();
             ++index) {
            const MapViewpoint& viewpoint = m_mapData.viewpoints[index];
            ImGui::PushID(viewpoint.key);
            if (ImGui::Button(viewpoint.nameVi.c_str(),
                              ImVec2(ImGui::GetContentRegionAvail().x, 30.0f))) {
                setCameraViewpoint(m_camera, viewpoint);
            }
            ImGui::PopID();
        }
        ImGui::TextDisabled("Phím 1–9 cũng chọn nhanh góc nhìn.");
    }

    if (ImGui::CollapsingHeader("THÔNG TIN CÔNG TRÌNH",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        for (const MapFact& fact : m_mapData.metadata.facts) {
            ImGui::TextColored(ImVec4(0.54f, 0.77f, 0.86f, 1.0f), "%s",
                               fact.label.c_str());
            ImGui::SameLine();
            ImGui::TextWrapped("%s", fact.value.c_str());
            ImGui::Spacing();
        }
    }

    if (m_selectedHotspotIndex) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.36f, 1.0f),
                           "ĐANG KHÁM PHÁ");
    }
    if (m_selectedHotspotIndex) {
        const MapHotspot& hotspot =
            m_mapData.hotspots[*m_selectedHotspotIndex];
        ImGui::Text("%s", hotspot.nameVi.c_str());
        ImGui::TextWrapped("%s", hotspot.description.c_str());
    }

    if (!m_mapData.hotspots.empty() &&
        ImGui::CollapsingHeader("ĐIỂM THAM QUAN",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        for (std::size_t index = 0; index < m_mapData.hotspots.size(); ++index) {
            const MapHotspot& hotspot = m_mapData.hotspots[index];
            ImGui::PushID(hotspot.id.c_str());
            if (ImGui::Selectable(
                    hotspot.nameVi.c_str(),
                    m_selectedHotspotIndex &&
                        *m_selectedHotspotIndex == index)) {
                m_selectedHotspotIndex = index;
                m_selectedPartIndex.reset();
            }
            ImGui::PopID();
        }
    }
    ImGui::End();
    m_ui->render();
}

}  // namespace vlt
