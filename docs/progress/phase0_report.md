# Giai đoạn 0: Nền tảng đo lường

## Đã làm
- File đã sửa/thêm: `CMakeLists.txt`, `src/core/Paths.cpp`,
  `src/graphics/ImageWriter.cpp`, `src/graphics/ImageWriter.h`,
  `src/graphics/Model.cpp`, `src/graphics/Model.h`,
  `src/scenes/MapScene.cpp`, `src/scenes/MapScene.h`,
  `external/stb/stb_image_write.h`, `docs/progress/baseline_view1..4.png`,
  `docs/progress/phase0_report.md`.
- Thêm capture FBO RGBA8 + depth24 ở 1600×900. Khi chụp, camera dùng aspect
  16:9 riêng cho lượt render FBO; framebuffer và viewport cửa sổ được khôi phục
  trước lượt render bình thường.
- `captureAllViews("baseline")` đưa camera lần lượt tới bốn viewpoint đầu trong
  `map.json`. Mỗi góc được render mới và readback trong frame riêng; PNG được
  ghi bằng stb sau khi đảo hàng pixel. FBO chỉ vẽ scene, nên ImGui không nằm
  trong ảnh. F11 hoặc nút ImGui chụp bốn góc; F12 chụp góc hiện tại.
- ImGui hiện FPS, frame time, tổng tam giác và tổng tam giác theo node. Số tam
  giác được tính từ số index của từng mesh chia 3.
- `stb_image_write.h` được vendored; `STB_IMAGE_WRITE_IMPLEMENTATION` chỉ được
  định nghĩa trong `src/graphics/ImageWriter.cpp`.
- Sửa tìm kiếm asset root để yêu cầu có manifest map; tránh nhầm thư mục
  `build-mingw/assets/maps` do CMake tạo với gói asset của repository.

### Cấu trúc render hiện tại
- Vertex/fragment shader GLSL (`kVertexShader`, `kFragmentShader`) nằm trong
  `src/scenes/MapScene.cpp`.
- Thứ tự vẽ: xóa color/depth buffer; `Model::draw()` duyệt mesh theo thứ tự node
  Assimp và gọi `glDrawElements(GL_TRIANGLES, ...)`; kế đến
  `HotspotRenderer::draw()`. ImGui được vẽ sau scene bởi `SceneManager::render()`
  và không tham gia FBO capture.
- Vertex layout là 9 `float` (stride 36 byte): location 0 position (3 float,
  offset 0), location 1 normal (3 float, offset 12), location 2 color (3 float,
  offset 24). Index là `uint32_t`, ba index cho mỗi triangle.

## Bằng chứng
- Ảnh baseline: [baseline_view1.png](./baseline_view1.png),
  [baseline_view2.png](./baseline_view2.png),
  [baseline_view3.png](./baseline_view3.png),
  [baseline_view4.png](./baseline_view4.png); mỗi ảnh 1600×900, 16:9.
- Bốn ảnh không có ImGui và lần lượt thể hiện góc bờ lạch, dưới mái cầu, trước
  cửa miếu, và bậc đá sát mặt lạch.
- Khác biệt thấy rõ so với trước: không áp dụng — GĐ 0 chỉ bổ sung công cụ đo;
  hình render thông thường được giữ nguyên theo yêu cầu. Vì vậy không tạo bộ
  `phase0_view*.png` gây hiểu nhầm là đã thay đổi hình ảnh.
- Còn khác ảnh thật: chưa xử lý ở GĐ 0; bóng đổ, vật liệu, nước và các khác biệt
  kiến trúc vẫn thuộc các giai đoạn sau.

## Số liệu
- Tổng tam giác: **267,572**.
- Theo node:
  - `ENV_Foliage`: 9,632
  - `ENV_OldTown`: 34,468
  - `ENV_Quays`: 9,840
  - `ENV_Water`: 2
  - `H01_Masonry`: 7,992
  - `H02_Deck`: 3,052
  - `H03_Timber`: 9,524
  - `H04_Rails`: 4,176
  - `H05_Portals`: 1,944
  - `H06_RoofTiles`: 97,344
  - `H07_Ceramics`: 70,592
  - `H08_Shrine`: 732
  - `H09_Plaque`: 17,290
  - `H10_DoorEyes`: 984
- FPS / frame time (đọc từ panel khi chạy; số liệu tức thời và thay đổi theo
  tải): góc xa — 114.5 FPS / 8.74 ms; góc gần — 93.8 FPS / 10.66 ms. Khi ghi PNG,
  FPS tạm giảm do readback và ghi file đồng bộ.
- Test: **5/5 pass** (`map_loader`, `model_asset`, `picking`, `input_state`,
  `camera_controls`).
- Build: `cmake --build build-mingw` thành công; CMake còn cảnh báo deprecated
  từ dependency GLM, không có warning mới từ source của dự án.

## Tham số chỉnh trong ImGui
- Không có tham số hình ảnh cần chỉnh ở giai đoạn đo lường.
- Nút `Chụp 4 góc chuẩn (F11)` lưu baseline; F12 lưu ảnh góc hiện tại.

## Rủi ro / việc dở
- Readback FBO và mã hóa PNG chạy đồng bộ nên làm chậm các frame đang chụp; chỉ
  xảy ra khi yêu cầu capture, không đổi đường render thường.
- GĐ 0 đạt tiêu chí tạo đủ bốn ảnh baseline. Chưa thực hiện thay đổi thị giác
  của các giai đoạn tiếp theo.
