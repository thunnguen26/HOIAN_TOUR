#pragma once

#include <cstddef>
#include <cstdint>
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
    void captureAllViews(const std::string& prefix);
    void captureCurrentView(const std::string& name);
    void capturePendingFrame(float restoreAspectRatio);
    bool ensureCaptureFramebuffer();
    void destroyCaptureFramebuffer();
    void renderSceneContents();
    bool saveCapture(const std::string& filename,
                     const std::vector<std::uint8_t>& pixels) const;

    SceneManager& m_sceneManager;
    std::string m_mapId;
    std::filesystem::path m_assetRoot;
    std::filesystem::path m_manifestPath;
    bool m_mapLoaded = false;
    MapData m_mapData;

    std::unique_ptr<ShaderProgram> m_shader;
    std::unique_ptr<Model> m_model;
    std::unique_ptr<HotspotRenderer> m_hotspotRenderer;
    std::unique_ptr<ImGuiLayer> m_ui;
    Camera m_camera;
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
    std::string m_capturePrefix;
    std::string m_captureSingleName;
    double m_frameTimeMilliseconds = 0.0;
    double m_fps = 0.0;
};

}  // namespace vlt
