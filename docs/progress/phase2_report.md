# Giai đoạn 2 — Thân cầu đá (`H01_Masonry`) + tường đỏ

Nhánh: `phase2-masonry`. Ảnh tham chiếu: `docs/reference/chua_cau_ref.png` (1672×941).
Ảnh trước: `docs/progress/phase2_before_view5.png`. Ảnh sau: `docs/progress/phase2_view1..5.png`.

## 1. Quyết định đã chốt

| Nội dung | Cách làm |
|---|---|
| Số vòm | 5 vòm, dựng từ bảng tham số `archBays[5]` (x0, x1, rise) — đổi số vòm chỉ cần sửa bảng |
| Cao độ | Nâng sàn bằng **một hằng số duy nhất** `kDeckLift = 1.30 m`; H02–H10 chỉ dịch theo trục y, hình dạng từng part không đổi |
| Hạ mực nước | Đã cân nhắc và **không dùng**: hạ mặt nước buộc phải sửa hình dạng `ENV_Quays` (mặt kè, khối đất, `landing`) nên chạm nhiều part hơn một hằng số `DECK_Y` |
| Tường đỏ | Bỏ 4 tấm phẳng lơ lửng trong `H05_Portals`, dựng lại thành bức tường đứng trên mặt quay phía sau mặt cầu (đúng ảnh thật) |
| Số part phải sửa hình dạng | H01 (viết lại) + H05 (bỏ 4 tấm) + map.json (độ cao hotspot/camera trong nhà). Không part nào khác bị sửa hình dạng |

## 2. Thuật toán dựng khối đá

1. **Lõi đặc kín**: 6 trụ/hai mố là khối hộp đặc từ `kStoneBottom = −0.98 m` (0.75 m dưới mặt nước) tới mặt trên; trên mỗi vòm là các dải tứ giác bám đúng đường cung, mỗi dải là một khối đặc 6 mặt → không có khe hở nhìn vào trong tường.
2. **Cung vòm**: cung tròn 3 điểm, `R = (w²/4 + r²)/(2r)`, tâm nằm dưới mức xuất phát; chia 10–34 đoạn tuỳ nhịp. Mặt dưới vòm (soffit) là dải tứ giác nối mặt trước/sau, pháp tuyến hướng vào lòng vòm.
3. **Vỏ đá**: mỗi viên là một hộp 8 cm dày, **nhô 4 cm** khỏi lõi, dài 0.34–0.58 m (seed cố định), **mạch vữa 2.4 cm** để lõi tối lộ ra thành khe lõm. Mỗi lớp cao 0.28 m; kích thước và độ nhô ngẫu nhiên nhẹ nên không có hai viên giống nhau.
4. **Cắt theo cung**: với mỗi lớp, tính nửa dây cung tại cao độ đỉnh lớp rồi trừ khỏi miền `x` → mép đá bám sát đường cung, không có viên thò vào lòng vòm.
5. **Vành vòm (voussoir)**: chia cung thành các viên hình thang xoay theo pháp tuyến, dày 0.30–0.35 m, khe toả tia ~2.4 cm, độ dày/màu lệch nhẹ từng viên.
6. **Chi tiết**: gờ chỉ 3 lớp (0.09 / 0.16 / 0.22 m) bám theo độ vồng của sàn; dải gốm đỏ chạm lưới dưới gờ; hai lớp đá chân loe; **vertex color** chuyển dần sang rêu xanh trong 0.35 m sát mặt nước và 0.95 m phía trên; bậc thang hai đầu hạ từ sàn mới (2.46 m) xuống mặt bờ (1.15 m) bằng 8 bậc 0.165 m.

## 3. Tam giác (output thật của builder)

```
  ENV_Foliage: 9632 triangles
  ENV_OldTown: 34468 triangles
  ENV_Quays: 9840 triangles
  ENV_Water: 2 triangles
  H01_Masonry: 19342 triangles
  H02_Deck: 3052 triangles
  H03_Timber: 9524 triangles
  H04_Rails: 4176 triangles
  H05_Portals: 1608 triangles
  H06_RoofTiles: 97344 triangles
  H07_Ceramics: 70592 triangles
  H08_Shrine: 732 triangles
  H09_Plaque: 17290 triangles
  H10_DoorEyes: 984 triangles
  Monument parts: 10 nodes, 224644 triangles
  Environment:    4 nodes, 53942 triangles
  Total:          14 nodes, 278586 triangles
```

`H01_Masonry` 19,342 (ngân sách 80k) — tổng cảnh 278,586 (ngân sách 400k). ĐẠT.

## 4. Build & test

```
[1/2] Building CXX object CMakeFiles/hoian_builder.dir/tools/build_hoian_model.cpp.obj
[2/2] Linking CXX executable bin\hoian_builder.exe
```

```
100% tests passed out of 5

Total Test time (real) =   0.80 sec
```

## 5. Tỉ lệ so với ảnh tham chiếu

| Thành phần | Ảnh tham chiếu (đo px, bước 1) | Mô hình hiện tại | Đánh giá |
|---|---|---|---|
| Thân đá (mặt nước → giờ chỉ) | 47% | **39.9%** (2.70 m / 6.77 m, tính tới bờ nóc; 37.7% nếu tính tới đỉnh con giống) | ĐẠT mục tiêu 38–42% |
| Hành lang (sàn → diềm mái) | 19% | 43.3% | **CHƯA ĐẠT** |
| Mái | 21% | 16.8% | CHƯA ĐẠT |
| Bờ nóc + con giống | 13% | 5.9% | CHƯA ĐẠT |
| Số vòm | 5 (đo được ở bước 1) | 5 | ĐẠT |
| Bề rộng vòm giữa / mặt đứng | 22% | 19.5% (3.1 m / 15.9 m phần thấy) | gần đạt |
| Trụ giữa vòm | 6.5–8.3% | 5.8–6.6% (1.0–1.05 m) | gần đạt |

Nguyên nhân hành lang vẫn quá cao: yêu cầu của bước này là **chỉ dịch H02–H07 theo trục y**, không đổi hình dạng, nên chiều cao hành lang (2.6 m) giữ nguyên trong khi thân đá tăng lên 2.7 m. Tỉ lệ đá/hành lang của ảnh thật là 2.5, của mô hình là 0.9 — muốn khớp phải hạ chiều cao hành lang (H03/H04) ở giai đoạn sau.

## 6. ĐẠT / CHƯA ĐẠT

- ĐẠT: thân đá là khối liền, 5 cửa vòm cuốn, không còn 6 trụ rời.
- ĐẠT: vỏ đá từng viên, mạch vữa lõm ≥ 2.4 cm, so le mạch đứng, nhô 4 cm khỏi lõi.
- ĐẠT: chân trụ ngập dưới nước, hai lớp đá chân loe, rêu xanh + tối dần sát nước.
- ĐẠT: gờ 3 lớp + dải gốm đỏ chạm lưới; mố đá liền khối nối vào bờ kè; bậc thang khớp cao độ sàn mới.
- ĐẠT: tường đỏ còn **một mảng** đứng trên mặt quay, không còn 4 tấm phẳng.
- ĐẠT: thân đá 39.9% chiều cao (mục tiêu 38–42%), tam giác trong ngân sách, test 5/5.
- CHƯA ĐẠT: tỉ lệ tổng thể — hành lang 43% so với 19% của ảnh thật.

## 7. Phần còn KHÁC ảnh tham chiếu (ghi rõ)

1. **Hành lang quá cao so với thân đá** (43% vs 19%) — như mục 5, ngoài phạm vi bước này.
2. **Mái mỏng và ít lớp** so với ảnh (mái thật dày, nhiều lớp ngói, bờ nóc cao); bờ nóc + con giống chỉ 5.9% so với 13%.
3. **Chất liệu đá**: mô hình là đá khối chữ nhật, màu be đều; ảnh thật là đá ong/mốc loang, váng rêu và vệt ố vàng–xanh, cần texture/material (giai đoạn vật liệu).
4. **Bờ kè hai bên** (`ENV_Quays`) vẫn là tường gạch khối hộp, ảnh thật là đá cuội xếp rối; bậc lên bờ bên phải vẫn là khối be lớn.
5. **Nước** phẳng một màu, không phản chiếu (giai đoạn nước).
6. Chi tiết nhỏ chưa xử lý: tại vai vòm còn một **mảng sáng hình tam giác** (~0.1 m) ở chỗ vành vòm gặp trụ — không phải lỗ thủng (đã kiểm tra bằng ảnh phóng 4×), là mặt bên của viên vòm bắt nắng.
7. Vòm ngoài cùng hai đầu nằm sát/che một phần sau mặt kè nên nhìn từ view 5 chỉ thấy rõ 4 trong 5 vòm.

## 8. File thay đổi

- `tools/build_hoian_model.cpp`: viết lại `H01_Masonry`; bỏ 4 tấm tường trong `H05_Portals`; dịch y H02–H10 bằng `kDeckLift`; in tam giác từng node.
- `assets/maps/hoian/map.json`: nâng y hotspot (5) và 2 viewpoint trong hành lang + điểm tour trong cầu theo `kDeckLift`.
- `assets/maps/hoian/models/chua_cau.glb`: sinh lại.
- `docs/progress/phase2_view1..5.png`, `phase2_*crop/zoom*.jpg`.
