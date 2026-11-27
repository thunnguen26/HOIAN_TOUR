# Giai đoạn 3: Vật liệu procedural trong shader

## Đã làm

- File sửa/thêm:
  - `src/graphics/MaterialClass.h` (mới): enum `MaterialClass` + `materialClassForNode(name)`.
  - `src/graphics/MapShaderSources.h`: uniform vật liệu, value-noise 2D, 6 hàm vật liệu, bump, dispatch.
  - `src/graphics/Model.h/.cpp`: `MaterialSettings`, set `uMaterialClass` + 6 uniform mỗi draw call.
  - `src/scenes/MapScene.h/.cpp`: checkbox "Vật liệu procedural", 5 slider, phím `M` chụp cặp on/off, log FPS 3 giây.
  - `tools/build_hoian_model.cpp`: hash từng viên đá, bake jitter ±8 % vào vertex color cho H01 và `ENV_Quays`.
  - `tests/material_tests.cpp` (mới) + `CMakeLists.txt`: test `material_class` (thứ 6).
  - `assets/maps/hoian/models/chua_cau.glb`: sinh lại (chỉ đổi màu vertex, hình học không đổi).

- Phân loại vật liệu: mỗi node GLB = một lớp, truyền bằng `uniform int uMaterialClass` trong `Model::Mesh::draw`. Không đổi vertex layout (vẫn 9 float: pos/normal/color), không cần sinh thêm dữ liệu, không sửa shader depth (pass bóng giữ nguyên).
  `H01_Masonry`=Stone, `ENV_Quays`=StoneRubble, `H05_Portals`=RedWall, `H06_RoofTiles`=RoofTile,
  `H07_Ceramics`=Ceramic, `H02/H03/H04`=Wood, `ENV_Water`=Water (chưa tô, để GĐ 4), còn lại Generic.

- Biến thiên từng viên đá: **bake trong builder**, không làm lưới trong shader. `hashBlockId()` băm toạ độ
  lưới của viên (lớp, x, mặt) với seed cố định `1719`, nhân sáng ±8 % trong không gian tuyến tính. Vỏ đá H01
  và đá mặt bờ kè + phiến lát `ENV_Quays` dùng chung hàm. Mỗi lần build vẫn rút đúng số ngẫu nhiên cũ nên
  bố cục/kích thước viên không đổi so với GĐ 2 (tổng tam giác giữ nguyên).

- Công thức chính (giải thích được khi bảo vệ):
  - `valueNoise2(vec2)` = value-noise song tuyến 4 hash; `planarCoords(p,n)` chiếu lên mặt phẳng có pháp
    tuyến gần trục X hoặc Z nhất. Dùng cho mặt phẳng (đá, đá hộc, gỗ, gốm) → rẻ hơn nửa so với noise 3D.
  - Đá H01: `large = valueNoise2(p.xy*0.9)` (loang lớn, ±21 % albedo), `mid = hash(P*7)` (hạt mịn, ±11 %,
    mờ dần 18–42 m), `roughness += (large-0.3)*0.10`. Rêu: `band = 1-smoothstep(-0.05,1.15,y)` (mực nước
    y=-0.23) + `upness = clamp(n.y,0,1)`, nhân `smoothstep(0.30,0.62, patch)` với `patch` ghép từ large/mid;
    rêu trộn albedo `(0.055,0.085,0.030)` và đẩy roughness lên 0.96. Vệt ố: chỉ mặt hướng xuống
    (`smoothstep(0.5,-0.35,n.y)`), dải y 1.55–2.35 m (dưới đỉnh vòm), nhân `smoothstep(0.32,0.66,large)`,
    tối đa −50 % albedo.
  - Đá hộc `ENV_Quays`: `valueNoise2(3.4 vòng/m)` cho cảm giác khối không đều (±31 % × slider "lởm chởm"),
    `hash(P*11)` hạt mịn, roughness +`(0.5-rubble)*0.35`. Không dùng lưới viên; sắc độ từng khối đã bake.
  - Tường đỏ: pha về `(0.50,0.19,0.10)` (30 %), loang `valueNoise2(xy*1.6)` ±15 %, mảng vôi bong
    `smoothstep(0.62,0.82, valueNoise2(xy*1.6))` trộn `(0.40,0.35,0.27)` × slider, và tối dần ở chân
    (`smoothstep(2.60,1.15,y)` → −30 %).
  - Ngói `H06`: hệ trục dựng từ pháp tuyến tại fragment. Bờ nóc chạy trục X nên `downSlope =
    normalize(vec3(0, -n.z, n.y))` (đúng bằng `cross(X,n)` đã chuẩn hoá), `v = dot(P, downSlope)/0.17` là
    toạ độ **dọc mái**, `u = P.x/0.30` dọc bờ nóc. Hàng ngói vì thế bám hướng dốc chứ không cắt ngang mái;
    cột lẻ lệch nửa viên (`cell.x += mod(cell.y,2)*0.5`). Mỗi viên lệch ±14 % sáng, 12 % viên ám rêu, hệ số
    mờ dần 14–40 m để khỏi nhấp nháy ở xa.
  - Bờ nóc `H07_Ceramics`: **không dùng công thức ngói**. Khử bão hoà 45 % về men xám-nâu, loang
    `valueNoise2(xy*1.4)` ±12 %, nhân sáng 0.95–1.05, roughness ±0.08.
  - Gỗ: `valueNoise2(planar * (7, 0.55))` → vân kéo dài theo trục đứng, `band = |fract(grain*5)-0.5|*2`,
    tối 22 % ở lõi vân, sáng dần lên cao.
  - Bump giả: `N' = normalize(N - strength*((h(P+T·e)-h(P))/e·T + (h(P+B·e)-h(P))/e·B))`, `e = 1.2 cm`,
    `h` là value-noise 1 octave; tắt hẳn khi xa (mờ 5–18 m) để tiết kiệm fragment. Không dùng normal map.

## Bằng chứng

- Ảnh (1600×900, cùng camera, cùng build): `phase3_on_view1.png`, `phase3_off_view1.png`,
  `phase3_on_view5.png`, `phase3_off_view5.png`.
- Khác biệt thấy rõ:
  - View 1 (bờ lạch): dải đá mặt bờ kè hai bên từ be đều thành xám-nâu loang, từng khối lệch sáng rõ; thân
    cầu có mảng ố tối dưới vòm và rêu xanh ở chân trụ sát nước; mái ngói lệch tông từng viên thay vì một
    màu; tường đỏ nhạt hơn, có mảng vôi bong.
  - View 5 (mặt đứng tham chiếu): mố trụ đá có vệt ố chảy xuống dưới vòm, chân trụ ám rêu, mặt đá hết kiểu
    "tấm be đồng nhất"; bờ nóc gốm xám-nâu loang thay cho men trắng đều.
- Còn khác ảnh thật:
  - Đá ong thật có lỗ rỗ và mảng laterit đỏ nâu; bản dựng chỉ có loang màu + rêu, chưa có lỗ bề mặt.
  - Rêu còn dừng ở "dải" theo hàng đá (do mỗi viên một màu), chưa lan tự nhiên theo vữa.
  - Ngói chưa có rêu/rêu mốc thành vệt dài như ảnh; màu ngói còn cam đều.
  - Tường đỏ chưa có vệt nước mưa dọc và chân tường chưa sẫm màu rêu ẩm đủ mạnh.
  - Nước vẫn phẳng, chưa phản chiếu (GĐ 4); nền trời/xa còn trơn.
  - Bóng đổ của mái lên thân cầu còn thiếu độ mềm ở mép (PCF 3×3).

## Số liệu

- Tổng tam giác: **278586** (không đổi so với GĐ 2). Từng node: H01 19342, H02 3052, H03 9524, H04 4176,
  H05 1608, H06 97344, H07 70592, H08 732, H09 17290, H10 984, ENV_Foliage 9632, ENV_OldTown 34468,
  ENV_Quays 9840, ENV_Water 2.
- FPS đo bằng log `FPS sample` của chính app (cửa sổ 3 giây, cửa sổ 1280×720, VSync bật, Intel UHD 770).
  **Trước khi thêm shader** (build GĐ 2 + log FPS):
  - View 1: `97.5 / 98.1 / 97.1 / 90.8 / 91.0 / 102.6` fps.
  - View 5: `84.7 / 84.5 / 84.1 / 84.3` fps.
  **Sau khi thêm shader** (build cuối, procedural bật, bump 0.04):
  - View 1: `51.9` (mẫu đầu, đang warm-up) rồi `69.0 / 69.2 / 64.2 / 65.3 / 66.8` fps → ổn định **64–69 fps**.
  - View 5: `50.3 / 48.0 / 52.5 / 52.3 / 51.5 / 48.5 / 54.1` fps → **~48–54 fps**, **dưới 60**.
- Các bước giảm chi phí khi thấy view 1 < 60 (ghi đúng thứ tự đã đo):
  | Bản | Thay đổi | FPS view 1 |
  |---|---|---|
  | 1 | Worley 3×3×3 cho bờ kè, fBm 3 octave, bump 3 mẫu | 27.6–28.4 |
  | 2 | Worley 2×2×2, giảm octave, bump chỉ gần (5–18 m) | 44.4–44.6 |
  | 3 | Bỏ `surfaceGrain` cho lớp procedural + bỏ lớp phủ ngói | 57.2–57.3 |
  | 4 | Hạt mịn bằng 1 hash thay vì value-noise | 59.6–59.9 |
  | 5 | Bỏ 1 cross+normalize trong hệ trục ngói | 59.6–59.8 |
  | 6 | fBm đá/đá hộc còn 1 octave | 62.9–63.2 |
  | 7 | Noise đá/đá hộc/gỗ/gốm chuyển sang value-noise 2D (4 hash) | 64.2–69.2 |
  Bump: đặt 0.0 và 0.04 cho cùng kết quả trong sai số đo (view 5: ~48 fps cả hai), nên **giữ bump 0.04**
  và chỉ tắt theo khoảng cách, không bỏ hẳn tính năng.
- Test: **6/6 pass** (`ctest --test-dir build-mingw --output-on-failure`, 100 % tests passed, 1.73 s).

## Tham số chỉnh trong ImGui

Panel "Hiệu ứng": `Vật liệu procedural` (checkbox), `Độ rêu` 0–2 (mặc định 1.0),
`Độ loang tường đỏ` 0–2 (1.0), `Độ ố dưới vòm` 0–2 (1.0), `Độ nhám bề mặt (bump)` 0–0.15 (0.04),
`Độ lởm chởm đá hộc` 0–1 (1.0). Nút `Chụp đối chiếu vật liệu on/off (M)`.

## Rủi ro / việc dở

- **View 5 chỉ ~50 fps** (view 1 đạt 64–69). Nguyên nhân: view 5 nhìn thẳng vào mặt đứng nên gần như toàn
  bộ pixel đều là vật liệu procedural, trong khi view 1 có trời/nước/xa. Hướng xử lý tiếp: hạ noise đá
  xuống 1 hash khi ở 12–20 m, hoặc chỉ tô vật liệu cho nửa số pixel ở xa (dither LOD).
- FPS có dao động giữa các lần chạy (cùng build: 52–69 ở view 1) do iGPU throttling; số trong báo cáo là
  nguyên văn log, không làm tròn.
- Bump không đo được chênh lệch FPS ở hai view này nên chưa chứng minh được lợi ích của việc tắt nó; slider
  vẫn để 0.04, muốn so sánh trực tiếp thì kéo về 0.
- Mọi hiệu ứng dựa trên toạ độ thế giới nên nếu sau này node bị dịch chuyển bằng transform trong GLB, vệt
  ố/rêu sẽ trượt theo thế giới chứ không theo vật.
- Chưa có test tự động cho shader; test `material_class` chỉ khoá ánh xạ tên node → số nguyên mà shader dùng.
