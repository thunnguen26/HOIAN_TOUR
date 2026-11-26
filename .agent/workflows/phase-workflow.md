# Workflow: thực hiện một giai đoạn

Dùng khi tôi nói "làm giai đoạn N".

1. **Đọc**: AGENTS.md, các rules, mục giai đoạn N trong `docs/ROADMAP.md`,
   `docs/REFERENCE_ANALYSIS.md`, và code liên quan.
2. **Đề xuất (chưa code)**: liệt kê file/hàm sẽ sửa, thuật toán, tham số ImGui,
   rủi ro, ước lượng tam giác/FPS. DỪNG và chờ tôi duyệt.
3. **Triển khai** theo đúng phạm vi đã duyệt, trên branch `phaseN-<tên>`.
4. **Build + test**: build sạch, 5/5 test pass.
5. **Chụp ảnh**: chạy app, F12 ở 4 góc chuẩn -> `docs/progress/phaseN_viewK.png`.
6. **Tự đánh giá** so với ảnh baseline và ảnh tham chiếu. Ghi khác biệt thật, không tô hồng.
7. **Báo cáo** theo `.agent/rules/03-reporting.md`.
8. Nếu tiêu chí "Hoàn thành khi" chưa đạt: nêu lý do, đề xuất cách sửa, KHÔNG sang giai đoạn sau.
