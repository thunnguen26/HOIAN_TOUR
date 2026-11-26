# AGENTS.md — Dự án Hội An Tour (Chùa Cầu)

Đọc file này TRƯỚC KHI làm bất cứ việc gì. Sau đó đọc toàn bộ `.agent/rules/*.md`
và `docs/ROADMAP.md`, `docs/REFERENCE_ANALYSIS.md`.

## Mục tiêu duy nhất
Làm cảnh 3D Chùa Cầu **trông giống ảnh tham chiếu hơn**, nhìn thấy được bằng mắt trên
screenshot. Đây là đồ án Đồ họa máy tính: mọi thuật toán phải giải thích được khi bảo vệ.

## Nguyên tắc số 1: Bằng chứng hình ảnh, không phải lý thuyết
- Một thay đổi chỉ được coi là "xong" khi có **screenshot trước/sau** chứng minh khác biệt rõ.
- Không báo "đã triển khai X" nếu chưa build, chưa chạy, chưa chụp ảnh.
- Không viết code "cho đủ tính năng" mà ảnh không đổi. Nếu một bước không tạo khác biệt
  thấy rõ, DỪNG và báo lại, không tự làm tiếp bước sau.

## Stack cố định
- C++17, OpenGL 3.3 Core, GLFW, GLAD, GLM, Dear ImGui, Assimp, nlohmann/json, stb.
- Build: CMake + MinGW (`build-mingw/`).
- Không thêm Python. Không import model 3D ngoài. Không dùng Blender.
- Không nâng OpenGL lên 4.x trừ khi tôi cho phép bằng văn bản.

## Pipeline hiện tại (giữ nguyên)
`tools/build_hoian_model.cpp` -> `assets/maps/hoian/models/chua_cau.glb` -> runtime nạp bằng
Assimp -> `src/scenes/MapScene.cpp` vẽ bằng shader PBR -> UI ImGui.
Dữ liệu chữ/camera/hotspot: `assets/maps/hoian/map.json`.

## Cách làm việc bắt buộc
1. Đọc `.agent/workflows/phase-workflow.md` và làm theo từng bước.
2. Mỗi lần chỉ làm **MỘT giai đoạn** trong `docs/ROADMAP.md`.
3. Luôn: đề xuất kế hoạch -> chờ tôi duyệt -> code -> build -> test -> screenshot -> báo cáo.
4. Không refactor ngoài phạm vi. Không xóa tính năng đang chạy.
5. Không bao giờ nói "hoàn thành" khi build lỗi hoặc test fail.

## Lệnh thường dùng
```powershell
cmake --build build-mingw
.\build-mingw\bin\hoian_builder.exe --output assets/maps/hoian/models/chua_cau.glb
.\build-mingw\bin\vlt.exe
ctest --test-dir build-mingw --output-on-failure
```
