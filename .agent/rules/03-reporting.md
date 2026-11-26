# Rule 03 — Báo cáo sau mỗi giai đoạn

Cuối mỗi giai đoạn, tạo `docs/progress/phaseN_report.md` theo mẫu:

```
# Giai đoạn N: <tên>
## Đã làm
- File đã sửa/thêm: ...
- Thuật toán chính (2-5 dòng, giải thích được khi bảo vệ): ...
## Bằng chứng
- Ảnh: phaseN_view1..4.png (so với baseline_view1..4.png)
- Khác biệt thấy rõ: <mô tả cụ thể vùng nào, thay đổi gì>
- Còn khác ảnh thật: <liệt kê trung thực>
## Số liệu
- Tổng tam giác: ...  (từng node: ...)
- FPS (góc xa / góc gần): ...
- Test: x/y pass
## Tham số chỉnh trong ImGui
- ...
## Rủi ro / việc dở
- ...
```

Báo cáo phải trung thực. Nếu chưa đạt tiêu chí "Hoàn thành khi" thì ghi rõ CHƯA ĐẠT.
