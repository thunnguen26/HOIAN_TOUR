# Rule 04 — Bố cục dự án thật và môi trường build (Windows)

Thư mục gốc: `D:\A_SinhVien\NAM_3\KI_1\DO HOA MAY TINH\BAI TAP NHOM\HOIAN_TOUR`
Hệ điều hành: Windows, shell: PowerShell 5.1. Dùng cú pháp PowerShell, KHÔNG dùng bash.
Đường dẫn trong code và lệnh phải tương đối so với thư mục gốc.

## Bố cục (đã xác nhận)
| Thư mục | Vai trò | Được sửa? |
|---|---|---|
| `src/core` | lõi ứng dụng (cửa sổ, vòng lặp, input...) | chỉ khi cần |
| `src/graphics` | renderer, shader, mesh, camera (xác minh ở GĐ 0) | CÓ |
| `src/scenes` | `MapScene`, `MainMenuScene` | CÓ |
| `src/ui` | ImGui layer, `MapControls.h` | CÓ |
| `src/world` | dữ liệu bản đồ (`MapData`) | chỉ khi cần |
| `tools/` | `build_hoian_model.cpp` (builder GLB) | CÓ |
| `tests/` | 5 test tự động | thêm test, không xóa |
| `assets/maps/hoian/` | `map.json`, `models/`, `textures/` | CÓ (model sinh ra) |
| `assets/common/` | tài nguyên dùng chung | cẩn thận |
| `external/glad/` | GLAD | KHÔNG |
| `.tools/w64devkit/` | compiler MinGW đi kèm | KHÔNG |
| `build-mingw/` | thư mục build, `_deps` chứa thư viện tải về | KHÔNG sửa tay, KHÔNG commit |
| `build-mingw/colosseum` | dấu vết dự án cũ | BỎ QUA |
| `docs/` | ROADMAP, báo cáo, ảnh tiến độ | CÓ |

Thư viện (GLFW, GLM, ImGui, Assimp, nlohmann/json...) nhiều khả năng được CMake tải vào
`build-mingw/_deps`. Không sửa mã thư viện. Nếu cần thư viện mới (ví dụ `stb_image_write`),
hỏi tôi trước và nói rõ cách thêm vào CMake.

## Nạp môi trường build (chạy ở MỖI terminal mới)
```powershell
$env:Path = "$PWD\.tools\w64devkit\bin;$env:Path"
```
Kiểm tra: `gcc --version`, `cmake --version`. Nếu thiếu `cmake`, báo tôi, không tự cài bậy.

## Lệnh chuẩn
```powershell
cmake --build build-mingw
.\build-mingw\bin\hoian_builder.exe --output assets/maps/hoian/models/chua_cau.glb
.\build-mingw\bin\vlt.exe
ctest --test-dir build-mingw --output-on-failure
```
Sửa `build_hoian_model.cpp` thì PHẢI chạy lại `hoian_builder.exe` trước khi chạy `vlt.exe`,
nếu không runtime vẫn nạp GLB cũ và ảnh chụp sẽ không phản ánh thay đổi.

## Git (đã xác nhận: repo tồn tại, nhánh `main`, đây là BÀI TẬP NHÓM)
- Tag `baseline` do TÔI tạo thủ công sau khi commit trạng thái hiện tại. Nếu `git tag` không có
  `baseline`, DỪNG và nhắc tôi, đừng tự tạo trên cây đang có thay đổi chưa commit.
- Mỗi giai đoạn làm trên nhánh `phaseN-<tên>` tách từ `main`. KHÔNG commit thẳng vào `main`.
- KHÔNG chạy `git pull`, `git push`, `git merge`, `git rebase`, `git reset --hard`,
  `git checkout -- .`, `git clean` nếu tôi chưa cho phép rõ ràng. `main` có thể đang chậm hơn `origin/main`.
- Chỉ commit khi giai đoạn build được và test pass. Message commit nêu giai đoạn và thay đổi chính.
- `.gitignore` phải có: `build-mingw/`, `.tools/`, `imgui.ini`. Ảnh chỉ để trong `docs/progress/`.

## Những điều chưa biết, GĐ 0 phải xác minh và ghi vào `docs/progress/phase0_report.md`
- File shader nằm ở đâu, tên gì, nạp thế nào.
- `MapScene::render()` hiện vẽ theo thứ tự nào, có dùng uniform ánh sáng nào.
- Node GLB được gán material ra sao, có đọc vertex color không.
- Có `cmake`/`ctest` dùng được trong PATH sau khi nạp w64devkit không.
