# Hội An 3D Tour - Chùa Cầu (Lai Viễn Kiều)

Ứng dụng tham quan tương tác 3D di tích Chùa Cầu - Hội An (100% C++17 / OpenGL 3.3).

## Tính năng

- **Mô hình 3D Chùa Cầu (`chua_cau.glb`)**: Tái hiện diện mạo kiến trúc Chùa Cầu sau tu bổ năm 2024 với hệ thống kết cấu chuẩn xác:
  - 10 bộ phận kết cấu chính (Trụ đá, Sàn ván vồng, Khung gỗ 7 gian, Lan can, Hai đầu cầu & Linh thú, Mái ngói âm dương, Trang trí bờ nóc, Miếu thờ Bắc Đế Trấn Vũ, Hoành phi Lai Viễn Kiều, Đôi mắt cửa).
  - 5 điểm di tích / hotspot lịch sử (Cặp tượng Thần Cẩu, Cặp tượng Thần Hầu, Hoành phi Lai Viễn Kiều, Đôi mắt cửa, Bàn thờ Bắc Đế Trấn Vũ).
- **Góc nhìn máy ảnh (Viewpoints 1–4)**:
  - Phím 1: Từ bờ lạch nước nhìn sang Chùa Cầu.
  - Phím 2: Dưới mái cầu (lối đi lát ván vồng 7 gian).
  - Phím 3: Trước cửa miếu thờ Bắc Đế Trấn Vũ.
  - Phím 4: Bậc đá sát mặt lạch nước.
- **Tương tác và điều khiển**:
  - Chuột phải + rê chuột: Xoay hướng nhìn tự do.
  - Phím WASD + Q/E: Di chuyển camera trong không gian 3D.
  - Giữ Shift: Tăng tốc độ di chuyển lên 3×.
  - Click chuột trái: Chọn chi tiết kiến trúc hoặc hotspot để xem thông tin thuyết minh.
  - Phím Esc: Quay lại menu chính / thoát ứng dụng.
- **100% C++**: Toàn bộ dự án từ engine hiển thị, shader, ma trận camera, cho tới công cụ sinh hình học kiến trúc procedural (`hoian_builder`) đều được viết bằng C++17 thuần túy.

## Biên dịch và chạy

### Yêu cầu
- CMake 3.22+
- MinGW-w64 (GCC/G++ 11+) và Ninja (đã tích hợp trong `.tools/w64devkit`) hoặc Visual Studio C++.

### MinGW-w64 + Ninja

```powershell
$env:PATH = "$((Get-Location).Path)\.tools\w64devkit\bin;" + $env:PATH
cmake -S . -B build-mingw -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-mingw --parallel 8
ctest --test-dir build-mingw --output-on-failure
.\build-mingw\bin\vlt.exe
```VV

- **Ứng dụng runner độc lập**: `.\build-mingw\bin\hoian_tour.exe`
- **Công cụ sinh mô hình 3D Chùa Cầu C++**: `.\build-mingw\bin\hoian_builder.exe --output assets/maps/hoian/models/chua_cau.glb`
