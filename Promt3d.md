    # Bộ Hướng Dẫn & Hệ Thống Prompt Chuyên Sâu: Tái Tạo 3D Isometric Tháp Eiffel (Blender 4.x MCP & C++/OpenGL)

Tài liệu này cung cấp hệ thống câu lệnh chia theo từng mô-đun (Multi-turn Modular Prompts) kết hợp công thức hình học tham số chuẩn xác của Tháp Eiffel. Quy trình được thiết kế dành riêng cho **GitHub Copilot Agent** kết nối với **Blender MCP Server**, đảm bảo dựng hình chính xác từng chi tiết kiến trúc và xuất dữ liệu sạch sang ứng dụng **C++ / OpenGL** (renderer `VLT` và cấu hình `map.json`).

---

## 1. Prompt Hệ Thống (Dán đầu mỗi phiên làm việc với Copilot)

Sao chép khối chỉ thị dưới đây và gửi cho Copilot Agent trước khi bắt đầu dựng từng phần:

```text
You are an expert Blender 4.x Technical Artist and Graphics Pipeline Engineer writing modular `bpy` scripts via Blender MCP.

STRICT RULES:
1. Modular & Idempotent: Write one module per file (`01_base.py` to `05_export_opengl.py`). Each `build_*` function must first clear ONLY its target collection's objects without wiping unrelated scene data or workspace files.
2. Context-Free API: Avoid UI-dependent `bpy.ops` calls; build geometry directly using `bpy.data` and `bmesh`.
3. Parametric Control: Store all dimensions, counts, and material colors in a `CONFIG` dictionary at the top of each module. Units = Blender units, Z-up.
4. Self-Verification: At the end of every module, print object counts, triangle counts, and world-space bounding boxes `(min, max)` so I can verify geometry accuracy.
5. Pipeline Compatibility: Support both clean Cycles Isometric rendering AND clean mesh export for a C++/OpenGL renderer (`VLT` + `map.json`) that currently relies on flat `Base Color` materials rather than complex procedural PBR textures.
6. Code Chunking: Keep each response under 250 lines of clean, commented Python code. If a module requires more, pause and ask "CONTINUE?".
```

---

## 2. Thông Số Hình Học & Tọa Độ Chuẩn Hóa

### 2.1. Bảng hệ tọa độ cố định toàn cảnh

| Hạng mục              | Thông số kỹ thuật                                  | Ghi chú bố cục                                                       |
| :-------------------- | :------------------------------------------------- | :------------------------------------------------------------------- |
| **Khối đế Diorama**   | Kích thước $20 \times 20 \times 2.5$, tâm $(0, 0)$ | Mặt trên $Z = 0$, mặt đáy $Z = -2.5$                                 |
| **Kênh sông Seine**   | Dải $Y \in [-10, -7]$ dọc cạnh trước-trái          | Đáy kênh $Z = -1.2$, mặt nước $Z = -0.6$                             |
| **Tháp Eiffel**       | Gốc tại $(0, 1, 0)$, tổng chiều cao $H = 18$       | Tỷ lệ quy đổi: $1\text{ unit} \approx 18.3\text{ m}$                 |
| **Camera Isometric**  | Loại `ORTHO`, `ortho_scale = 26.0`                 | Vị trí $(22, -22, 22)$, góc xoay $(54.736^\circ, 0^\circ, 45^\circ)$ |
| **Khung hình Render** | Tỷ lệ $4:5$ ($1080 \times 1350\text{ px}$)         | Tháp chiếm khoảng $75\%$ chiều cao khung hình                        |

### 2.2. Công thức toán học kết cấu giàn thép (16 cột biên)

Để tránh lỗi 4 chân tháp bị rỗng như khung dây đơn, phần thân dưới từ mặt đất lên tới Sàn 2 ($0 \le z \le 6.3$) được mô hình hóa thành **4 cột giàn không gian tiết diện vuông (box-truss)** với tổng cộng $16$ cột biên chính:

- **Đường bao ngoài nửa bề rộng mặt cắt tại độ cao $z$:**
  $$w(z) = 0.5 + 2.9 \cdot e^{-0.3z} \quad (0 \le z \le 15.5)$$
- **Độ dày hộp tiết diện mỗi chân tháp (từ $Z = 0$ lên Sàn 2 $Z = 6.3$):**
  $$d(z) = 0.85 \cdot e^{-0.15z} \quad (0 \le z \le 6.3)$$
  - Tại mỗi góc $(s_x, s_y) \in \{-1, 1\}^2$, sinh $4$ cột biên từ các tổ hợp tọa độ $\bigl(s_x \cdot w(z),\, s_y \cdot w(z)\bigr)$ và $\bigl(s_x \cdot (w(z) - d(z)),\, s_y \cdot (w(z) - d(z))\bigr)$.
  - Từ $Z = 6.3$ đến $Z = 15.5$, bốn chân hợp nhất thành thân đơn $4$ cột biên theo đường cong $w(z)$.
- **Cao độ các tầng giằng ngang (`bays`):**
  $$Z_{\text{bays}} = [0.0,\, 1.2,\, 2.4,\, 2.75,\, 3.1,\, 4.7,\, 6.3,\, 8.6,\, 10.8,\, 13.0,\, 15.0,\, 15.5]$$
- **Điều kiện khoét vòm bán elip dưới chân tháp ($a = 2.4, b = 2.4$):**
  Trên $4$ mặt ngoài khi $z < 2.4$, loại bỏ các thanh giằng có trung điểm $(u, z)$ nằm bên trong đường vòm:
  $$\left(\frac{u}{2.4 \cdot \frac{w(z)}{w(0)}}\right)^2 + \left(\frac{z}{2.4}\right)^2 < 0.95$$
- **Hệ thống 3 sàn quan sát & chóp:**
  - **Sàn 1 ($Z = 3.1$):** Nửa rộng $1.85$, dày $0.35$, kèm lan can cao $0.12$.
  - **Sàn 2 ($Z = 6.3$):** Nửa rộng $1.10$, dày $0.25$, kèm lan can cao $0.12$.
  - **Sàn 3 ($Z = 15.0$):** Nửa rộng $0.65$, dày $0.30$, kèm hộp kính $0.9 \times 0.9 \times 0.6$.
  - **Chóp & Anten:** Chóp nhọn $4$ cạnh từ $Z = 15.5 \to 17.4$, cột anten trụ tròn bán kính $0.03$ từ $Z = 17.4 \to 18.0$.

---

## 3. Bộ Câu Lệnh Thực Thi Theo Từng Lượt (Multi-Turn Prompts)

Thực hiện tuần tự từng lượt dưới đây. Sau mỗi lượt, chạy script và kiểm tra kết quả trực quan trước khi sang lượt kế tiếp.

### Lượt 1: Khối đế Diorama, Sông, Cầu và Camera (`01_base.py`)

```text
Write module `01_base.py` following the system rules. Do NOT build the Eiffel Tower yet.
1. Create collections: `01_Diorama_Base`, `02_Eiffel_Tower`, `03_Environment`, `04_Lighting_Camera`.
2. Diorama Earth Block (`01_Diorama_Base`): Build a 20x20x2.5 block (top Z=0, bottom Z=-2.5) as ONE clean `bmesh` object with a recessed canal carved along the front-left edge (Y from -10 to -7, bottom at Z=-1.2). Do not use Boolean modifiers.
3. Top Surface Layout (as thin 0.02-high mesh slabs with distinct flat-colored materials):
   - Central plaza: 9x9 stone square centered at (0, 1), color `#D8D0C5`.
   - Champ de Mars lawns: back-right quadrant (X > 2, Y > 2), green `#5C8D3E` with 1.5-wide curved white walking paths (`#EAE6DF`).
   - Avenues: 2-lane dark asphalt roads (`#323338`, width 1.6) along the river quay at Y=-6 and along the top-left border at X=-8, including white center dashed markings.
4. Stratified Cross-Section: On all 4 outer cut faces, generate 5 horizontal soil/rock strata layers (`#7A5A3C`, `#5C4129`, `#8B6B4A`, `#4A3322`, `#6B5030`), inset by 0.002 to avoid z-fighting.
5. Water & Bridge:
   - Water slab spanning Y in [-10, -7] at Z=-0.6, color `#3FA7B5` (alpha 0.85).
   - Stone arch bridge (Pont d'Iena) crossing the river at X=-5 (length 4.0, width 1.8, segmental arch underneath, 0.12-high parapets).
6. Camera & Lighting (`04_Lighting_Camera`): Orthographic camera (`ortho_scale=26.0`) at (22, -22, 22), rotation (54.736 deg, 0, 45 deg), resolution 1080x1350, Sun light rotated (55, 15, -35) deg.
Print bounding boxes of all base objects.
```

### Lượt 2: Kết cấu giàn thép Tháp Eiffel (`02_tower.py`)

```text
Write module `02_tower.py` inside collection `02_Eiffel_Tower`.
Build the Eiffel Tower using `CURVE` objects with 2-point `POLY` splines and `bevel_resolution = 1` (`use_fill_caps = True`) so beams have crisp 4-sided structural profiles and controlled polycount:
1. Beam Classes & Bevel Depth:
   - `Posts`: bevel 0.055
   - `Rings`: bevel 0.040
   - `Diagonals`: bevel 0.025
   - `SubBracing`: bevel 0.018
2. Geometry Formulas:
   - Outer half-width: `w(z) = 0.5 + 2.9 * exp(-0.3 * z)` for `0 <= z <= 15.5`.
   - Box-truss leg thickness: `d(z) = 0.85 * exp(-0.15 * z)` for `0 <= z <= 6.3`. Generate all 16 corner posts for the 4 legs below Z=6.3 (with X-bracing on all 4 faces of each leg), merging into 4 outer posts above Z=6.3.
   - Horizontal bay rings at `Z = [0.0, 1.2, 2.4, 2.75, 3.1, 4.7, 6.3, 8.6, 10.8, 13.0, 15.0, 15.5]` with X-diagonals between consecutive bays.
   - Semicircular/elliptical arches (a=2.4, b=2.4) on all 4 outer faces; omit bracing lines whose midpoints satisfy `(u / (2.4 * w(z)/w(0)))**2 + (z / 2.4)**2 < 0.95` for `z < 2.4`.
3. Decks & Spire:
   - Build Deck 1 (Z=3.1, half-width 1.85), Deck 2 (Z=6.3, half-width 1.10), and Deck 3 (Z=15.0, half-width 0.65 + glass cabin 0.9x0.9x0.6) via `bmesh`, with perimeter railings.
   - Tapered lattice spire from Z=15.5 to 17.4, topped by a cylindrical antenna (radius 0.03) reaching Z=18.0.
4. Assign flat metallic bronze-brown material `#6E5849` and offset the entire tower collection to `(0, 1, 0)`.
Verify and print: Z_max == 18.0 +- 0.05, base footprint == 6.8 x 6.8 +- 0.05.
```

### Lượt 3: Cảnh quan đô thị, cây xanh và phương tiện (`03_environment.py`)

```text
Write module `03_environment.py` inside collection `03_Environment`. Use lightweight mesh/collection instancing for repeated props:
1. Haussmann Parisian Buildings: Box 2.2x1.2x1.4 in warm limestone (`#E8E0D0`), recessed dark window grid (`#2C3540`), two-slope mansard roof (`#5A6270`), and rooftop chimneys.
   - Place 4 blocks along the top-left avenue (`X = -8.5, Y in [-3.5, 5.0]`).
   - Place 2 blocks along the front-right border (`X = 8.5, Y in [-4.0, 1.0]`, rotated 90 deg).
   - Keep the back-right quadrant (`X > 2, Y > 2`) strictly open for park lawns and trees.
2. Stylized Foliage: Low-poly icosphere canopies (subdiv 2, radius 0.28 to 0.40, seeded) with cylinder trunks (`#4F8F3A` canopy, `#5C4033` trunk). Line the avenues every 0.85 units and place a dense cluster of 35 trees along the back perimeter (`X in [1.5, 8.5], Y in [6.5, 9.0]`).
3. Sports Pitch: Rectangular green field (2.2 x 1.4) with crisp white boundary lines at `X in [4.0, 6.5], Y in [2.0, 4.0]`.
4. Micro-Details:
   - 12 miniature cars (0.22x0.10x0.07) in 6 colors + 1 red double-decker/city bus (0.50x0.12x0.10) along the road lanes and bridge.
   - 3 river cruise boats (0.65x0.16x0.07, white hull with glass cabin) on the Seine.
   - 60 simplified pedestrian figures (0.025 radius, 0.11 height) scattered naturally across the central plaza under the tower.
```

### Lượt 4: Chuẩn hóa Vật liệu & Thiết lập Render (`04_materials_render.py`)

```text
Write module `04_materials_render.py`:
1. Ensure every material uses a clean `Principled BSDF` with explicit `Base Color` values so it exports cleanly to `.mtl` / `.glb` for the C++/OpenGL (`VLT`) renderer without relying on unsupported procedural textures.
2. Configure Cycles render settings for high-contrast isometric presentation:
   - Engine: `CYCLES`, Samples: `128`, Denoising: `ON` (OpenImageDenoise).
   - Color Management: `AgX`, Look: `Medium High Contrast`.
   - World background: Warm off-white `#F5F3EE` (Strength 1.0) with a large `Shadow Catcher` ground plane at Z=-2.505 to cast clean soft studio shadows.
```

### Lượt 5: Chuyển đổi Mesh & Xuất sang C++ / OpenGL (`05_export_opengl.py`)

```text
Write module `05_export_opengl.py` to prepare the scene for our C++/OpenGL (`VLT`) application without modifying the original procedural collections:
1. Duplicate all objects from `01_Diorama_Base`, `02_Eiffel_Tower`, and `03_Environment` into a temporary export collection `Eiffel_Diorama_GL`.
2. Convert all `CURVE` objects and collection instances into real `MESH` objects, apply transforms, triangulate all faces, and join meshes sharing the same material to minimize OpenGL draw calls.
3. Verify total triangle count is under 85,000 tris (decimate or lower curve bevel resolution to 0 if needed).
4. Export to `assets/eiffel_diorama.obj` (with `.mtl`) and `assets/eiffel_diorama.glb` using OpenGL coordinate convention (`up_axis='Y'`, `forward_axis='NEGATIVE_Z'`), and print the exact bounding box dimensions to update `map.json`.
```

### Lượt 6: Vòng lặp hiệu chỉnh trực quan (Visual Feedback Patch)

Sau khi render thử hoặc nạp vào ứng dụng OpenGL, đính kèm ảnh chụp màn hình cùng ảnh mẫu và gửi câu lệnh này cho Copilot:

```text
Attached are the reference isometric image and my current render. Compare them and list the top 5 visual discrepancies (proportions, lattice density, shadow angle, colors, or prop placement). Output ONLY targeted function-level code patches to fix those issues without rewriting untouched modules.
```

---

## 4. Mã Nguồn Tham Chiếu Cốt Lõi cho Giàn Thép (`02_tower.py`)

Cung cấp đoạn mã khung dưới đây để Copilot mở rộng trực tiếp thuật toán $16$ cột biên và khoét vòm elip thay vì tự suy diễn lưới tam giác thông thường:

```python
import bpy
import math

def w(z):
    return 0.5 + 2.9 * math.exp(-0.3 * z) if z <= 15.5 else 0.03

def d(z):
    return 0.85 * math.exp(-0.15 * z) if z <= 6.3 else 0.0

def new_beam_curve(name, bevel, coll):
    cd = bpy.data.curves.new(name, 'CURVE')
    cd.dimensions = '3D'
    cd.bevel_depth = bevel
    cd.bevel_resolution = 1  # Tiết diện 4 cạnh sắc nét, tối ưu đa giác
    cd.use_fill_caps = True
    ob = bpy.data.objects.new(name, cd)
    coll.objects.link(ob)
    return cd

def add_line(cd, p0, p1):
    sp = cd.splines.new('POLY')
    sp.points.add(1)
    sp.points[0].co = (*p0, 1.0)
    sp.points[1].co = (*p1, 1.0)

def inside_arch(u, z):
    if z >= 2.4:
        return False
    scale = w(z) / w(0.0)
    return ((u / (2.4 * scale)) ** 2 + (z / 2.4) ** 2) < 0.95

def build_tower_lattice(coll):
    posts = new_beam_curve("Tower_Posts", 0.055, coll)
    rings = new_beam_curve("Tower_Rings", 0.040, coll)
    diag  = new_beam_curve("Tower_Diagonals", 0.025, coll)

    # 1. Cột biên chính: 16 cột cho 4 chân (z <= 6.3) và 4 cột thân trên (z > 6.3)
    zs = [round(i * 0.25, 2) for i in range(int(15.5 / 0.25) + 1)]
    for sx in (-1, 1):
        for sy in (-1, 1):
            for z0, z1 in zip(zs, zs[1:]):
                if z1 <= 6.3:
                    for ox0, ox1 in ((w(z0), w(z1)), (w(z0) - d(z0), w(z1) - d(z1))):
                        for oy0, oy1 in ((w(z0), w(z1)), (w(z0) - d(z0), w(z1) - d(z1))):
                            add_line(posts, (sx * ox0, sy * oy0, z0), (sx * ox1, sy * oy1, z1))
                else:
                    add_line(posts, (sx * w(z0), sy * w(z0), z0), (sx * w(z1), sy * w(z1), z1))

    # 2. Vòng ngang và giằng chéo chữ X theo từng tầng
    bays = [0.0, 1.2, 2.4, 2.75, 3.1, 4.7, 6.3, 8.6, 10.8, 13.0, 15.0, 15.5]
    for z0, z1 in zip(bays, bays[1:]):
        a, b = w(z0), w(z1)
        c0 = [(-a, -a), (a, -a), (a, a), (-a, a)]
        c1 = [(-b, -b), (b, -b), (b, b), (-b, b)]
        z_mid = 0.5 * (z0 + z1)
        for i in range(4):
            j = (i + 1) % 4
            add_line(rings, (*c1[i], z1), (*c1[j], z1))
            if not inside_arch(0.0, z_mid):
                add_line(diag, (*c0[i], z0), (*c1[j], z1))
                add_line(diag, (*c0[j], z0), (*c1[i], z1))

    # 3. Bốn vòm bán elip dưới chân tháp
    pts = [(2.4 * math.cos(t), 2.4 * math.sin(t)) for t in [k * math.pi / 24 for k in range(25)]]
    for face in range(4):
        for (x0, z0), (x1, z1) in zip(pts, pts[1:]):
            k0, k1 = w(z0) / w(0.0), w(z1) / w(0.0)
            def map_face(x, z, k, f=face):
                u, v = x * k, w(z)
                return [(u, -v, z), (v, u, z), (-u, v, z), (-v, -u, z)][f]
            add_line(rings, map_face(x0, z0, k0), map_face(x1, z1, k1))
```

---

## 5. Mẹo Tinh Chỉnh & Khắc Phục Sự Cố Thường Gặp

- **Xử lý thông báo chọn mục tiêu của Copilot (`map.json` / `VLT`):** Khi Copilot phát hiện tệp `map.json` trong thư mục dự án và hỏi hướng ưu tiên, hãy chọn phương án kết hợp (**tách collection render và collection xuất OpenGL**) để giữ nguyên cả chất lượng hình ảnh lẫn khả năng nạp trực tiếp vào bộ dựng C++.
- **Thanh thép bị mảnh hoặc đứt nét khi thu nhỏ:** Nếu kết xuất ở độ phân giải thấp làm mờ các thanh giằng chéo, hãy tăng thông số `bevel_depth` của đối tượng `Tower_Diagonals` từ $0.025$ lên $0.032$.
- **Tối ưu hiệu năng cho ứng dụng OpenGL:** Đảm bảo bước gộp lưới theo vật liệu (`Join by Material`) trong `05_export_opengl.py` được thực thi trước khi xuất tệp; điều này giúp giảm hàng nghìn đối tượng rời rạc xuống chỉ còn khoảng $12$ đến $15$ `Draw Calls` duy nhất trong vòng lặp render C++.
