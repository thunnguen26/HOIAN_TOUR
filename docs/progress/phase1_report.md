# Giai đoạn 1: Ánh sáng, bóng đổ, bầu trời

## Đã làm
- File đã sửa/thêm: `CMakeLists.txt`, `src/graphics/DirectionalShadowMap.cpp`,
  `src/graphics/DirectionalShadowMap.h`, `src/graphics/MapShaderSources.h`,
  `src/graphics/Model.cpp`, `src/graphics/Model.h`, `src/scenes/MapScene.cpp`,
  `src/scenes/MapScene.h`, các ảnh `phase1_*.png` trong thư mục này và báo cáo này.
- Tách shader scene, depth-only và sky khỏi `MapScene.cpp` sang
  `src/graphics/MapShaderSources.h`. Sky và scene ghép chung hàm
  `applyColorTransform`: màu vertex đã tuyến tính -> chiếu sáng/fog/highlight
  tuyến tính -> exposure -> ACES tùy chọn -> gamma một lần. Tắt
  `GL_FRAMEBUFFER_SRGB` để tránh gamma kép.
- Shadow pass dùng depth FBO `GL_DEPTH_COMPONENT24`, border depth 1.0,
  `GL_CLAMP_TO_BORDER`, không cull mặt trước. Vùng chiếu là hình cầu tâm
  `(0,0,0)`, bán kính 45 m (đường kính 90 m), chiếu ortho vuông ±45 m; shader
  giới hạn caster/receiver theo đúng hình cầu, không fit AABB hay kéo dài theo
  bóng. Ma trận ánh sáng cố định theo vùng này và snap tâm trong light-space
  theo texel, nên không phụ thuộc camera.
- Depth pass vẽ cây, mái và các mesh khác nhưng bỏ qua đúng node `ENV_Water`;
  water vẫn chạy fragment shader nhận bóng. Shadow factor dùng PCF 3x3 mặc
  định (có 5x5), bias slope-scaled theo góc mặt sáng kết hợp normal offset
  theo kích thước texel.
- Thứ tự vẽ: depth-only shadow pass -> clear -> fullscreen-triangle sky (depth
  test/write tắt) -> model scene có ánh sáng/fog/shadow -> hotspot renderer ->
  ImGui. Picking không đổi. Capture FBO vẫn render scene riêng trước khi
  readback, bỏ ImGui.
- Hướng `uLightDirection` vẫn là hướng từ bề mặt tới nguồn sáng. Nắng mặc định
  được chọn sau ba ảnh thử góc 2 ở elevation 35°: azimuth 0° cho các vệt sáng
  xuyên mái rõ và đều nhất trên sàn; 120° có mảng lốm đốm rõ trên tường đỏ,
  còn 240° cho dải sáng kém đều hơn.
- Sky tuyến tính chuyển từ màu chân trời ấm sang xanh đậm phía trên; halo mặt
  trời theo hướng sun. Fog dùng chính màu tuyến tính chân trời đó. ImGui có
  nhóm “Hiệu ứng”, thêm exposure, lựa chọn 2048/4096 và các chế độ chẩn đoán.
  FPS trong panel dùng trung bình 3 giây theo đồng hồ thực; frame time vẫn là
  mẫu frame gần nhất.
- Vertex layout hiện tại giữ nguyên: stride 36 byte (9 float), location 0
  position (3 float, offset 0), location 1 normal (3 float, offset 12),
  location 2 color (3 float, offset 24); index `uint32_t`, 3 index/triangle.

## Bằng chứng
- Ảnh 1600x900, không chứa ImGui:
  [phase1_view1.png](./phase1_view1.png),
  [phase1_view2.png](./phase1_view2.png),
  [phase1_view3.png](./phase1_view3.png),
  [phase1_view4.png](./phase1_view4.png).
- So với [baseline_view1.png](./baseline_view1.png) và
  [baseline_view2.png](./baseline_view2.png): nền xanh phẳng được thay bằng
  gradient trời xanh-ấm; view 2 thấy rõ các dải sáng/tối ngang trên ván sàn do
  mái và xà che nắng. Ảnh view 1/4 cũng cho thấy ánh sáng ấm và bóng đổ quanh
  cầu/trụ, nhưng bóng trên mặt nước và bờ còn nhẹ.
- Thử hướng nắng góc 2, elevation 35°:
  [azimuth 0°](./phase1_trial_az0_view2.png),
  [azimuth 120°](./phase1_trial_az120_view2.png),
  [azimuth 240°](./phase1_trial_az240_view2.png). Chọn 0° vì vệt sáng trên
  sàn liên tục, dễ đọc và tường ít nhiễu hơn.
- Hai mức elevation:
  [15°](./phase1_view1_low.png) và
  [60°](./phase1_view1_high.png). Chụp thêm
  [shadow-factor debug góc 2](./phase1_shadow_factor_view2.png), trong đó
  trắng là nhận sáng và đen là bị che.
- Kiểm tra bằng mắt: ở góc 2 với hướng mặc định, không thấy acne rõ trên ván,
  lan can và xà; góc 3 không có vùng acne lớn trên bề mặt gỗ. Debug vẫn cho
  thấy các cạnh ngói có răng cưa/đốm nhỏ; ảnh góc 3 cũng còn vài khe trời xanh
  ở mối nối mái. Chưa thể khẳng định các điểm này đều là bóng acne thay vì khe
  hình học, nên không coi là đã loại bỏ hoàn toàn.

## Số liệu
- Tổng tam giác: **267,572**.
- Theo node:
  - `ENV_Foliage`: 9,632
  - `ENV_OldTown`: 34,468
  - `ENV_Quays`: 9,840
  - `ENV_Water`: 2
  - `H01_Masonry`: 7,992
  - `H02_Deck`: 3,052
  - `H03_Timber`: 9,524
  - `H04_Rails`: 4,176
  - `H05_Portals`: 1,944
  - `H06_RoofTiles`: 97,344
  - `H07_Ceramics`: 70,592
  - `H08_Shrine`: 732
  - `H09_Plaque`: 17,290
  - `H10_DoorEyes`: 984
- Vùng phủ bóng: 90 x 90 m, tâm `(0,0,0)`, bán kính 45 m. Texel thế giới:
  2048² = **4.39 cm** (không đạt mục tiêu ~3 cm); 4096² = **2.20 cm**.
  Kích thước vùng phủ, độ phân giải và texel được ghi log khi khởi tạo/đổi
  shadow map.
- FPS đo sau khi đổi góc/chế độ và để phép đo 3 giây hoàn tất. Cùng một bộ
  đếm frame và thời gian thực 3 giây dùng cho cả UI và title:

  | Góc | Baseline (shadow/sky/fog off) | Đầy đủ 2048² | Đầy đủ 4096² |
  | --- | ---: | ---: | ---: |
  | View 1 | 115.9 FPS | 100.3 FPS | 100.4 FPS |
  | View 2 | 76.3 FPS | 66.0 FPS | 66.3 FPS |
  | View 3 | 88.5 FPS | 73.9 FPS | 74.1 FPS |
  | View 4 | 97.3 FPS | 82.0 FPS | 82.1 FPS |

  Kết quả này đạt mục tiêu >=60 FPS ở view 1 và 2 với 2048². FPS phụ thuộc
  tải nền và driver; frame time vẫn là mẫu frame tức thời. Các phép đo Phase 0
  là tức thời, không so sánh trực tiếp được với bảng này. Lưu ý: bảng đo được
  lấy trước chỉnh sửa cuối của khoảng lấy mẫu PCF 3x3; build/test hiện tại đã
  xác nhận chỉnh sửa đó, nhưng chưa đo lại FPS riêng sau thay đổi này.
- Test: **5/5 pass** (`map_loader`, `model_asset`, `picking`, `input_state`,
  `camera_controls`). Build `cmake --build build-mingw` thành công.

## Tham số chỉnh trong ImGui
- Bật/tắt shadow, fog, ACES tone mapping, sky và shadow-factor debug.
- Sun azimuth/elevation/intensity; shadow bias; fog density; exposure (EV).
- PCF 3x3/5x5 và shadow map 2048²/4096².
- F1 chọn cấu hình baseline (tắt shadow/sky/fog); F2 cấu hình đầy đủ 2048;
  F3 đổi 2048/4096. F4/F5/F6 chụp direct×shadow ở góc 1 với azimuth
  0°/90°/270°; G chụp ambient-only, F7/H chụp shadow factor ở góc 2/3, J
  chụp depth góc 2. F8/F9 giữ chụp elevation cao/thấp; F10 chụp bốn góc GĐ1b.

## Rủi ro / việc dở
- **CHƯA ĐẠT tiêu chí hình ảnh GĐ 1.** Các vệt bóng trên sàn góc 2 đạt rõ,
  nhưng bóng mái đổ xuống mặt nước/bờ và bóng giữa các nhà chưa đủ rõ trong
  ảnh để xác nhận yêu cầu. Còn khe xanh và chi tiết răng cưa ở một số mép mái;
  cần phân biệt khe hình học với light leak/acne rồi hiệu chỉnh bias/mesh.
- Mặc định 2048² có texel 4.39 cm; 4096² đạt 2.20 cm. Giữ 2048² làm mặc định,
  người dùng có thể bật 4096² khi ưu tiên độ phân giải bóng.
- Chưa có phép đo định lượng jitter tự động; ma trận light-space không dùng
  camera và đã snap theo texel, nhưng cần kiểm tra chuyển động dài hơn trên máy
  đích.

## Giai đoạn 1b — tối ưu và chẩn đoán

### Tối ưu FPS
- Shadow map được cache. Depth-only pass chỉ chạy lại khi azimuth/elevation,
  bán kính vùng phủ hoặc độ phân giải thay đổi; mỗi lần chạy lại được ghi log
  kèm thời gian pass.
- Texture bóng dùng `sampler2DShadow`, `GL_COMPARE_REF_TO_TEXTURE`,
  `GL_LEQUAL`, lọc `GL_LINEAR`, depth `GL_DEPTH_COMPONENT24` và border depth
  1.0. PCF 3x3 dùng bốn tap bilinear phần cứng; PCF 5x5 giữ 25 tap.
- Fragment shader bỏ lấy mẫu bóng khi N·L <= 0, pixel nằm ngoài hình cầu hoặc
  ngoài frustum ánh sáng.
- FPS 3 giây đo thống nhất (bảng trên) cho thấy view 2 tăng từ khoảng 36 FPS
  ở phép đo GĐ1 cũ lên 66 FPS ở cả hai độ phân giải; trên cùng máy hiện tại
  mức 2048 đạt yêu cầu >=60 FPS. Đây là quan sát máy cục bộ, không phải bảo đảm
  cho mọi GPU.

### Chẩn đoán hình ảnh
- Bốn góc 1600x900, không có ImGui: [view 1](./phase1b_view1.png),
  [view 2](./phase1b_view2.png), [view 3](./phase1b_view3.png),
  [view 4](./phase1b_view4.png). Bộ này được chụp lại sau chỉnh sửa cuối PCF.
- Các ảnh debug và crop bên dưới được giữ từ lượt chẩn đoán trước chỉnh sửa
  offset PCF 3x3; kết luận hình học (khe trời ở mái, mạch đá bờ) không phụ
  thuộc offset này, nhưng chưa chụp lại các ảnh debug sau chỉnh sửa.
- Chế độ “nắng trực tiếp x shadow factor”:
  [azimuth 0°](./phase1b_direct_shadow_az0_view1.png),
  [azimuth 90°](./phase1b_direct_shadow_az90_view1.png),
  [azimuth 270°](./phase1b_direct_shadow_az270_view1.png). Azimuth 90° cho
  biên bóng riêng biệt và dễ đọc hơn đồng thời trên mặt nước và mép bờ trong
  các ảnh này; 270° tạo mảng bóng rộng nhưng che lấp nhiều chi tiết bờ; 0°
  không thể hiện được biên bóng nước/bờ rõ. Đây là hướng đề xuất để thử trong
  lần chỉnh ánh sáng được duyệt tiếp theo, chưa đổi mặc định 0°.
- Chế độ [ambient-only góc 1](./phase1b_ambient_view1.png), [shadow factor
  góc 2](./phase1b_shadow_factor_view2.png), [shadow factor góc
  3](./phase1b_shadow_factor_view3.png) và [shadow depth góc
  2](./phase1b_shadow_depth_view2.png) được chụp riêng; debug không thay đổi
  ánh sáng của chế độ thường.
- Tỉ lệ trực tiếp/ambient ước tính trên mặt ngang khuếch tán trung tính,
  elevation 35°, intensity 1.5: với nắng trực tiếp, `N·L = sin(35°) ≈ 0.574`;
  thành phần diffuse nắng trung bình theo luminance xấp xỉ 0.23 so với ambient
  0.30, tức khoảng **0.76:1**. Trong bóng, shadow factor triệt direct nên tỉ
  lệ còn **0:1**; ambient vẫn giữ nguyên. Đây là phép tính từ công thức shader,
  không phải đo pixel vật liệu thực (albedo/metallic khác nhau sẽ đổi tỉ lệ).
- Crop mái 4x: [ảnh thường](./phase1b_roof_gap_normal_4x.png) có vùng trời xanh
  xuyên qua, còn [shadow-factor](./phase1b_roof_gap_shadow_factor_4x.png) cho
  thấy vùng đó không có mặt hình học để nhận bóng. Đây là **khe hình học**,
  không phải light leak. Vị trí nằm ở phần giao mái/ngói; các node GLB có khả
  năng liên quan là `H06_RoofTiles` và `H07_Ceramics`, nhưng crop hiện tại
  không đủ để gán chính xác mặt khe cho một node đơn lẻ.
- [Vạch ngang góc trái dưới, phóng 4x](./phase1b_view2_lower_left_line_4x.png)
  là các đường thẳng khớp với mạch bậc/viên xây của `ENV_Quays`; đây là hình
  học bờ, không phải shadow acne.
- Kiểm tra MSAA: cửa sổ chính không đặt `GLFW_SAMPLES`; capture FBO cũng là
  single-sample color texture + depth renderbuffer. Đề xuất (chưa triển khai):
  yêu cầu 4x qua `glfwWindowHint(GLFW_SAMPLES, 4)` trước tạo cửa sổ; FBO chụp
  dùng color/depth multisample attachments, sau render resolve bằng
  `glBlitFramebuffer` sang FBO RGBA8 1600x900 trước `glReadPixels`. Tốn thêm
  bộ nhớ/băng thông xấp xỉ theo số mẫu và thêm resolve; ước tính giảm khoảng
  10–30% FPS tùy GPU/cảnh, cần benchmark thực tế.

### Kết luận và điểm chờ duyệt
- Tối ưu đo được đạt >=60 FPS ở 2048² trên bốn góc của máy thử. Tuy nhiên,
  tiêu chí hình ảnh GĐ1 vẫn **CHƯA ĐẠT**: bóng trên nước/bờ và giữa các nhà
  chưa đủ rõ ở chế độ thường; khe mái đã xác định là hình học. Không thay đổi
  ánh sáng mặc định hoặc hình học ở GĐ1b. Chờ duyệt hướng sửa tiếp theo, ưu
  tiên thử azimuth 90° rồi xử lý khe mái riêng.
