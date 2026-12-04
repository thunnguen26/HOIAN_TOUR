#include "scenes/MapScene.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <chrono>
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
#include "graphics/DirectionalShadowMap.h"
#include "graphics/HotspotRenderer.h"
#include "graphics/ImageWriter.h"
#include "graphics/MapShaderSources.h"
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

constexpr float kHotspotPickRadius = 4.0f;
constexpr int kCaptureWidth = 1600;
constexpr int kCaptureHeight = 900;
constexpr glm::vec3 kShadowRegionCenter(0.0f, 0.0f, 0.0f);
constexpr glm::vec3 kSunColor(1.0f, 0.85f, 0.65f);
constexpr glm::vec3 kSkyTopColor(0.025f, 0.075f, 0.24f);
constexpr glm::vec3 kSkyHorizonColor(0.62f, 0.39f, 0.22f);
constexpr glm::vec3 kAmbientSkyColor(0.22f, 0.30f, 0.43f);
constexpr glm::vec3 kAmbientGroundColor(0.34f, 0.22f, 0.12f);

// Luu va khoi phuc dung cac trang thai OpenGL ma pass luoi mau thay doi, de
// khong ro ri sang hotspot, ImGui hoac frame ke tiep.
class GlStateSnapshot {
public:
    GlStateSnapshot() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &m_program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &m_vertexArray);
        glGetIntegerv(GL_DEPTH_FUNC, &m_depthFunc);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &m_depthMask);
        glGetBooleanv(GL_COLOR_WRITEMASK, m_colorMask);
        glGetIntegerv(GL_BLEND_SRC_RGB, &m_blendSrcRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &m_blendDstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &m_blendSrcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &m_blendDstAlpha);
        m_depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
        m_blendEnabled = glIsEnabled(GL_BLEND);
    }

    ~GlStateSnapshot() {
        glBindVertexArray(static_cast<GLuint>(m_vertexArray));
        glUseProgram(static_cast<GLuint>(m_program));
        glDepthFunc(static_cast<GLenum>(m_depthFunc));
        glDepthMask(m_depthMask);
        glColorMask(m_colorMask[0], m_colorMask[1], m_colorMask[2],
                    m_colorMask[3]);
        glBlendFuncSeparate(static_cast<GLenum>(m_blendSrcRgb),
                            static_cast<GLenum>(m_blendDstRgb),
                            static_cast<GLenum>(m_blendSrcAlpha),
                            static_cast<GLenum>(m_blendDstAlpha));
        if (m_depthTestEnabled == GL_TRUE) {
            glEnable(GL_DEPTH_TEST);
        } else {
            glDisable(GL_DEPTH_TEST);
        }
        if (m_blendEnabled == GL_TRUE) {
            glEnable(GL_BLEND);
        } else {
            glDisable(GL_BLEND);
        }
    }

    GlStateSnapshot(const GlStateSnapshot&) = delete;
    GlStateSnapshot& operator=(const GlStateSnapshot&) = delete;

private:
    GLint m_program = 0;
    GLint m_vertexArray = 0;
    GLint m_depthFunc = GL_LESS;
    GLboolean m_depthMask = GL_TRUE;
    GLboolean m_colorMask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    GLint m_blendSrcRgb = GL_ONE;
    GLint m_blendDstRgb = GL_ZERO;
    GLint m_blendSrcAlpha = GL_ONE;
    GLint m_blendDstAlpha = GL_ZERO;
    GLboolean m_depthTestEnabled = GL_TRUE;
    GLboolean m_blendEnabled = GL_FALSE;
};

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

        const std::string sceneFragment =
            shader_sources::composeFragmentShader(
                shader_sources::kSceneFragmentDeclarations,
                shader_sources::kSceneFragmentMain);
        const std::string skyFragment =
            shader_sources::composeFragmentShader(
                shader_sources::kSkyFragmentDeclarations,
                shader_sources::kSkyFragmentMain);
        m_shader = std::make_unique<ShaderProgram>(
            shader_sources::kSceneVertex, sceneFragment.c_str());
        m_depthShader = std::make_unique<ShaderProgram>(
            shader_sources::kDepthVertex, shader_sources::kDepthFragment);
        m_skyShader = std::make_unique<ShaderProgram>(
            shader_sources::kSkyVertex, skyFragment.c_str());
        m_shadowDepthDebugShader = std::make_unique<ShaderProgram>(
            shader_sources::kSkyVertex,
            shader_sources::kShadowDepthDebugFragment);
        const std::string wireframeFragment =
            shader_sources::composeFragmentShader(
                shader_sources::kWireframeFragmentDeclarations,
                shader_sources::kWireframeFragmentMain);
        m_wireframeShader = std::make_unique<ShaderProgram>(
            shader_sources::kWireframeVertex,
            wireframeFragment.c_str());
        m_wireframeDepthShader = std::make_unique<ShaderProgram>(
            shader_sources::kWireframeVertex,
            shader_sources::kWireframeDepthFragment);
        m_triangleDebugShader = std::make_unique<ShaderProgram>(
            shader_sources::kWireframeVertex,
            shader_sources::kTriangleDebugFragment);
        m_model = std::make_unique<Model>(std::move(importedModel));
        m_shadowMap = std::make_unique<DirectionalShadowMap>();
        if (!m_shadowMap->initialize(2048)) {
            throw std::runtime_error(
                "failed to initialize the 2048x2048 shadow map");
        }
        glGenVertexArrays(1, &m_skyVertexArray);
        if (m_skyVertexArray == 0) {
            throw std::runtime_error("failed to create the sky vertex array");
        }
        m_hotspotRenderer =
            std::make_unique<HotspotRenderer>(m_mapData.hotspots);
        m_ui = std::make_unique<ImGuiLayer>();
        m_ui->initialize(glfwGetCurrentContext());
        glDisable(GL_FRAMEBUFFER_SRGB);
        m_shader->use();
        m_shader->setInt("uShadowMap", 0);
        m_mapLoaded = true;
        logShadowConfiguration();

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
        m_shadowMap.reset();
        m_model.reset();
        m_shader.reset();
        m_depthShader.reset();
        m_skyShader.reset();
        m_shadowDepthDebugShader.reset();
        m_wireframeShader.reset();
        m_wireframeDepthShader.reset();
        m_triangleDebugShader.reset();
        if (m_skyVertexArray != 0) {
            glDeleteVertexArrays(1, &m_skyVertexArray);
            m_skyVertexArray = 0;
        }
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
    m_shadowMap.reset();
    m_shader.reset();
    m_depthShader.reset();
    m_skyShader.reset();
    m_shadowDepthDebugShader.reset();
    m_wireframeShader.reset();
    m_wireframeDepthShader.reset();
    m_triangleDebugShader.reset();
    if (m_skyVertexArray != 0) {
        glDeleteVertexArrays(1, &m_skyVertexArray);
        m_skyVertexArray = 0;
    }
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
        const auto now = std::chrono::steady_clock::now();
        if (m_fpsSampleStart.time_since_epoch().count() == 0) {
            m_fpsSampleStart = now;
        }
        ++m_fpsSampleFrameCount;
        const double sampleDuration =
            std::chrono::duration<double>(now - m_fpsSampleStart).count();
        if (sampleDuration >= 3.0) {
            m_fps = static_cast<double>(m_fpsSampleFrameCount) /
                    sampleDuration;
            m_fpsSampleStart = now;
            m_fpsSampleFrameCount = 0;
            VLT_LOG_INFO(
                "FPS sample: %.1f fps | %.2f ms/frame (3 s window, vật liệu "
                "%s).",
                m_fps, m_frameTimeMilliseconds,
                m_materialQuality == 0 ? "Thấp" : "Cao");
        }

        if (input.wasKeyPressed(GLFW_KEY_F11)) {
            captureAllViews("baseline");
        } else if (input.wasKeyPressed(GLFW_KEY_F12)) {
            captureCurrentView("capture");
        } else if (input.wasKeyPressed(GLFW_KEY_F10)) {
            captureAllViews("phase1b");
        } else if (input.wasKeyPressed(GLFW_KEY_0)) {
            // Phase 2 adds the reference-elevation viewpoint, so the capture
            // set grows to five views.
            const std::size_t available = m_mapData.viewpoints.size();
            captureAllViews("phase2", available < 5 ? available : 5);
        } else if (input.wasKeyPressed(GLFW_KEY_P)) {
            captureDiagnosticView(0, 4, "phase2_before_view5");
        } else if (input.wasKeyPressed(GLFW_KEY_F9)) {
            captureSunElevation(15.0f, "phase1_view1_low");
        } else if (input.wasKeyPressed(GLFW_KEY_F8)) {
            captureSunElevation(60.0f, "phase1_view1_high");
        } else if (input.wasKeyPressed(GLFW_KEY_F7)) {
            captureShadowFactorDebug(1, "phase1b_shadow_factor_view2");
        } else if (input.wasKeyPressed(GLFW_KEY_F6)) {
            captureDiagnosticView(
                1, 0, "phase1b_direct_shadow_az270_view1", 270.0f);
        } else if (input.wasKeyPressed(GLFW_KEY_F5)) {
            captureDiagnosticView(
                1, 0, "phase1b_direct_shadow_az90_view1", 90.0f);
        } else if (input.wasKeyPressed(GLFW_KEY_F4)) {
            captureDiagnosticView(
                1, 0, "phase1b_direct_shadow_az0_view1", 0.0f);
        } else if (input.wasKeyPressed(GLFW_KEY_F3) &&
                   m_shadowMap != nullptr) {
            const int requestedResolution =
                m_shadowMap->resolution() == 2048 ? 4096 : 2048;
            if (m_shadowMap->setResolution(requestedResolution)) {
                m_shadowMapDirty = true;
                logShadowConfiguration();
                resetFpsSampler();
            } else {
                VLT_LOG_ERROR("Could not switch shadow map to %dx%d.",
                              requestedResolution, requestedResolution);
            }
        } else if (input.wasKeyPressed(GLFW_KEY_F2) &&
                   m_shadowMap != nullptr) {
            m_shadowsEnabled = true;
            m_skyEnabled = true;
            m_fogEnabled = true;
            m_debugMode = 0;
            m_sunAzimuthDegrees = 0.0f;
            m_sunElevationDegrees = 35.0f;
            m_sunIntensity = 1.5f;
            m_shadowBias = 1.0f;
            m_pcfRadius = 1;
            m_shadowRegionRadius = 45.0f;
            if (m_shadowMap->resolution() != 2048 &&
                !m_shadowMap->setResolution(2048)) {
                VLT_LOG_ERROR("Could not switch shadow map to 2048x2048.");
            }
            if (!m_mapData.viewpoints.empty()) {
                setCameraViewpoint(m_camera, m_mapData.viewpoints[0]);
            }
            m_shadowMapDirty = true;
            logShadowConfiguration();
            resetFpsSampler();
        } else if (input.wasKeyPressed(GLFW_KEY_F1)) {
            m_shadowsEnabled = false;
            m_skyEnabled = false;
            m_fogEnabled = false;
            m_debugMode = 0;
            resetFpsSampler();
        } else if (input.wasKeyPressed(GLFW_KEY_G)) {
            captureDiagnosticView(2, 0, "phase1b_ambient_view1");
        } else if (input.wasKeyPressed(GLFW_KEY_H)) {
            captureShadowFactorDebug(2, "phase1b_shadow_factor_view3");
        } else if (input.wasKeyPressed(GLFW_KEY_J)) {
            captureDiagnosticView(4, 1, "phase1b_shadow_depth_view2");
        } else if (input.wasKeyPressed(GLFW_KEY_M)) {
            captureMaterialComparison();
        } else if (input.wasKeyPressed(GLFW_KEY_K)) {
            m_materialQuality = m_materialQuality == 0 ? 1 : 0;
            resetFpsSampler();
            VLT_LOG_INFO("Chất lượng vật liệu: %s (phím K).",
                         m_materialQuality == 0 ? "Thấp" : "Cao");
        } else if (input.wasKeyPressed(GLFW_KEY_O)) {
            // O chi bat/tat overlay debug: khong chup anh, khong doi camera.
            m_triangleDebugEnabled = !m_triangleDebugEnabled;
            resetFpsSampler();
            VLT_LOG_INFO("Debug tất cả cạnh tam giác: %s (phím O).",
                         m_triangleDebugEnabled ? "BẬT" : "TẮT");
        } else if (input.wasKeyPressed(GLFW_KEY_L)) {
            m_wireframeMode = (m_wireframeMode + 1) % 3;
            resetFpsSampler();
            static constexpr const char* kWireframeLabels[] = {
                "Tắt", "Chỉ lưới màu", "Bề mặt + lưới màu"};
            VLT_LOG_INFO("Chế độ lưới màu: %s (phím L).",
                         kWireframeLabels[m_wireframeMode]);
        }

        // Ba anh doi chieu che do luoi mau o cung camera (view 1).
        if (m_wireframeCaptureActive && !m_captureSinglePending &&
            !m_captureAllActive && !m_materialCaptureActive) {
            if (m_wireframeCaptureStep >= 3) {
                m_wireframeCaptureActive = false;
                m_wireframeMode = m_wireframeModeBeforeCapture;
            } else {
                // Ten moi de khong ghi de bo anh wireframe_*.png truoc do.
                static constexpr const char* kNames[3] = {
                    "wireframe_dark_off", "wireframe_dark_only",
                    "wireframe_dark_overlay"};
                m_wireframeMode = m_wireframeCaptureStep;
                setCameraViewpoint(m_camera, m_mapData.viewpoints[0]);
                captureCurrentView(kNames[m_wireframeCaptureStep]);
                ++m_wireframeCaptureStep;
            }
        }

        // Bon anh doi chieu bat/tat vat lieu o cung camera (view 1 va view 5).
        if (m_materialCaptureActive && !m_captureSinglePending) {
            if (m_materialCaptureStep >= 4) {
                m_materialCaptureActive = false;
            } else {
                const bool enabled = m_materialCaptureStep % 2 == 0;
                const std::size_t viewpointIndex =
                    m_materialCaptureStep < 2 ? 0 : 4;
                const char* state = enabled ? "on" : "off";
                const int viewNumber = m_materialCaptureStep < 2 ? 1 : 5;
                m_proceduralEnabled = enabled;
                setCameraViewpoint(m_camera,
                                   m_mapData.viewpoints[viewpointIndex]);
                captureCurrentView("phase3_" + std::string(state) +
                                   "_view" + std::to_string(viewNumber));
                ++m_materialCaptureStep;
            }
        }

        // Anh doi chieu overlay debug tam giac: chi do nut trong ImGui kich
        // hoạt (không gắn với phím O), chụp tuần tự qua các frame, mỗi lần chỉ
        // yêu cầu một lần chụp để readback không chồng nhau.
        if (m_triangleDebugCaptureActive && !m_captureSinglePending &&
            !m_captureFramePending && !m_captureAllActive &&
            !m_materialCaptureActive && !m_wireframeCaptureActive) {
            if (m_triangleDebugCaptureStep == 0) {
                setCameraViewpoint(m_camera, m_mapData.viewpoints[0]);
                m_triangleDebugEnabled = false;
                captureCurrentView("triangle_debug_palette_off");
                ++m_triangleDebugCaptureStep;
            } else if (m_triangleDebugCaptureStep == 1) {
                m_triangleDebugEnabled = true;
                captureCurrentView("triangle_debug_palette_on");
                ++m_triangleDebugCaptureStep;
            } else {
                m_triangleDebugEnabled = m_triangleDebugBeforeCapture;
                m_camera.setPosition(m_triangleDebugCameraPosition);
                m_camera.setYawPitch(m_triangleDebugCameraYaw,
                                     m_triangleDebugCameraPitch);
                m_triangleDebugCaptureActive = false;
                m_triangleDebugCaptureStep = 0;
                VLT_LOG_INFO(
                    "Triangle debug capture complete; checkbox and camera "
                    "restored.");
            }
        }

        if (m_captureAllActive) {
            if (m_captureViewIndex < m_captureViewCount &&
                m_captureViewIndex < m_mapData.viewpoints.size()) {
                setCameraViewpoint(m_camera,
                                   m_mapData.viewpoints[m_captureViewIndex]);
                resetFpsSampler();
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
                resetFpsSampler();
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
    if (m_mapLoaded && m_model != nullptr && m_shadowMap != nullptr &&
        m_depthShader != nullptr &&
        (m_shadowsEnabled || m_debugMode == 4)) {
        if (m_renderedShadowAzimuthDegrees != m_sunAzimuthDegrees ||
            m_renderedShadowElevationDegrees != m_sunElevationDegrees ||
            m_renderedShadowRegionRadius != m_shadowRegionRadius ||
            m_renderedShadowResolution != m_shadowMap->resolution()) {
            m_shadowMapDirty = true;
        }
        if (m_shadowMapDirty) {
            renderShadowPass(sunDirection());
        }
    }
    if (m_captureFramePending) {
        capturePendingFrame(restoreAspectRatio);
    }
    renderSceneContents();
}

void MapScene::renderShadowPass(const glm::vec3& directionToLight) {
    const auto startTime = std::chrono::steady_clock::now();
    m_lightSpaceMatrix = m_shadowMap->lightSpaceMatrix(
        kShadowRegionCenter, directionToLight, m_shadowRegionRadius);

    GLint previousDrawFramebuffer = 0;
    GLint previousReadFramebuffer = 0;
    GLint previousViewport[4] = {0, 0, 0, 0};
    GLboolean previousDepthMask = GL_TRUE;
    const GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDrawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
    glGetIntegerv(GL_VIEWPORT, previousViewport);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);

    m_shadowMap->bindForWriting();
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glClear(GL_DEPTH_BUFFER_BIT);
    m_depthShader->use();
    m_depthShader->setVec3("uShadowRegionCenter", kShadowRegionCenter);
    m_depthShader->setFloat("uShadowRegionRadius", m_shadowRegionRadius);
    m_model->drawDepth(*m_depthShader, m_lightSpaceMatrix, "ENV_Water");

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,
                      static_cast<GLuint>(previousDrawFramebuffer));
    glBindFramebuffer(GL_READ_FRAMEBUFFER,
                      static_cast<GLuint>(previousReadFramebuffer));
    glViewport(previousViewport[0], previousViewport[1], previousViewport[2],
               previousViewport[3]);
    glDepthMask(previousDepthMask);
    if (depthTestEnabled == GL_TRUE) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    if (cullFaceEnabled == GL_TRUE) {
        glEnable(GL_CULL_FACE);
    } else {
        glDisable(GL_CULL_FACE);
    }

    m_shadowMapDirty = false;
    m_renderedShadowAzimuthDegrees = m_sunAzimuthDegrees;
    m_renderedShadowElevationDegrees = m_sunElevationDegrees;
    m_renderedShadowRegionRadius = m_shadowRegionRadius;
    m_renderedShadowResolution = m_shadowMap->resolution();
    const double renderTimeMilliseconds =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - startTime)
            .count();
    VLT_LOG_INFO(
        "Shadow map redrawn: %dx%d, sphere radius=%.1f m, sun=(%.1f°, "
        "%.1f°), depth pass %.2f ms.",
        m_shadowMap->resolution(), m_shadowMap->resolution(),
        m_shadowRegionRadius, m_sunAzimuthDegrees, m_sunElevationDegrees,
        renderTimeMilliseconds);
}

void MapScene::renderSkyPass(const glm::mat4& inverseViewProjection,
                             const glm::vec3& directionToLight) {
    if (m_skyShader == nullptr || m_skyVertexArray == 0) {
        return;
    }

    const GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean previousDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    m_skyShader->use();
    m_skyShader->setMat4("uInverseViewProjection", inverseViewProjection);
    m_skyShader->setVec3("uCameraPosition", m_camera.position());
    m_skyShader->setVec3("uSunDirection", directionToLight);
    m_skyShader->setVec3("uSunColor", kSunColor);
    m_skyShader->setFloat("uSunIntensity", m_sunIntensity);
    m_skyShader->setVec3("uSkyTopColor", kSkyTopColor);
    m_skyShader->setVec3("uSkyHorizonColor", kSkyHorizonColor);
    m_skyShader->setFloat("uExposure", m_exposure);
    m_skyShader->setInt("uToneMappingEnabled",
                        m_toneMappingEnabled ? 1 : 0);
    glBindVertexArray(m_skyVertexArray);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glDepthMask(previousDepthMask);
    if (depthTestEnabled == GL_TRUE) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
}

void MapScene::renderSceneContents() {
    if (!m_mapLoaded) {
        glClearColor(0.35f, 0.05f, 0.05f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        return;
    }

    const bool wireframeOnly =
        m_wireframeMode == 1 && m_debugMode == 0;
    if (wireframeOnly) {
        // Che do kiem tra mesh: thay sky gradient sang bang nen toi dong nhat
        // de duong luoi mau tuong phan ro.
        glClearColor(0.035f, 0.045f, 0.065f, 1.0f);
    } else {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    }
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    if (m_debugMode == 4) {
        renderShadowDepthDebug();
        return;
    }

    if (m_shader && m_model) {
        glEnable(GL_DEPTH_TEST);
        const glm::mat4 viewProjection =
            m_camera.projectionMatrix() * m_camera.viewMatrix();
        const glm::vec3 lightDirection = sunDirection();
        if (m_skyEnabled && m_debugMode == 0 && !wireframeOnly) {
            renderSkyPass(glm::inverse(viewProjection), lightDirection);
        }

        if (wireframeOnly) {
            // Chi luoi mau: depth-only pre-pass ghi depth hinh hoc de che cac
            // canh khuat, sau do ve GL_LINES khong ghi depth.
            renderWireframeDepthPrepass(viewProjection);
            renderWireframePass(viewProjection);
        } else {
            m_shader->use();
            m_shader->setVec3("uSunColor", kSunColor);
            m_shader->setFloat("uSunIntensity", m_sunIntensity);
            m_shader->setVec3("uAmbientSkyColor", kAmbientSkyColor);
            m_shader->setVec3("uAmbientGroundColor", kAmbientGroundColor);
            m_shader->setMat4("uLightSpaceMatrix", m_lightSpaceMatrix);
            m_shader->setVec3("uShadowRegionCenter", kShadowRegionCenter);
            m_shader->setFloat("uShadowRegionRadius", m_shadowRegionRadius);
            const int shadowResolution =
                m_shadowMap != nullptr ? m_shadowMap->resolution() : 0;
            m_shader->setFloat(
                "uShadowTexelSize",
                shadowResolution > 0
                    ? 1.0f / static_cast<float>(shadowResolution)
                    : 0.0f);
            m_shader->setFloat(
                "uShadowTexelWorldSize",
                m_shadowMap != nullptr
                    ? m_shadowMap->texelWorldSize(m_shadowRegionRadius)
                    : 0.0f);
            m_shader->setFloat("uShadowBias", m_shadowBias);
            m_shader->setInt("uPcfRadius", m_pcfRadius);
            m_shader->setInt("uShadowEnabled",
                             m_shadowsEnabled && m_shadowMap != nullptr ? 1 : 0);
            m_shader->setInt("uDebugMode", m_debugMode);
            m_shader->setInt("uFogEnabled", m_fogEnabled ? 1 : 0);
            m_shader->setFloat("uFogDensity", m_fogDensity);
            m_shader->setVec3("uFogColor", kSkyHorizonColor);
            m_shader->setFloat("uExposure", m_exposure);
            m_shader->setInt("uToneMappingEnabled",
                             m_toneMappingEnabled ? 1 : 0);

            GLint previousActiveTexture = GL_TEXTURE0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
            glActiveTexture(GL_TEXTURE0);
            GLint previousTexture = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
            if (m_shadowMap != nullptr) {
                m_shadowMap->bindTexture(0);
            }
            const std::string highlightedNode =
                m_selectedPartIndex
                    ? m_mapData.parts[*m_selectedPartIndex].node
                    : std::string();
            MaterialSettings materials;
            materials.enabled = m_proceduralEnabled;
            materials.mossAmount = m_mossAmount;
            materials.redWallBloom = m_redWallBloom;
            materials.archStain = m_archStain;
            materials.bumpStrength = m_bumpStrength;
            materials.rubbleContrast = m_rubbleContrast;
            materials.quality = m_materialQuality;
            m_model->draw(*m_shader, viewProjection, m_camera.position(),
                          lightDirection, highlightedNode, materials);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
            glActiveTexture(static_cast<GLenum>(previousActiveTexture));
        }
        if (!wireframeOnly && m_wireframeMode == 2 && m_debugMode == 0) {
            // Be mat + luoi mau: be mat ve binh thuong, sau do phu canh len
            // tren (depth test LEQUAL, khong ghi depth, alpha blending).
            renderWireframePass(viewProjection);
        }
        if (m_triangleDebugEnabled && m_debugMode == 0) {
            // Overlay debug ve sau pass be mat/luoi mau, truoc hotspot; depth
            // test giu nguyen nen canh bi vat the che van bi che.
            renderTriangleDebugPass(viewProjection);
        }
        if (m_hotspotRenderer && m_debugMode == 0 && !wireframeOnly) {
            m_hotspotRenderer->draw(
                viewProjection,
                m_selectedHotspotIndex.value_or(
                    std::numeric_limits<std::size_t>::max()));
        }
    }
}

void MapScene::renderWireframeDepthPrepass(const glm::mat4& viewProjection) {
    if (m_wireframeDepthShader == nullptr || m_model == nullptr) {
        return;
    }
    const GlStateSnapshot state;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    m_model->drawDepthView(*m_wireframeDepthShader, viewProjection);
    glBindVertexArray(0);
}

void MapScene::renderWireframePass(const glm::mat4& viewProjection) {
    if (m_wireframeShader == nullptr || m_model == nullptr) {
        return;
    }
    const GlStateSnapshot state;
    glEnable(GL_DEPTH_TEST);
    // LEQUAL voi dung hinh hoc: fragment canh nam cung mat phang voi be mat
    // nen depth bang nhau van qua. Khong dung polygon offset (khong ap dung
    // cho GL_LINES) va khong day depth cua pass be mat.
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    m_wireframeShader->use();
    if (!m_lineWidthRangeLogged) {
        GLfloat lineWidthRange[2] = {1.0f, 1.0f};
        glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, lineWidthRange);
        VLT_LOG_INFO("Wireframe GL_LINES width range: %.1f..%.1f",
                     static_cast<double>(lineWidthRange[0]),
                     static_cast<double>(lineWidthRange[1]));
        m_maxAliasedLineWidth = lineWidthRange[1];
        m_lineWidthRangeLogged = true;
    }
    // Chi o che do kiem tra mesh moi lam day net; khong dung line width lon
    // hon gioi han driver bao cao (nhieu driver core chi ho tro 1 px).
    GLfloat previousLineWidth = 1.0f;
    glGetFloatv(GL_LINE_WIDTH, &previousLineWidth);
    if (m_wireframeMode == 1 && m_maxAliasedLineWidth > 1.0f) {
        glLineWidth(m_maxAliasedLineWidth < 2.0f ? m_maxAliasedLineWidth
                                                 : 2.0f);
    }
    m_wireframeShader->setFloat("uWireframeOpacity", m_wireframeOpacity);
    m_wireframeShader->setInt("uWireframeVivid",
                              m_wireframeMode == 1 ? 1 : 0);
    m_wireframeShader->setFloat("uExposure", m_exposure);
    m_wireframeShader->setInt("uToneMappingEnabled",
                              m_toneMappingEnabled ? 1 : 0);
    m_model->drawWireframe(*m_wireframeShader, viewProjection);
    glBindVertexArray(0);
    glLineWidth(previousLineWidth);
}

void MapScene::renderTriangleDebugPass(const glm::mat4& viewProjection) {
    if (m_triangleDebugShader == nullptr || m_model == nullptr) {
        return;
    }
    // GlStateSnapshot luu: program, VAO, depth func/mask, color mask, blend
    // func/bat-tat, depth test. Line width nam ngoai snapshot nen tu luu va
    // khoi phuc o day; pass nay khong doi texture/cull face.
    const GlStateSnapshot state;
    GLfloat previousLineWidth = 1.0f;
    glGetFloatv(GL_LINE_WIDTH, &previousLineWidth);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    // Lay gioi han line width cua driver mot lan (dung chung co voi pass luoi
    // mau): nhieu driver core chi ho tro 1 px, khi do giu 1 px va log ro.
    if (!m_lineWidthRangeLogged) {
        GLfloat lineWidthRange[2] = {1.0f, 1.0f};
        glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, lineWidthRange);
        VLT_LOG_INFO("Triangle debug GL_LINES width range: %.1f..%.1f",
                     static_cast<double>(lineWidthRange[0]),
                     static_cast<double>(lineWidthRange[1]));
        m_maxAliasedLineWidth = lineWidthRange[1];
        m_lineWidthRangeLogged = true;
    }
    if (!m_triangleDebugLineWidthLogged) {
        const GLfloat targetWidth =
            m_maxAliasedLineWidth < 2.0f ? m_maxAliasedLineWidth : 2.0f;
        m_triangleDebugLineWidth = targetWidth < 1.0f ? 1.0f : targetWidth;
        m_triangleDebugLineWidthLogged = true;
        VLT_LOG_INFO("Triangle debug line width: %.1f px (driver max %.1f).",
                     static_cast<double>(m_triangleDebugLineWidth),
                     static_cast<double>(m_maxAliasedLineWidth));
    }
    glLineWidth(m_triangleDebugLineWidth);
    m_model->drawTriangleDebug(*m_triangleDebugShader, viewProjection);
    glBindVertexArray(0);
    glLineWidth(previousLineWidth);
}

void MapScene::renderShadowDepthDebug() {
    if (m_shadowDepthDebugShader == nullptr || m_shadowMap == nullptr ||
        m_skyVertexArray == 0) {
        return;
    }

    GLint previousActiveTexture = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
    glActiveTexture(GL_TEXTURE0);
    GLint previousTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    m_shadowMap->bindTexture(0);
    GLint previousCompareMode = GL_COMPARE_REF_TO_TEXTURE;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE,
                        &previousCompareMode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);

    const GLboolean depthTestEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean previousDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    m_shadowDepthDebugShader->use();
    m_shadowDepthDebugShader->setInt("uShadowDepth", 0);
    glBindVertexArray(m_skyVertexArray);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDepthMask(previousDepthMask);
    if (depthTestEnabled == GL_TRUE) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE,
                    previousCompareMode);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    glActiveTexture(static_cast<GLenum>(previousActiveTexture));
}

void MapScene::resetFpsSampler() {
    m_fps = 0.0;
    m_fpsSampleStart = std::chrono::steady_clock::now();
    m_fpsSampleFrameCount = 0;
}

void MapScene::captureAllViews(const std::string& prefix,
                               std::size_t viewCount) {
    if (!m_mapLoaded || m_mapData.viewpoints.size() < viewCount) {
        VLT_LOG_ERROR(
            "Cannot capture %zu viewpoints: map is not loaded or has fewer "
            "than %zu views.",
            viewCount, viewCount);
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
    m_captureViewCount = viewCount;
    m_debugModeBeforeCapture = m_debugMode;
    m_shadowsEnabledBeforeCapture = m_shadowsEnabled;
    if (prefix == "phase1b") {
        m_shadowsEnabled = true;
        m_skyEnabled = true;
        m_fogEnabled = true;
        m_toneMappingEnabled = true;
        if (m_shadowMap != nullptr &&
            m_shadowMap->resolution() != 2048 &&
            !m_shadowMap->setResolution(2048)) {
            VLT_LOG_ERROR("Could not switch shadow map to 2048x2048.");
            m_shadowsEnabled = m_shadowsEnabledBeforeCapture;
            return;
        }
        m_shadowMapDirty = true;
    }
    m_debugMode = 0;
    m_restoreDebugModeAfterCapture = true;
    m_captureAllActive = true;
    resetFpsSampler();
    VLT_LOG_INFO("Capturing %zu views at %dx%d (fixed 16:9).", viewCount,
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
    resetFpsSampler();
    VLT_LOG_INFO("Capturing current view at %dx%d (fixed 16:9).",
                 kCaptureWidth, kCaptureHeight);
}

void MapScene::captureSunTrial(float azimuthDegrees, const std::string& name) {
    if (!m_mapLoaded || m_mapData.viewpoints.size() < 2) {
        VLT_LOG_ERROR("Cannot capture a sun trial without viewpoint 2.");
        return;
    }
    if (m_captureAllActive || m_captureSinglePending) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }
    m_sunAzimuthDegrees = azimuthDegrees;
    m_shadowMapDirty = true;
    setCameraViewpoint(m_camera, m_mapData.viewpoints[1]);
    resetFpsSampler();
    captureCurrentView(name);
}

void MapScene::captureSunElevation(float elevationDegrees,
                                   const std::string& name) {
    if (!m_mapLoaded || m_mapData.viewpoints.empty()) {
        VLT_LOG_ERROR("Cannot capture a sun elevation without viewpoint 1.");
        return;
    }
    if (m_captureAllActive || m_captureSinglePending) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }
    m_sunElevationDegrees = elevationDegrees;
    m_shadowMapDirty = true;
    setCameraViewpoint(m_camera, m_mapData.viewpoints[0]);
    resetFpsSampler();
    captureCurrentView(name);
}

void MapScene::captureDiagnosticView(
    int debugMode, std::size_t viewpointIndex, const std::string& name,
    std::optional<float> azimuthDegrees) {
    if (!m_mapLoaded || viewpointIndex >= m_mapData.viewpoints.size()) {
        VLT_LOG_ERROR("Cannot capture diagnostic '%s': viewpoint %zu is "
                      "unavailable.",
                      name.c_str(), viewpointIndex + 1);
        return;
    }
    if (m_captureAllActive || m_captureSinglePending) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }

    m_debugModeBeforeCapture = m_debugMode;
    m_shadowsEnabledBeforeCapture = m_shadowsEnabled;
    m_debugMode = debugMode;
    m_restoreDebugModeAfterCapture = true;
    if (azimuthDegrees) {
        m_sunAzimuthDegrees = *azimuthDegrees;
        m_sunElevationDegrees = 35.0f;
        m_shadowMapDirty = true;
    }
    if (debugMode == 1 || debugMode == 3) {
        m_shadowsEnabled = true;
        m_shadowMapDirty = true;
    }
    setCameraViewpoint(m_camera, m_mapData.viewpoints[viewpointIndex]);
    resetFpsSampler();
    captureCurrentView(name);
    if (!m_captureSinglePending) {
        m_debugMode = m_debugModeBeforeCapture;
        m_shadowsEnabled = m_shadowsEnabledBeforeCapture;
        m_restoreDebugModeAfterCapture = false;
    }
}

void MapScene::captureShadowFactorDebug(std::size_t viewpointIndex,
                                        const std::string& name) {
    captureDiagnosticView(3, viewpointIndex, name);
}

void MapScene::captureMaterialComparison() {
    if (!m_mapLoaded || m_mapData.viewpoints.size() < 5) {
        VLT_LOG_ERROR(
            "Cannot capture the material comparison without five views.");
        return;
    }
    if (m_captureAllActive || m_captureSinglePending ||
        m_materialCaptureActive) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }
    m_materialCaptureActive = true;
    m_materialCaptureStep = 0;
    VLT_LOG_INFO(
        "Capturing procedural material on/off at views 1 and 5 (same camera).");
}

void MapScene::captureWireframeComparison() {
    if (!m_mapLoaded || m_mapData.viewpoints.empty()) {
        VLT_LOG_ERROR("Cannot capture wireframe modes without a loaded view.");
        return;
    }
    if (m_captureAllActive || m_captureSinglePending ||
        m_materialCaptureActive || m_wireframeCaptureActive) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }
    m_wireframeCaptureActive = true;
    m_wireframeCaptureStep = 0;
    m_wireframeModeBeforeCapture = m_wireframeMode;
    VLT_LOG_INFO(
        "Capturing wireframe off/only/overlay at view 1 (same camera).");
}

void MapScene::captureTriangleDebugComparison() {
    if (!m_mapLoaded || m_mapData.viewpoints.empty()) {
        VLT_LOG_ERROR(
            "Cannot capture triangle debug images without a loaded view.");
        return;
    }
    if (m_captureAllActive || m_captureSinglePending ||
        m_captureFramePending || m_materialCaptureActive ||
        m_wireframeCaptureActive || m_triangleDebugCaptureActive) {
        VLT_LOG_WARN("A screenshot capture is already in progress.");
        return;
    }

    // Khong ghi de anh cua lan chup truoc: kiem tra ca hai ten dich truoc khi
    // bat dau state machine chup.
    const std::filesystem::path outputDirectory =
        m_assetRoot.parent_path() / "docs" / "progress";
    std::error_code error;
    if (std::filesystem::exists(
            outputDirectory / "triangle_debug_palette_off.png", error) ||
        std::filesystem::exists(
            outputDirectory / "triangle_debug_palette_on.png", error)) {
        VLT_LOG_ERROR(
            "triangle_debug_palette_off.png or triangle_debug_palette_on.png "
            "already exists; refusing to overwrite the previous comparison.");
        return;
    }

    m_triangleDebugCameraPosition = m_camera.position();
    m_triangleDebugCameraYaw = m_camera.yawDegrees();
    m_triangleDebugCameraPitch = m_camera.pitchDegrees();
    m_triangleDebugBeforeCapture = m_triangleDebugEnabled;
    m_triangleDebugCaptureActive = true;
    m_triangleDebugCaptureStep = 0;
    VLT_LOG_INFO(
        "Capturing triangle debug off/on at view 1 (same camera), "
        "sequential frames.");
}

glm::vec3 MapScene::sunDirection() const {
    const float azimuth = glm::radians(m_sunAzimuthDegrees);
    const float elevation = glm::radians(m_sunElevationDegrees);
    return glm::normalize(glm::vec3(
        std::sin(azimuth) * std::cos(elevation), std::sin(elevation),
        std::cos(azimuth) * std::cos(elevation)));
}

void MapScene::logShadowConfiguration() const {
    if (m_shadowMap == nullptr) {
        return;
    }
    const float diameter = 2.0f * m_shadowRegionRadius;
    const float texelCentimeters =
        m_shadowMap->texelWorldSize(m_shadowRegionRadius) * 100.0f;
    VLT_LOG_INFO(
        "Shadow sphere: center=(%.1f, %.1f, %.1f), radius=%.1f m, "
        "coverage=%.1f x %.1f m, map=%dx%d, world texel=%.2f cm.",
        kShadowRegionCenter.x, kShadowRegionCenter.y, kShadowRegionCenter.z,
        m_shadowRegionRadius, diameter, diameter, m_shadowMap->resolution(),
        m_shadowMap->resolution(), texelCentimeters);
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
        if (m_restoreDebugModeAfterCapture) {
            m_debugMode = m_debugModeBeforeCapture;
            m_shadowsEnabled = m_shadowsEnabledBeforeCapture;
            m_restoreDebugModeAfterCapture = false;
        }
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
        if (m_restoreDebugModeAfterCapture) {
            m_debugMode = m_debugModeBeforeCapture;
            m_shadowsEnabled = m_shadowsEnabledBeforeCapture;
            m_restoreDebugModeAfterCapture = false;
        }
        return;
    }
    VLT_LOG_INFO("Saved screenshot '%s' (%dx%d).", filename.c_str(),
                 kCaptureWidth, kCaptureHeight);

    m_captureFramePending = false;
    if (m_captureAllActive) {
        ++m_captureViewIndex;
        if (m_captureViewIndex >= m_captureViewCount) {
            m_captureAllActive = false;
            VLT_LOG_INFO("%zu-view screenshot capture complete.",
                         m_captureViewCount);
            if (m_restoreDebugModeAfterCapture) {
                m_debugMode = m_debugModeBeforeCapture;
                m_shadowsEnabled = m_shadowsEnabledBeforeCapture;
                m_restoreDebugModeAfterCapture = false;
            }
        }
    } else {
        m_captureSinglePending = false;
    }
    if (!m_captureAllActive && m_restoreDebugModeAfterCapture) {
        m_debugMode = m_debugModeBeforeCapture;
        m_shadowsEnabled = m_shadowsEnabledBeforeCapture;
        m_restoreDebugModeAfterCapture = false;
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

    ImGui::Text("FPS trung bình 3 giây: %.1f | Frame time: %.2f ms",
                m_fps, m_frameTimeMilliseconds);
    ImGui::Text("Tổng tam giác: %zu",
                m_model != nullptr ? m_model->triangleCount() : 0);
    if (m_model != nullptr) {
        for (const auto& nodeCount : m_model->triangleCountsByNode()) {
            ImGui::Text("%s: %zu tam giác", nodeCount.first.c_str(),
                        nodeCount.second);
        }
    }
    if (ImGui::CollapsingHeader("Hiệu ứng", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool performanceSettingsChanged = false;
        const char* qualityLabels[] = {"Thấp", "Cao"};
        performanceSettingsChanged |=
            ImGui::Combo("Chất lượng vật liệu", &m_materialQuality,
                         qualityLabels, 2);
        performanceSettingsChanged |=
            ImGui::Checkbox("Vật liệu procedural", &m_proceduralEnabled);
        if (m_proceduralEnabled) {
            ImGui::SliderFloat("Độ rêu", &m_mossAmount, 0.0f, 2.0f, "%.2f");
            ImGui::SliderFloat("Độ loang tường đỏ", &m_redWallBloom, 0.0f, 2.0f,
                               "%.2f");
            ImGui::SliderFloat("Độ ố dưới vòm", &m_archStain, 0.0f, 2.0f,
                               "%.2f");
            ImGui::SliderFloat("Độ nhám bề mặt (bump)", &m_bumpStrength, 0.0f,
                               0.15f, "%.3f");
            ImGui::SliderFloat("Độ lởm chởm đá hộc", &m_rubbleContrast, 0.0f,
                               1.0f, "%.2f");
        }
        ImGui::Separator();
        const char* wireframeLabels[] = {"Tắt", "Chỉ lưới màu",
                                         "Bề mặt + lưới màu"};
        performanceSettingsChanged |=
            ImGui::Combo("Lưới màu", &m_wireframeMode, wireframeLabels, 3);
        if (m_wireframeMode != 0) {
            ImGui::SliderFloat("Độ đậm lưới", &m_wireframeOpacity, 0.15f,
                               1.00f, "%.2f");
            if (m_model != nullptr) {
                ImGui::Text("Số cạnh lưới: %zu",
                            m_model->wireframeEdgeCount());
            }
        }
        if (ImGui::Button("Chụp đối chiếu lưới màu (off/only/overlay)")) {
            captureWireframeComparison();
        }
        ImGui::Separator();
        // Checkbox doc lap voi m_wireframeMode: bat overlay canh tam giac,
        // khong doi ba che do luoi mau hien co.
        ImGui::Checkbox("Debug: tất cả cạnh tam giác",
                        &m_triangleDebugEnabled);
        if (m_triangleDebugEnabled && m_model != nullptr) {
            ImGui::Text("Số cạnh tam giác: %zu",
                        m_model->triangleDebugEdgeCount());
        }
        if (ImGui::Button("Chụp đối chiếu tam giác debug (off/on)")) {
            captureTriangleDebugComparison();
        }
        performanceSettingsChanged |=
            ImGui::Checkbox("Bóng đổ", &m_shadowsEnabled);
        performanceSettingsChanged |=
            ImGui::Checkbox("Sương mù", &m_fogEnabled);
        ImGui::SameLine();
        performanceSettingsChanged |=
            ImGui::Checkbox("Tone mapping ACES", &m_toneMappingEnabled);
        ImGui::SameLine();
        performanceSettingsChanged |=
            ImGui::Checkbox("Bầu trời", &m_skyEnabled);

        ImGui::Text("Chế độ debug:");
        performanceSettingsChanged |=
            ImGui::RadioButton("Bình thường", &m_debugMode, 0);
        performanceSettingsChanged |=
            ImGui::RadioButton("Nắng trực tiếp x shadow factor", &m_debugMode,
                               1);
        performanceSettingsChanged |=
            ImGui::RadioButton("Chỉ ambient", &m_debugMode, 2);
        performanceSettingsChanged |=
            ImGui::RadioButton("Shadow factor trắng/đen", &m_debugMode, 3);
        performanceSettingsChanged |=
            ImGui::RadioButton("Độ sâu shadow map", &m_debugMode, 4);

        const bool sunAzimuthChanged =
            ImGui::SliderFloat("Góc phương vị mặt trời", &m_sunAzimuthDegrees,
                               0.0f, 360.0f, "%.0f°");
        const bool sunElevationChanged =
            ImGui::SliderFloat("Góc cao mặt trời", &m_sunElevationDegrees,
                               5.0f, 85.0f, "%.0f°");
        if (sunAzimuthChanged || sunElevationChanged) {
            m_shadowMapDirty = true;
            performanceSettingsChanged = true;
        }
        performanceSettingsChanged |=
            ImGui::SliderFloat("Cường độ mặt trời", &m_sunIntensity, 0.0f,
                               4.0f, "%.2f");
        performanceSettingsChanged |=
            ImGui::SliderFloat("Bias bóng", &m_shadowBias, 0.1f, 3.0f,
                               "%.2f");
        performanceSettingsChanged |=
            ImGui::SliderFloat("Mật độ sương", &m_fogDensity, 0.0f, 0.02f,
                               "%.4f");
        performanceSettingsChanged |=
            ImGui::SliderFloat("Exposure (EV)", &m_exposure, -2.0f, 2.0f,
                               "%.2f");
        const bool shadowRadiusChanged =
            ImGui::SliderFloat("Bán kính vùng bóng (m)", &m_shadowRegionRadius,
                               35.0f, 60.0f, "%.1f");
        if (shadowRadiusChanged) {
            m_shadowMapDirty = true;
            performanceSettingsChanged = true;
        }

        int pcfSelection = m_pcfRadius == 2 ? 1 : 0;
        const char* pcfOptions[] = {"PCF 3x3", "PCF 5x5"};
        if (ImGui::Combo("Lọc bóng", &pcfSelection, pcfOptions, 2)) {
            m_pcfRadius = pcfSelection == 1 ? 2 : 1;
            performanceSettingsChanged = true;
        }

        int resolutionSelection =
            m_shadowMap != nullptr && m_shadowMap->resolution() == 4096 ? 1
                                                                         : 0;
        const char* resolutionOptions[] = {"2048x2048", "4096x4096"};
        if (ImGui::Combo("Độ phân giải shadow map", &resolutionSelection,
                         resolutionOptions, 2) &&
            m_shadowMap != nullptr) {
            const int requestedResolution =
                resolutionSelection == 1 ? 4096 : 2048;
            if (m_shadowMap->setResolution(requestedResolution)) {
                m_shadowMapDirty = true;
                logShadowConfiguration();
                performanceSettingsChanged = true;
            } else {
                VLT_LOG_ERROR("Could not switch shadow map to %dx%d.",
                              requestedResolution, requestedResolution);
            }
        }
        if (m_shadowMap != nullptr) {
            ImGui::Text("Vùng phủ: đường kính %.0f m | texel %.2f cm",
                        2.0f * m_shadowRegionRadius,
                        m_shadowMap->texelWorldSize(m_shadowRegionRadius) *
                            100.0f);
        }
        if (performanceSettingsChanged) {
            resetFpsSampler();
        }
    }

    auto applyPerformancePreset = [this](bool baseline) {
        m_debugMode = 0;
        if (baseline) {
            m_shadowsEnabled = false;
            m_skyEnabled = false;
            m_fogEnabled = false;
        } else {
            m_shadowsEnabled = true;
            m_skyEnabled = true;
            m_fogEnabled = true;
            m_sunAzimuthDegrees = 0.0f;
            m_sunElevationDegrees = 35.0f;
            m_sunIntensity = 1.5f;
            m_shadowBias = 1.0f;
            m_pcfRadius = 1;
            m_shadowRegionRadius = 45.0f;
            if (m_shadowMap != nullptr &&
                m_shadowMap->resolution() != 2048 &&
                !m_shadowMap->setResolution(2048)) {
                VLT_LOG_ERROR("Could not switch shadow map to 2048x2048.");
            }
            m_shadowMapDirty = true;
            logShadowConfiguration();
        }
        resetFpsSampler();
    };
    if (ImGui::Button("FPS baseline (F1)")) {
        applyPerformancePreset(true);
    }
    ImGui::SameLine();
    if (ImGui::Button("FPS đầy đủ 2048 (F2)")) {
        applyPerformancePreset(false);
    }
    ImGui::TextDisabled("Đổi góc/chế độ sẽ bắt đầu lại phép đo 3 giây.");

    if (ImGui::Button("Chụp 4 góc chuẩn (F11)")) {
        captureAllViews("baseline");
    }
    ImGui::SameLine();
    if (ImGui::Button("Chụp view1..5 (0)")) {
        const std::size_t available = m_mapData.viewpoints.size();
        captureAllViews("phase2", available < 5 ? available : 5);
    }
    ImGui::SameLine();
    if (ImGui::Button("Chụp view 5 - reference (P)")) {
        captureDiagnosticView(0, 4, "phase2_before_view5");
    }
    if (ImGui::Button("Chụp đối chiếu vật liệu on/off (M)")) {
        captureMaterialComparison();
    }
    if (ImGui::CollapsingHeader("Đo FPS và chẩn đoán GĐ 1b",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Button("Chụp view1..4 (F10)")) {
            captureAllViews("phase1b");
        }
        if (ImGui::Button("Góc 1: direct x shadow, az 0° (F4)")) {
            captureDiagnosticView(
                1, 0, "phase1b_direct_shadow_az0_view1", 0.0f);
        }
        if (ImGui::Button("Góc 1: direct x shadow, az 90° (F5)")) {
            captureDiagnosticView(
                1, 0, "phase1b_direct_shadow_az90_view1", 90.0f);
        }
        if (ImGui::Button("Góc 1: direct x shadow, az 270° (F6)")) {
            captureDiagnosticView(
                1, 0, "phase1b_direct_shadow_az270_view1", 270.0f);
        }
        if (ImGui::Button("Ambient-only, góc 1 (G)")) {
            captureDiagnosticView(2, 0, "phase1b_ambient_view1");
        }
        if (ImGui::Button("Shadow factor, góc 2 (F7)")) {
            captureShadowFactorDebug(1, "phase1b_shadow_factor_view2");
        }
        if (ImGui::Button("Shadow factor, góc 3 (H)")) {
            captureShadowFactorDebug(2, "phase1b_shadow_factor_view3");
        }
        if (ImGui::Button("Shadow depth, góc 2 (J)")) {
            captureDiagnosticView(4, 1, "phase1b_shadow_depth_view2");
        }
        if (ImGui::Button("Góc 1, nắng thấp 15° (F9)")) {
            captureSunElevation(15.0f, "phase1_view1_low");
        }
        if (ImGui::Button("Góc 1, nắng cao 60° (F8)")) {
            captureSunElevation(60.0f, "phase1_view1_high");
        }
    }
    ImGui::TextDisabled(
        "F12: chụp góc hiện tại. F1/F2: preset FPS; F3: đổi shadow map; "
        "F4-F6: thử nắng góc 1; G/H/J: ambient/factor/depth; "
        "L: chụp đối chiếu lưới màu; O: bật/tắt debug cạnh tam giác.");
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
                resetFpsSampler();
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
