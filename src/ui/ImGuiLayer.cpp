#include "ui/ImGuiLayer.h"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>

#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include "core/Log.h"

namespace vlt {

ImGuiLayer::~ImGuiLayer() {
    if (m_openglInitialized) {
        ImGui_ImplOpenGL3_Shutdown();
        m_openglInitialized = false;
    }
    if (m_glfwInitialized) {
        ImGui_ImplGlfw_Shutdown();
        m_glfwInitialized = false;
    }
    if (m_contextCreated) {
        ImGui::DestroyContext();
        m_contextCreated = false;
    }
}

void ImGuiLayer::initialize(GLFWwindow* window) {
    if (window == nullptr) {
        throw std::runtime_error("Cannot initialize ImGui without a window.");
    }
    if (m_contextCreated) {
        throw std::runtime_error("ImGui layer is already initialized.");
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    m_contextCreated = true;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(14.0f, 13.0f);
    style.FramePadding = ImVec2(10.0f, 7.0f);
    style.ItemSpacing = ImVec2(8.0f, 8.0f);
    style.WindowRounding = 10.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 7.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameBorderSize = 0.0f;
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.035f, 0.055f, 0.075f, 0.97f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.05f, 0.075f, 0.10f, 0.95f);
    colors[ImGuiCol_Border] = ImVec4(0.16f, 0.24f, 0.28f, 0.55f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.08f, 0.12f, 0.15f, 1.0f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.11f, 0.20f, 0.22f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.12f, 0.28f, 0.29f, 1.0f);
    colors[ImGuiCol_Header] = ImVec4(0.08f, 0.18f, 0.20f, 1.0f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.10f, 0.27f, 0.28f, 1.0f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.12f, 0.34f, 0.34f, 1.0f);
    colors[ImGuiCol_Button] = ImVec4(0.08f, 0.22f, 0.24f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.10f, 0.34f, 0.35f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.13f, 0.43f, 0.42f, 1.0f);
    colors[ImGuiCol_Separator] = ImVec4(0.18f, 0.28f, 0.30f, 0.75f);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

#if defined(_WIN32)
    const char* windowsDirectory = std::getenv("WINDIR");
    if (windowsDirectory != nullptr) {
        const std::string fontPath =
            (std::filesystem::path(windowsDirectory) / "Fonts" / "segoeui.ttf")
                .string();
        if (io.Fonts->AddFontFromFileTTF(
                fontPath.c_str(), 16.0f, nullptr,
                io.Fonts->GetGlyphRangesVietnamese()) == nullptr) {
            VLT_LOG_WARN(
                "Could not load Segoe UI from '%s'; Vietnamese text may not "
                "render correctly.",
                fontPath.c_str());
        }
    } else {
        VLT_LOG_WARN(
            "WINDIR is unset; Vietnamese text may not render correctly.");
    }
#endif

    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
        throw std::runtime_error("Failed to initialize the ImGui GLFW backend.");
    }
    m_glfwInitialized = true;
    if (!ImGui_ImplOpenGL3_Init("#version 330")) {
        throw std::runtime_error(
            "Failed to initialize the ImGui OpenGL 3 backend.");
    }
    m_openglInitialized = true;
}

void ImGuiLayer::newFrame() {
    if (!m_openglInitialized || !m_glfwInitialized) {
        return;
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::render() {
    if (!m_openglInitialized) {
        return;
    }
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool ImGuiLayer::wantsMouseCapture() const {
    return m_contextCreated && ImGui::GetIO().WantCaptureMouse;
}

}  // namespace vlt
