# Rule 02 — Chuẩn code

## Chung
- C++17. Dùng GLM cho toán. Không dùng raw `new/delete` khi có thể dùng RAII/vector/unique_ptr.
- Mỗi hàm sinh hình học có tham số rõ ràng, nhận `seed`, trả về mesh (vertex, normal, color, index).
- Hàm dài > 80 dòng thì tách. Đặt tên rõ: `buildStoneArch`, `generateRoofTiles`...
- Comment ngắn giải thích **thuật toán** (vì sao tính như vậy), vì tôi cần giải thích khi bảo vệ.

## Shader (GLSL 330 core)
- Mọi tham số hiệu ứng là `uniform`, chỉnh được từ ImGui.
- Mỗi hiệu ứng có cờ bật/tắt riêng (shadow, procedural material, water reflection, fog)
  để so sánh trước/sau.
- Làm việc trong không gian tuyến tính, tone map + gamma ở cuối.
- Không hardcode "magic number" không giải thích. Đặt tên uniform có ý nghĩa.

## Builder (`tools/build_hoian_model.cpp`)
- Giữ tên node GLB hiện có (H01_Masonry ... ENV_Foliage). Thêm node mới thì đặt tên cùng quy ước.
- Vertex color là kênh để bake biến thiên màu/AO. Màu lưu sRGB -> chuyển tuyến tính như hiện tại.
- Sau khi sửa phải chạy lại builder và báo số tam giác từng node.

## Test và build
- 5 test hiện có (map_loader, model_asset, picking, input_state, camera_controls) PHẢI pass.
- Thêm test mới khi thêm logic không-đồ-họa (ví dụ: seed tái lập, đếm tam giác).
- Build sạch (không warning mới) trước khi báo cáo.

## Git
- Một giai đoạn = một branch `phaseN-<tên>` và commit rõ ràng.
- Trước khi bắt đầu: tag `baseline` nếu chưa có.
- Không commit file build (`build-mingw/`) hoặc ảnh quá lớn ngoài `docs/progress/`.
