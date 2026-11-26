# ROADMAP — Nâng cấp độ chân thực Chùa Cầu

Mỗi giai đoạn tuân theo `.agent/workflows/phase-workflow.md`.
Ưu tiên theo hiệu quả thị giác trên mỗi giờ công. Nếu gấp: làm 0 -> 1 -> 2 -> 3 -> 4.

## GĐ 0 — Nền tảng đo lường
- Tóm tắt cấu trúc renderer (shader ở đâu, `MapScene::render()` vẽ gì, node GLB xử lý ra sao).
- Phím F12 chụp framebuffer ra PNG (stb_image_write). Phím/nút nhảy 4 góc nhìn chuẩn.
- ImGui hiển thị FPS + số tam giác. Tag `baseline`, lưu 4 ảnh baseline.
- **Hoàn thành khi:** có `docs/progress/baseline_view1..4.png`.

## GĐ 1 — Ánh sáng, bóng đổ, bầu trời
- Shadow map directional: depth FBO 2048², ortho bao khu cầu, PCF 3x3/5x5, slope-scaled bias.
- Nắng chiều ấm (màu + hướng sun), hemisphere ambient lạnh từ trời.
- Sky gradient + fog theo khoảng cách. Tone mapping ACES xấp xỉ + gamma.
- **Hoàn thành khi:** mái đổ bóng xuống nước/bờ, nhà đổ bóng lên nhau, không shadow acne /
  peter-panning, có slider góc mặt trời, nền xanh phẳng biến mất.

## GĐ 2 — Thân cầu bằng đá (sửa H01_Masonry)
- Trụ đá dày, chân loe. Vòm cuốn dựng từ profile cung rồi extrude theo bề ngang.
- Đá xếp từng hàng: mỗi viên một box, kích thước/độ lệch ngẫu nhiên nhẹ (seed cố định), mạch vữa lõm.
- Bake biến thiên màu vào vertex color; chân gần nước tối + xanh rêu.
- Bờ kè đá hai bên dùng cùng thuật toán xếp đá.
- **Hoàn thành khi:** từ góc bờ lạch, khối đá dày + vòm tối đúng bố cục ảnh thật; tổng tam giác <= ~400k.

## GĐ 3 — Vật liệu procedural trong shader
- Noise (value/gradient, fBm) trong không gian thế giới (triplanar nếu cần).
- Đá: biến thiên albedo, rêu ở mặt hướng lên và gần nước, roughness đổi.
- Gỗ: vân dọc trục. Tường: loang ố, bong tróc, đậm ở chân. Ngói: biến thiên từng viên.
- Bump giả lập bằng đạo hàm noise (không dùng file normal map).
- **Hoàn thành khi:** zoom gần không còn mảng đồng nhất; nút tắt procedural cho thấy khác biệt rõ.

## GĐ 4 — Nước
- Shader riêng cho `ENV_Water`: 3-4 sóng sin/Gerstner làm lệch normal.
- Fresnel pha màu nước sâu và phản chiếu trời.
- Planar reflection: render cảnh lật vào FBO 512-1024, `gl_ClipDistance`, lấy mẫu theo tọa độ màn hình + méo sóng.
- Màu theo độ sâu giả lập; lá nổi/bọt nhẹ nếu còn công.
- **Hoàn thành khi:** thấy phản chiếu cầu + mái trên nước, mặt sóng chuyển động.

## GĐ 5 — Mái ngói cong và bờ nóc
- `curvedRoof(width, length, curvature, upturn)`, độ vểnh đầu mái, có độ dày.
- Ngói âm dương theo bề mặt cong, jitter nhỏ (màu, góc, vị trí).
- Bờ nóc: vài đường Bézier extrude (đầu cuộn, đuôi vểnh). Không cố giống rồng thật.
- **Hoàn thành khi:** nhìn nghiêng thấy rõ đường cong mái và đầu vểnh.

## GĐ 6 — Nhà phố và môi trường
- `add_shophouse` tham số hóa: 1/2 tầng, ban công, mái hiên, cửa chớp, màu tường theo seed.
- Cây (thân + tán blob có noise), bụi hoa giấy, đèn lồng emissive, đường lát đá procedural.

## GĐ 7 — Hoàn thiện
- Vertex AO bake trong builder (chân tường, dưới mái, trong vòm). SSAO chỉ nếu còn thời gian.
- Bloom/vignette nhẹ (tùy chọn). Frustum culling theo node. Giữ FPS >= 60.
- Panel ImGui "Hiệu ứng": bật/tắt shadow, reflection, procedural material, fog.

## Ngoài phạm vi (chưa làm trừ khi tôi yêu cầu)
PBR đầy đủ với IBL/HDR cubemap, global illumination, chuyển sang OpenGL 4.5, model import.
