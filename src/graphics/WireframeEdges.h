#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace vlt {

// Tham so loc canh cho che do luoi mau. Khong phu thuoc OpenGL de unit-test.
struct WireframeEdgeOptions {
    // Canh chung dung 2 tam giac co goc giua hai phap tuyen <= nguong nay bi
    // coi la duong cheo dong phang va bi loai. 12-15 do la gia tri thuc te.
    float creaseAngleDegrees = 13.0f;
    // Buoc luong tu hoa toa do (world unit) khi ghep cap diem dau-cuoi.
    // 1e-4 m = 0.1 mm: du nho de khong gop hai diem khac nhau, du lon de gop
    // cac dinh trung vi da bi tach do normal/mau khac nhau.
    float quantization = 1e-4f;
};

// Tra ve danh sach chi so (moi cap 2 uint32_t la mot doan GL_LINES) tro vao
// chinh mang vertex goc 9 float/dinh (position 3, normal 3, color 3). Nho vay
// VBO vi tri cua mesh duoc tai su dung, khong nhan doi du lieu dinh.
//
// Contract voi du lieu loi:
// - Tam giac co index ngoai pham vi hoac dien tich ~0 bi bo qua hoan toan,
//   khong crash.
// - Canh bien (1 tam giac), canh non-manifold (>2 tam giac) luon duoc giu.
// - Canh chung dung 2 tam giac: giu khi goc giua hai phap tuyen mat lon hon
//   nguong (net gap/crease), loai khi nho hon hoac bang (duong cheo phang).
std::vector<std::uint32_t> buildWireframeEdgeIndices(
    const std::vector<float>& vertices,
    const std::vector<std::uint32_t>& indices,
    const WireframeEdgeOptions& options = {});

// Danh sach canh cho che do DEBUG triangulation: giu ca ba canh cua moi tam
// giac, ke ca duong cheo giua hai tam giac dong phang. Khong loc theo phap
// tuyen va khong goi buildWireframeEdgeIndices, nen ket qua cua luoi mau cu
// khong bi anh huong.
//
// Moi cap 2 uint32_t la mot doan GL_LINES tro vao mang vertex goc (stride 9
// float). Canh trung duoc khu bang khoa vo huong tren toa do da luong tu hoa:
// hai tam giac ke nhau chia se mot canh, hoac dinh trung toa do nhung bi tach
// do normal/mau khac nhau, chi sinh mot doan duy nhat. Thu tu doan on dinh
// theo lan xuat hien dau tien. Index ngoai pham vi va tam giac suy bien bi bo
// qua an toan, cung quy uoc voi ham loc canh o tren.
std::vector<std::uint32_t> buildTriangleEdgeIndices(
    const std::vector<float>& vertices,
    const std::vector<std::uint32_t>& indices,
    float quantization = 1e-4f);

// Mau co dinh theo ten node GLB (khong ngau nhien theo canh), tra ve o khong
// gian tuyen tinh de di qua dung applyColorTransform cua pipeline hien tai.
glm::vec3 wireframeColorForNode(const std::string& nodeName);

}  // namespace vlt
