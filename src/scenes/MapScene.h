#pragma once

#include <cstddef>
#include <cstdint>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "graphics/Camera.h"
#include "scenes/IScene.h"
#include "world/MapData.h"

namespace vlt {

class Input;
class HotspotRenderer;
class ImGuiLayer;
class Model;
class DirectionalShadowMap;
class SceneManager;
class ShaderProgram;

// Shared scene for every map package. It loads the package manifest, reports
// schema errors with the map id and JSON pointer, imports the package model,
// and renders it with the shared fly camera.
class MapScene : public IScene {
public:
    MapScene(std::string mapId, std::filesystem::path assetRoot,
             SceneManager& sceneManager);
    ~MapScene() override;

    const char* name() const override { return "MapScene"; }

    void onLoad() override;
    void onUnload() override;
    void update(double deltaSeconds, const Input& input) override;
    void render() override;
    void renderUI() override;

private:
    void pickFromCursor(const Input& input);
    void captureAllViews(const std::string& prefix, std::size_t viewCount = 4);
    void captureCurrentView(const std::string& name);
    void captureSunTrial(float azimuthDegrees, const std::string& name);
    void captureSunElevation(float elevationDegrees, const std::string& name);
    void captureDiagnosticView(int debugMode, std::size_t viewpointIndex,
                               const std::string& name,
                               std::optional<float> azimuthDegrees =
                                   std::nullopt);
    void captureShadowFactorDebug(std::size_t viewpointIndex,
                                  const std::string& name);
    void captureMaterialComparison();
    void captureWireframeComparison();
    void captureTriangleDebugComparison();
    void capturePendingFrame(float restoreAspectRatio);
    void renderWireframePass(const glm::mat4& viewProjection);
    void renderWireframeDepthPrepass(const glm::mat4& viewProjection);
    void renderTriangleDebugPass(const glm::mat4& viewProjection);
    bool ensureCaptureFramebuffer();
    void destroyCaptureFramebuffer();
    void renderShadowPass(const glm::vec3& directionToLight);
    void renderSkyPass(const glm::mat4& inverseViewProjection,
                       const glm::vec3& directionToLight);
    void renderShadowDepthDebug();
    void renderSceneContents();
    glm::vec3 sunDirection() const;
    void logShadowConfiguration() const;
    void resetFpsSampler();
    bool saveCapture(const std::string& filename,
                     const std::vector<std::uint8_t>& pixels) const;

    SceneManager& m_sceneManager;
    std::string m_mapId;
    std::filesystem::path m_assetRoot;
    std::filesystem::path m_manifestPath;
    bool m_mapLoaded = false;
    MapData m_mapData;

    std::unique_ptr<ShaderProgram> m_shader;
    std::unique_ptr<ShaderProgram> m_depthShader;
    std::unique_ptr<ShaderProgram> m_skyShader;
    std::unique_ptr<ShaderProgram> m_shadowDepthDebugShader;
    std::unique_ptr<ShaderProgram> m_wireframeShader;
    std::unique_ptr<ShaderProgram> m_wireframeDepthShader;
    std::unique_ptr<ShaderProgram> m_triangleDebugShader;
    std::unique_ptr<Model> m_model;
    std::unique_ptr<DirectionalShadowMap> m_shadowMap;
    std::unique_ptr<HotspotRenderer> m_hotspotRenderer;
    std::unique_ptr<ImGuiLayer> m_ui;
    Camera m_camera;
    glm::mat4 m_lightSpaceMatrix{1.0f};
    unsigned int m_skyVertexArray = 0;
    bool m_shadowMapDirty = true;
    float m_shadowRegionRadius = 45.0f;
    float m_renderedShadowAzimuthDegrees = 0.0f;
    float m_renderedShadowElevationDegrees = 0.0f;
    float m_renderedShadowRegionRadius = 0.0f;
    int m_renderedShadowResolution = 0;
    bool m_shadowsEnabled = true;
    bool m_fogEnabled = true;
    bool m_toneMappingEnabled = true;
    bool m_skyEnabled = true;
    int m_debugMode = 0;
    bool m_restoreDebugModeAfterCapture = false;
    int m_debugModeBeforeCapture = 0;
    bool m_shadowsEnabledBeforeCapture = true;
    int m_pcfRadius = 1;
    float m_sunAzimuthDegrees = 0.0f;
    float m_sunElevationDegrees = 35.0f;
    float m_sunIntensity = 1.5f;
    float m_shadowBias = 1.0f;
    float m_fogDensity = 0.0025f;
    float m_exposure = 0.0f;
    bool m_proceduralEnabled = true;
    float m_mossAmount = 1.0f;
    float m_redWallBloom = 1.0f;
    float m_archStain = 1.0f;
    float m_bumpStrength = 0.06f;
    float m_rubbleContrast = 1.0f;
    // 0 = Thap, 1 = Cao (mac dinh Cao). Chi doi uniform, khong doi hinh hoc.
    int m_materialQuality = 1;
    bool m_materialCaptureActive = false;
    int m_materialCaptureStep = 0;
    // 0 = Tat, 1 = Chi luoi mau, 2 = Be mat + luoi mau.
    int m_wireframeMode = 0;
    float m_wireframeOpacity = 0.80f;
    // Overlay debug doc lap: giu ca canh cheo cua tam giac, khong lien quan
    // m_wireframeMode.
    bool m_triangleDebugEnabled = false;
    bool m_triangleDebugCaptureActive = false;
    int m_triangleDebugCaptureStep = 0;
    bool m_triangleDebugBeforeCapture = false;
    glm::vec3 m_triangleDebugCameraPosition{0.0f};
    float m_triangleDebugCameraYaw = 0.0f;
    float m_triangleDebugCameraPitch = 0.0f;
    bool m_wireframeCaptureActive = false;
    int m_wireframeCaptureStep = 0;
    int m_wireframeModeBeforeCapture = 0;
    bool m_lineWidthRangeLogged = false;
    float m_maxAliasedLineWidth = 1.0f;
    bool m_triangleDebugLineWidthLogged = false;
    float m_triangleDebugLineWidth = 1.0f;
    float m_moveSpeed = 36.0f;
    glm::vec3 m_uiMovement{0.0f};
    std::optional<std::size_t> m_selectedPartIndex;
    std::optional<std::size_t> m_selectedHotspotIndex;
    unsigned int m_captureFramebuffer = 0;
    unsigned int m_captureColorTexture = 0;
    unsigned int m_captureDepthBuffer = 0;
    bool m_captureAllActive = false;
    bool m_captureSinglePending = false;
    bool m_captureFramePending = false;
    std::size_t m_captureViewIndex = 0;
    std::size_t m_captureViewCount = 4;
    std::string m_capturePrefix;
    std::string m_captureSingleName;
    double m_frameTimeMilliseconds = 0.0;
    double m_fps = 0.0;
    std::chrono::steady_clock::time_point m_fpsSampleStart{};
    std::size_t m_fpsSampleFrameCount = 0;
};

}  // namespace vlt
