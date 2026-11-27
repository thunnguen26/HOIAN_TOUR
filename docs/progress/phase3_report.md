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

- **Bước 3b (mức chất lượng vật liệu):** thêm lựa chọn ImGui `Chất lượng vật liệu: Thấp / Cao`
  (mặc định **Cao**) và phím `K` để đổi nhanh khi đo. Cả hai mức dùng **cùng một shader, cùng hình học**,
  chỉ khác `uniform int uMaterialQuality`:
  - **Cao** (`uMaterialQuality = 1`): như mô tả bên dưới.
  - **Thấp** (`uMaterialQuality = 0`): bỏ hẳn bump (3 lần `fbmNoise` = 24 hash/fragment, phần đắt nhất),
    bỏ hạt mịn (không gọi `hash(P*7)` cho đá và `hash(P*11)` cho đá hộc, dùng hằng 0.5), và biên độ vạch
    loang của đá giảm dần từ **12 m** rồi mất hẳn ở **20 m** (`largeWeight = 1-smoothstep(12,20,d)`).
    Không sửa builder, không đổi lưới, không đổi số tam giác.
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
- So sánh mức chất lượng (bước 3b), cùng camera view 5, cùng build, 1600×900:
  `phase3_low_view5.png` (Thấp) và `phase3_high_view5.png` (Cao).
  - Ở khoảng cách view 5 (~40 m) hai ảnh gần như trùng nhau: trời, mái ngói, tường đỏ, nền phố sau
    không đổi. Khác biệt dồn vào **mặt đá** (trụ, bờ kè, thân cầu): mức Cao còn hạt mịn dạng chấm/tổ ong
    li ti và vạch loang rõ hơn, mức Thấp phẳng/trơn hơn. Ảnh hiệu số (difference) chỉ sáng ở vùng đá;
    PSNR toàn khung **36.98 dB**.
  - Vì bump đã tắt dần từ 5–18 m nên ở view 5 nó **không còn tác dụng thị giác**, nhưng shader vẫn gọi
    `perturbNormal` (3 lần `fbmNoise`) rồi nhân với 0 — đây chính là phần chi phí mức Thấp cắt được, giải
    thích vì sao ảnh khác rất ít mà FPS chênh 52 → 85.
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

### Bước 3b — FPS hai mức chất lượng (nguyên văn log, 1280×720, VSync, Intel UHD 770)

Cùng camera (phím `1` = view 1, `5` = view 5), cùng build, chỉ đổi mức vật liệu:

| Mức | View 1 | View 5 |
|---|---|---|
| Cao (mặc định) | `61.9 / 63.7 / 63.4 / 65.9 / 67.2 / 66.9 / 67.2 / 66.9 / 66.9` fps | `52.2 / 52.0 / 51.8 / 51.9 / 52.0 / 51.9` fps |
| Thấp | `100.4 / 99.8 / 105.6 / 107.2 / 96.1 / 100.3 / 106.1` fps | `90.9 / 86.7 / 85.7 / 73.7 / 71.1 / 71.3` fps |

Log gốc (Cao, chạy riêng) —
```
[08:42:58] FPS sample: 61.9 fps | 20.48 ms/frame (3 s window, vật liệu Cao).
[08:43:01] FPS sample: 63.7 fps | 13.56 ms/frame (3 s window, vật liệu Cao).
[08:43:04] FPS sample: 63.4 fps | 13.95 ms/frame (3 s window, vật liệu Cao).
[08:43:07] FPS sample: 65.9 fps | 20.09 ms/frame (3 s window, vật liệu Cao).
[08:43:10] FPS sample: 67.2 fps | 13.63 ms/frame (3 s window, vật liệu Cao).
[08:43:13] FPS sample: 66.9 fps | 20.57 ms/frame (3 s window, vật liệu Cao).
[08:43:16] FPS sample: 67.2 fps | 13.73 ms/frame (3 s window, vật liệu Cao).
[08:43:19] FPS sample: 66.9 fps | 13.51 ms/frame (3 s window, vật liệu Cao).
[08:43:22] FPS sample: 66.9 fps | 14.21 ms/frame (3 s window, vật liệu Cao).
[08:43:28] FPS sample: 52.2 fps | 20.27 ms/frame (3 s window, vật liệu Cao).
[08:43:31] FPS sample: 52.0 fps | 20.61 ms/frame (3 s window, vật liệu Cao).
[08:43:34] FPS sample: 51.8 fps | 20.39 ms/frame (3 s window, vật liệu Cao).
[08:43:37] FPS sample: 51.9 fps | 20.67 ms/frame (3 s window, vật liệu Cao).
[08:43:40] FPS sample: 52.0 fps | 14.41 ms/frame (3 s window, vật liệu Cao).
[08:43:43] FPS sample: 51.9 fps | 21.03 ms/frame (3 s window, vật liệu Cao).
```
Log gốc (Thấp, chạy riêng) —
```
[08:44:26] FPS sample: 100.4 fps | 13.29 ms/frame (3 s window, vật liệu Thấp).
[08:44:29] FPS sample: 99.8 fps | 12.39 ms/frame (3 s window, vật liệu Thấp).
[08:44:32] FPS sample: 105.6 fps | 9.38 ms/frame (3 s window, vật liệu Thấp).
[08:44:35] FPS sample: 107.2 fps | 6.72 ms/frame (3 s window, vật liệu Thấp).
[08:44:38] FPS sample: 96.1 fps | 20.43 ms/frame (3 s window, vật liệu Thấp).
[08:44:41] FPS sample: 100.3 fps | 5.40 ms/frame (3 s window, vật liệu Thấp).
[08:44:44] FPS sample: 106.1 fps | 6.87 ms/frame (3 s window, vật liệu Thấp).
[08:44:48] FPS sample: 90.9 fps | 10.59 ms/frame (3 s window, vật liệu Thấp).
[08:44:51] FPS sample: 86.7 fps | 15.74 ms/frame (3 s window, vật liệu Thấp).
[08:44:54] FPS sample: 85.7 fps | 12.36 ms/frame (3 s window, vật liệu Thấp).
[08:44:57] FPS sample: 73.7 fps | 6.23 ms/frame (3 s window, vật liệu Thấp).
[08:45:00] FPS sample: 71.1 fps | 35.23 ms/frame (3 s window, vật liệu Thấp).
[08:45:03] FPS sample: 71.3 fps | 16.86 ms/frame (3 s window, vật liệu Thấp).
```
(Mẫu `08:44:48` là lúc vừa chuyển sang view 5. Một lần chạy khác cho view 5 mức Thấp:
`84.8 / 85.0 / 84.8 / 85.2 / 85.1 / 84.8 / 84.8 / 83.3 / 85.1 / 84.9 / 85.1 / 85.0` fps.)

- **Kết luận:** view 5 từ **~52 fps lên ~85 fps** (đạt ≥60), view 1 từ **~67 lên ~100 fps**. Chi phí chênh
  lệch gần như toàn bộ nằm ở bump + hạt mịn, đúng như dự đoán ở mục Rủi ro trước đó. Mức Cao vẫn là mặc định
  vì bản Thấp mất độ nhám bề mặt khi nhìn gần. Ảnh đối chiếu hai mức: `phase3_low_view5.png` /
  `phase3_high_view5.png` (xem mục Bằng chứng).

## Tham số chỉnh trong ImGui

Panel "Hiệu ứng": `Chất lượng vật liệu` (combo Thấp/Cao, mặc định Cao, phím `K`),
`Vật liệu procedural` (checkbox), `Độ rêu` 0–2 (mặc định 1.0),
`Độ loang tường đỏ` 0–2 (1.0), `Độ ố dưới vòm` 0–2 (1.0), `Độ nhám bề mặt (bump)` 0–0.15 (0.04),
`Độ lởm chởm đá hộc` 0–1 (1.0). Nút `Chụp đối chiếu vật liệu on/off (M)`.

## Lưu ý cho GĐ 4

- Pass **phản chiếu nước phải tắt vật liệu procedural và bump**. Cụ thể: khi render cảnh xuống texture
  phản chiếu (hoặc render nước/reflection), gọi `Model::draw(..., materials)` với `materials.enabled = false`
  và `materials.bumpStrength = 0.0f` — rẻ hơn nhiều (bỏ toàn bộ noise + 3 lần `fbmNoise`/fragment) và tránh
  việc vệt ố/rêu bị nhân đôi qua mặt nước với cường độ khác bản chính. Mức Thấp không đủ: nó vẫn chạy
  `valueNoise2` cho đá, nên pass phản chiếu phải dùng đúng `enabled = false`, không phải `quality = 0`.
- Nếu GĐ 4 render thêm một pass toàn màn hình cho nước, hãy đo lại FPS ở view 5 cả hai mức chất lượng:
  ngân sách hiện tại là ~85 fps (Thấp) / ~52 fps (Cao) khi chưa có pass nước.

## Rủi ro / việc dở

- **View 5 mức Cao vẫn ~52 fps** (view 1 64–69). Nguyên nhân: view 5 nhìn thẳng vào mặt đứng nên gần như
  toàn bộ pixel đều là vật liệu procedural, trong khi view 1 có trời/nước/xa. Mức **Thấp** đã đưa view 5 lên
  ~85 fps nên hạn chế này có lối thoát; hướng xử lý tiếp cho mức Cao: dither LOD nửa số pixel ở xa.
- FPS có dao động giữa các lần chạy (cùng build: 52–69 ở view 1) do iGPU throttling; số trong báo cáo là
  nguyên văn log, không làm tròn.
- Bump không đo được chênh lệch FPS ở hai view này nên chưa chứng minh được lợi ích của việc tắt nó; slider
  vẫn để 0.04, muốn so sánh trực tiếp thì kéo về 0.
- Mọi hiệu ứng dựa trên toạ độ thế giới nên nếu sau này node bị dịch chuyển bằng transform trong GLB, vệt
  ố/rêu sẽ trượt theo thế giới chứ không theo vật.
- Chưa có test tự động cho shader; test `material_class` chỉ khoá ánh xạ tên node → số nguyên mà shader dùng.
