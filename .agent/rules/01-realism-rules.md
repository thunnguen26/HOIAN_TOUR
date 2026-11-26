# Rule 01 — Quy tắc chân thực (QUAN TRỌNG NHẤT)

## Định nghĩa "chân thực" ở đây
Không phải photorealism. Mục tiêu: nhìn vào nhận ra ngay là Chùa Cầu Hội An, có chiều sâu,
có ánh sáng đẹp, vật liệu không còn "nhựa phẳng". So với `docs/reference/` (ảnh tham chiếu).

## Những thứ gây "nhựa/đồ chơi" cần diệt trước
1. Màu đồng nhất trên cả mặt: PHẢI có biến thiên màu (vertex color + noise).
2. Không có bóng đổ: PHẢI có shadow map.
3. Khối quá mảnh/quá phẳng: trụ cầu, mái, tường cần độ dày và chi tiết cạnh.
4. Nước là mặt phẳng xanh: PHẢI có sóng, Fresnel, phản chiếu.
5. Bầu trời màu phẳng: PHẢI có gradient + fog.
6. Cạnh sắc tuyệt đối: thêm bevel/nhám nhẹ, jitter nhỏ có seed cố định.

## Kiểm tra bằng mắt (bắt buộc sau mỗi thay đổi hình ảnh)
Chụp 4 góc chuẩn trong `map.json` (bằng F12). So với `docs/progress/baseline_*.png`.
Tự trả lời trong báo cáo:
- Điều gì khác rõ rệt so với trước? (nêu cụ thể vùng nào trong ảnh)
- Điều gì vẫn còn khác ảnh thật?
Nếu câu trả lời đầu là "không thấy khác" thì thay đổi đó FAIL.

## Cấm
- Cấm tuyên bố "chân thực hơn" mà không có ảnh.
- Cấm tăng số tam giác chỉ để khoe. Ngân sách: tổng <= ~400k tam giác, FPS >= 60 ở góc xa.
- Cấm sa lầy vào hoa văn rồng/vân xoắn giống 100%. Đơn giản hóa bằng Bézier extrusion.
- Cấm dùng random không seed (kết quả phải tái lập được giữa các lần build).
- Cấm hardcode đường dẫn tuyệt đối (ví dụ D:\...). Dùng đường dẫn tương đối.
