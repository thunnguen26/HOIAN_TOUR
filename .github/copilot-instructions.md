# Hướng dẫn cho Copilot — Hội An Tour (Chùa Cầu)

Trước khi làm bất cứ việc gì, PHẢI đọc đầy đủ các file sau (chúng là nguồn quy tắc chính):
1. `AGENTS.md`
2. `.agent/rules/01-realism-rules.md`
3. `.agent/rules/02-coding-standards.md`
4. `.agent/rules/03-reporting.md`
5. `.agent/rules/04-project-layout.md`
6. `.agent/workflows/phase-workflow.md`
7. `docs/ROADMAP.md`, `docs/REFERENCE_ANALYSIS.md`
8. `docs/progress/phase0_report.md` (vị trí shader, thứ tự vẽ, vertex layout hiện tại)

## Tóm tắt bắt buộc
- Windows + PowerShell. Mỗi terminal mới: `$env:Path = "$PWD\.tools\w64devkit\bin;$env:Path"`
- C++17, OpenGL 3.3 Core. Không Python, không import model ngoài, không sửa `external/`, `.tools/`, `build-mingw/`.
- Mỗi lần chỉ làm MỘT giai đoạn trong ROADMAP.
- Quy trình: đề xuất kế hoạch -> CHỜ tôi duyệt -> code -> build -> ctest 5/5 -> chụp ảnh
  (captureAllViews("phaseN")) -> báo cáo `docs/progress/phaseN_report.md`.
- Một thay đổi hình ảnh chỉ "xong" khi có ảnh trước/sau khác biệt thấy rõ. Báo cáo trung thực,
  nếu chưa đạt tiêu chí thì ghi CHƯA ĐẠT, không sang giai đoạn sau.
- Sau khi sửa `tools/build_hoian_model.cpp` phải chạy lại `hoian_builder.exe` trước khi chạy `vlt.exe`.
- KHÔNG commit, không tạo nhánh/tag, không chạy lệnh git ghi (add, commit, pull, push, merge,
  rebase, reset, clean, stash, checkout). Chỉ dùng git status/diff/log. Làm trực tiếp trong working tree.
- Shader hiện nằm trong `src/scenes/MapScene.cpp` (chuỗi raw). Khi cần thêm shader mới, đề xuất
  cách tách file trước khi làm.
