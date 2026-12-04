#pragma once

#include <string>

namespace vlt::shader_sources {

inline constexpr char kSceneVertex[] = R"GLSL(#version 330 core
layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;

uniform mat4 uMvp;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;
uniform mat4 uLightSpaceMatrix;

out vec3 vNormal;
out vec3 vColor;
out vec3 vWorldPosition;

void main() {
    vNormal = normalize(uNormalMatrix * aNormal);
    vColor = aColor;
    vWorldPosition = (uModel * vec4(aPosition, 1.0)).xyz;
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
)GLSL";

inline constexpr char kColorTransform[] = R"GLSL(
uniform float uExposure;
uniform int uToneMappingEnabled;

vec3 applyColorTransform(vec3 linearColor) {
    vec3 exposed = max(linearColor, vec3(0.0)) * exp2(uExposure);
    if (uToneMappingEnabled != 0) {
        exposed = (exposed * (2.51 * exposed + 0.03)) /
                  (exposed * (2.43 * exposed + 0.59) + 0.14);
    } else {
        exposed = clamp(exposed, 0.0, 1.0);
    }
    return pow(clamp(exposed, 0.0, 1.0), vec3(1.0 / 2.2));
}
)GLSL";

inline constexpr char kSceneFragmentDeclarations[] = R"GLSL(
in vec3 vNormal;
in vec3 vColor;
in vec3 vWorldPosition;
out vec4 FragColor;

uniform vec3 uLightDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uAmbientSkyColor;
uniform vec3 uAmbientGroundColor;
uniform vec3 uCameraPosition;
uniform float uMetallic;
uniform float uRoughness;
uniform int uHighlighted;

uniform sampler2DShadow uShadowMap;
uniform mat4 uLightSpaceMatrix;
uniform vec3 uShadowRegionCenter;
uniform float uShadowRegionRadius;
uniform float uShadowTexelSize;
uniform float uShadowTexelWorldSize;
uniform float uShadowBias;
uniform int uPcfRadius;
uniform int uShadowEnabled;
uniform int uDebugMode;

uniform int uFogEnabled;
uniform float uFogDensity;
uniform vec3 uFogColor;

uniform int uMaterialEnabled;
uniform int uMaterialClass;
uniform float uMossAmount;
uniform float uRedWallBloom;
uniform float uArchStain;
uniform float uBumpStrength;
uniform float uRubbleContrast;
// 1 = Cao, 0 = Thap. Chi doi trong so cua cac lop procedural, khong doi hinh
// hoc: muc Thap bo bump, bo hat min va tat dan noise da tu 12 m (mat han 20 m).
uniform int uMaterialQuality;
)GLSL";

inline constexpr char kSceneFragmentMain[] = R"GLSL(
const float kPi = 3.14159265359;

float distributionGGX(vec3 normal, vec3 halfway, float roughness) {
    float alpha = roughness * roughness;
    float alphaSquared = alpha * alpha;
    float normalHalfway = max(dot(normal, halfway), 0.0);
    float denominator = normalHalfway * normalHalfway *
                        (alphaSquared - 1.0) + 1.0;
    return alphaSquared / max(kPi * denominator * denominator, 0.0001);
}

float geometrySchlickGGX(float normalView, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return normalView / max(normalView * (1.0 - k) + k, 0.0001);
}

float geometrySmith(vec3 normal, vec3 view, vec3 light, float roughness) {
    float normalView = max(dot(normal, view), 0.0);
    float normalLight = max(dot(normal, light), 0.0);
    return geometrySchlickGGX(normalView, roughness) *
           geometrySchlickGGX(normalLight, roughness);
}

vec3 fresnelSchlick(float viewHalfway, vec3 reflectanceAtZero) {
    return reflectanceAtZero +
           (1.0 - reflectanceAtZero) *
               pow(1.0 - clamp(viewHalfway, 0.0, 1.0), 5.0);
}

float hashPosition(vec3 position) {
    vec3 permuted = fract(position * 0.1031);
    permuted += dot(permuted, permuted.yzx + 33.33);
    return fract((permuted.x + permuted.y) * permuted.z);
}

float valueNoise(vec3 position) {
    vec3 cell = floor(position);
    vec3 offset = fract(position);
    offset = offset * offset * (3.0 - 2.0 * offset);
    float lower = mix(
        mix(hashPosition(cell), hashPosition(cell + vec3(1.0, 0.0, 0.0)),
            offset.x),
        mix(hashPosition(cell + vec3(0.0, 1.0, 0.0)),
            hashPosition(cell + vec3(1.0, 1.0, 0.0)), offset.x),
        offset.y);
    float upper = mix(
        mix(hashPosition(cell + vec3(0.0, 0.0, 1.0)),
            hashPosition(cell + vec3(1.0, 0.0, 1.0)), offset.x),
        mix(hashPosition(cell + vec3(0.0, 1.0, 1.0)),
            hashPosition(cell + vec3(1.0, 1.0, 1.0)), offset.x),
        offset.y);
    return mix(lower, upper, offset.z);
}

// --- Giai doan 3: vat lieu procedural -------------------------------------
// Mo ta bang tieng Viet nam trong bao cao phase3_report.md. Moi lop nhan
// albedo/roughness, khong doi hinh hoc, khong dung texture.

// fBm value-noise: 4 octave toi da, tan so gap 2.03 lan, bien do giam 1/2.
// Gia tri tra ve ~[0, 0.9] voi trung binh ~0.44 (3 octave).
float fbmNoise(vec3 position, int octaves) {
    float total = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 4; ++i) {
        if (i >= octaves) {
            break;
        }
        total += amplitude * valueNoise(position);
        position = position * 2.03 + vec3(11.3, 7.1, 3.7);
        amplitude *= 0.5;
    }
    return total;
}

// value-noise 2D chi 4 hash (thay vi 8 cua ban 3D). Chi dung cho mat phang
// (da, go, gom) chieu theo truc phap tuyen chiem uu the -> re hon mot nua.
float valueNoise2(vec2 position) {
    vec2 cell = floor(position);
    vec2 offset = fract(position);
    offset = offset * offset * (3.0 - 2.0 * offset);
    float lower = mix(hashPosition(vec3(cell, 0.0)),
                      hashPosition(vec3(cell + vec2(1.0, 0.0), 0.0)),
                      offset.x);
    float upper = mix(hashPosition(vec3(cell + vec2(0.0, 1.0), 0.0)),
                      hashPosition(vec3(cell + vec2(1.0, 1.0), 0.0)),
                      offset.x);
    return mix(lower, upper, offset.y);
}

// Chieu diem len mat phang co phap tuyen gan voi truc X hoac Z.
vec2 planarCoords(vec3 position, vec3 normal) {
    return abs(normal.z) >= abs(normal.x) ? position.xy : position.zy;
}

// Reu chi moc o chan gan nuoc va tren mat huong len. "patch" la truong noise
// da lay san tu lop goi (khong lay mau them) de tiet kiem fragment.
void applyMoss(inout vec3 albedo, inout float roughness, vec3 normal,
               float patchField) {
    float heightBand =
        1.0 - smoothstep(-0.05, 1.15, vWorldPosition.y);  // mat nuoc y=-0.23
    float upness = clamp(normal.y, 0.0, 1.0);
    float moss = uMossAmount * clamp(heightBand * 0.95 + upness * 0.55, 0.0, 1.0);
    moss *= smoothstep(0.30, 0.62, patchField);
    moss = clamp(moss, 0.0, 1.0);
    albedo = mix(albedo, vec3(0.055, 0.085, 0.030), moss * 0.82);
    roughness = mix(roughness, 0.96, moss);
}

// Da xep lop (H01): loang lon + hat min, khong dung luoi vien vi vien da da
// duoc bake sac do trong builder (vertex color).
void shadeStone(inout vec3 albedo, inout float roughness, vec3 normal,
                float distanceToCamera) {
    // Hai lan lay mau: fBm tan so thap (loang lon) + value-noise tan so cao
    // (hat min + vet o). Cac hieu ung khac tai su dung hai truong nay.
    bool lowQuality = (uMaterialQuality == 0);
    vec2 surface = planarCoords(vWorldPosition, normal);
    float large = valueNoise2(surface * 0.9);
    // Hat min chi can mot hash (nhieu trang, khong can noi suy) -> re hon
    // mot lan valueNoise 8 hash. Muc Thap bo han hat min.
    float mid = 0.5;
    if (!lowQuality) {
        mid = hashPosition(vWorldPosition * 7.0);
    }
    // Muc Thap: bien do vach loang giam dan tu 12 m, mat han o 20 m.
    float largeWeight =
        1.0 - (lowQuality ? smoothstep(12.0, 20.0, distanceToCamera) : 0.0);
    albedo *= 1.0 + (large - 0.30) * 0.42 * largeWeight;
    float fineFade = lowQuality
        ? 0.0
        : 1.0 - smoothstep(18.0, 42.0, distanceToCamera);
    albedo *= 1.0 + (mid - 0.5) * 0.22 * fineFade;
    roughness = clamp(roughness + (large - 0.30) * 0.10 * largeWeight,
                      0.04, 1.0);

    // Vet o am chay xuong tu mat duoi vong: chi o mat huong xuong, dai y
    // 1.55-2.35 m (duoi dinh vong).
    float downward = smoothstep(0.5, -0.35, normal.y);
    float archBand = smoothstep(2.35, 1.55, vWorldPosition.y);
    float stain = uArchStain * downward * archBand *
                  smoothstep(0.32, 0.66, large);
    stain = clamp(stain, 0.0, 1.0);
    albedo *= 1.0 - 0.50 * stain;
    roughness = mix(roughness, 0.90, stain);

    applyMoss(albedo, roughness, normal,
              (large - 0.30) * 1.1 + (mid - 0.5) * 0.8 + 0.45);
}

// Da hoc bo ke: khong dung luoi o. fBm tan so cao (~3.4 vong/m, o ~0.3 m)
// cho be mat lo'm chom khong deu; sac do tung khoi da da bake trong builder.
void shadeRubble(inout vec3 albedo, inout float roughness, vec3 normal,
                 float distanceToCamera) {
    float rubble = valueNoise2(planarCoords(vWorldPosition, normal) * 3.4);
    float mid = 0.5;
    if (uMaterialQuality != 0) {
        mid = hashPosition(vWorldPosition * 11.0);
    }
    float detail = uMaterialQuality == 0
        ? 0.0
        : 1.0 - smoothstep(16.0, 40.0, distanceToCamera);
    albedo *= 1.0 + (rubble - 0.30) * 0.62 * clamp(uRubbleContrast, 0.0, 1.0);
    albedo *= 1.0 + (mid - 0.5) * 0.26 * detail;
    roughness = clamp(roughness + (0.5 - rubble) * 0.35, 0.04, 1.0);
    applyMoss(albedo, roughness, normal, rubble + (mid - 0.5) * 0.5);
}

void shadeRedWall(inout vec3 albedo, inout float roughness,
                  float distanceToCamera) {
    float bloomNoise = valueNoise2(vWorldPosition.xy * 1.6);
    // Voi do nhat hon: dich sang do-cam nhat (linear).
    albedo = mix(albedo, vec3(0.50, 0.19, 0.10), 0.30);
    albedo *= 1.0 + (bloomNoise - 0.44) * 0.30;
    // Mang voa trang bong troc: tan so thap (1.6 vong/m) de mang loang rong,
    // nguong cao de chi ~15-20 % dien tich bi bong.
    float lime = smoothstep(0.62, 0.82, valueNoise2(vWorldPosition.xy * 1.6));
    lime = clamp(lime * uRedWallBloom, 0.0, 1.0);
    albedo = mix(albedo, vec3(0.40, 0.35, 0.27), lime * 0.55);
    // Chan tuong dam hon (hoi am), do dan tu 1.15 m len 2.6 m.
    float foot = smoothstep(2.60, 1.15, vWorldPosition.y);
    albedo *= 1.0 - 0.30 * foot;
    roughness = clamp(roughness + lime * 0.06, 0.04, 1.0);
}

// Ngói am duong: hang ngói bam huong doc mai. Dung he truc tai fragment:
// ridge = truc X (nha chay doc cau), downSlope = cross(ridge, normal) nam
// trong mat mai, alongRidge = cross(normal, downSlope). Toa do (u,v) chieu
// xuong mat phang mai nen hang ngói song song bo noc va chay xuong diem mai.
void shadeRoofTile(inout vec3 albedo, inout float roughness, vec3 normal,
                   float distanceToCamera) {
    // Bo noc chay doc truc X nen cross(X, normal) = (0, -n.z, n.y) la vector
    // doc mai; bo qua thanh phan x nho cua phap tuyen de bot mot phep
    // cross + normalize. u chay doc bo noc, v chay tu bo noc xuong diem mai.
    vec3 downSlope = normalize(vec3(0.0, -normal.z, normal.y));
    float u = vWorldPosition.x / 0.30;
    float v = dot(vWorldPosition, downSlope) / 0.17;
    vec2 cell = vec2(floor(u), floor(v));
    cell.x += mod(cell.y, 2.0) * 0.5;  // so le nhu ngói am duong
    float tone = hashPosition(vec3(cell, 3.7));
    float fade = 1.0 - smoothstep(14.0, 40.0, distanceToCamera);
    albedo *= mix(1.0, 0.86 + 0.28 * tone, fade);
    float mossTile = step(tone, 0.12) * uMossAmount;
    albedo = mix(albedo, vec3(0.060, 0.080, 0.030), mossTile * 0.55 * fade);
    roughness = clamp(roughness + (tone - 0.5) * 0.08, 0.04, 1.0);
}

// Gom bo noc (H07): khong dung luoi ngói, chi men xam-nau loang.
void shadeCeramic(inout vec3 albedo, inout float roughness,
                  float distanceToCamera) {
    float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
    albedo = mix(albedo, vec3(luma) * vec3(0.94, 0.89, 0.78), 0.45);
    float blotch = valueNoise2(vWorldPosition.xy * 1.4);
    albedo *= 1.0 + (blotch - 0.5) * 0.24;
    albedo *= 0.95 + 0.10 * hashPosition(vWorldPosition * 0.7);
    roughness = clamp(roughness + (blotch - 0.5) * 0.16, 0.30, 1.0);
}

// Go: van doc truc bang cach nen manh x/z va keo dai y.
void shadeWood(inout vec3 albedo, inout float roughness, vec3 normal,
               float distanceToCamera) {
    float fade = 1.0 - smoothstep(16.0, 40.0, distanceToCamera);
    float grain = valueNoise2(
        planarCoords(vWorldPosition, normal) * vec2(7.0, 0.55));
    float band = abs(fract(grain * 5.0) - 0.5) * 2.0;
    albedo *= 1.0 - 0.22 * band * fade;
    albedo *= 0.94 + 0.12 * smoothstep(-0.2, 1.4, vWorldPosition.y);
    roughness = clamp(roughness + 0.10 * band, 0.04, 1.0);
}

// Bump gia: dao ham cua fBm theo hai tiep tuyen (2 lan lay mau them, e=1.2 cm),
// lech phap tuyen theo gradient. Khong dung normal map.
vec3 perturbNormal(vec3 normal, vec3 position, float strength, float fade) {
    vec3 reference =
        abs(normal.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(reference, normal));
    vec3 bitangent = cross(normal, tangent);
    const float probe = 0.012;
    float base = fbmNoise(position * 5.5, 1);
    float alongT = fbmNoise((position + tangent * probe) * 5.5, 1);
    float alongB = fbmNoise((position + bitangent * probe) * 5.5, 1);
    vec3 gradient = (alongT - base) / probe * tangent +
                    (alongB - base) / probe * bitangent;
    return normalize(normal - strength * gradient * fade);
}

float calculateShadow(vec3 normal, float normalLight) {
    vec3 shadowRegionOffset =
        vWorldPosition - uShadowRegionCenter;
    if (uShadowEnabled == 0 ||
        normalLight <= 0.0 ||
        dot(shadowRegionOffset, shadowRegionOffset) >
            uShadowRegionRadius * uShadowRegionRadius) {
        return 1.0;
    }

    vec3 offsetPosition =
        vWorldPosition + normal * (uShadowBias * 0.25 *
                                   uShadowTexelWorldSize);
    vec4 lightClip = uLightSpaceMatrix * vec4(offsetPosition, 1.0);
    if (lightClip.w <= 0.0) {
        return 1.0;
    }
    vec3 projected = lightClip.xyz / lightClip.w * 0.5 + 0.5;
    if (projected.z < 0.0 || projected.z > 1.0 ||
        any(lessThan(projected.xy, vec2(0.0))) ||
        any(greaterThan(projected.xy, vec2(1.0)))) {
        return 1.0;
    }

    float depthBias = max(
        0.00015,
        uShadowBias * (0.00015 + 0.0015 * (1.0 - normalLight)));
    vec3 comparison = vec3(projected.xy, projected.z - depthBias);
    if (uPcfRadius == 1) {
        // Four bilinear taps reconstruct the uniform 3x3 comparison kernel.
        vec2 kernelOffset = vec2(uShadowTexelSize / 3.0);
        float visibility = 0.0;
        visibility += texture(
            uShadowMap, comparison + vec3(-kernelOffset, 0.0));
        visibility += texture(
            uShadowMap, comparison + vec3(kernelOffset.x, -kernelOffset.y,
                                           0.0));
        visibility += texture(
            uShadowMap, comparison + vec3(-kernelOffset.x, kernelOffset.y,
                                           0.0));
        visibility += texture(
            uShadowMap, comparison + vec3(kernelOffset, 0.0));
        return visibility * 0.25;
    }

    float visibility = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            vec2 sampleUv =
                projected.xy + vec2(float(x), float(y)) * uShadowTexelSize;
            visibility += texture(
                uShadowMap, vec3(sampleUv, projected.z - depthBias));
        }
    }
    return visibility / 25.0;
}

void main() {
    vec3 normal = normalize(vNormal);
    if (!gl_FrontFacing) {
        normal = -normal;
    }
    vec3 light = normalize(uLightDirection);
    float normalLight = max(dot(normal, light), 0.0);
    float shadowVisibility =
        uDebugMode == 2 ? 1.0 : calculateShadow(normal, normalLight);
    if (uDebugMode == 3) {
        float binaryVisibility = shadowVisibility >= 0.5 ? 1.0 : 0.0;
        FragColor = vec4(vec3(binaryVisibility), 1.0);
        return;
    }

    vec3 view = normalize(uCameraPosition - vWorldPosition);
    vec3 halfway = normalize(view + light);
    vec3 albedo = max(vColor, vec3(0.0));
    float metallic = clamp(uMetallic, 0.0, 1.0);
    float roughness = clamp(uRoughness, 0.04, 1.0);
    if (uMaterialEnabled != 0 && uMaterialClass > 0) {
        float materialDistance = distance(uCameraPosition, vWorldPosition);
        if (uMaterialClass == 1) {
            shadeStone(albedo, roughness, normal, materialDistance);
        } else if (uMaterialClass == 2) {
            shadeRubble(albedo, roughness, normal, materialDistance);
        } else if (uMaterialClass == 3) {
            shadeRedWall(albedo, roughness, materialDistance);
        } else if (uMaterialClass == 4) {
            shadeRoofTile(albedo, roughness, normal, materialDistance);
        } else if (uMaterialClass == 5) {
            shadeCeramic(albedo, roughness, materialDistance);
        } else if (uMaterialClass == 6) {
            shadeWood(albedo, roughness, normal, materialDistance);
        }
        if (uBumpStrength > 0.0001 && uMaterialQuality != 0) {
            // Bump chi co y nghia khi nhin gan; tat han sau 18 m de tiet kiem
            // fragment (da do FPS: xem phase3_report.md). Muc "Thap" bo han
            // bump vi day la 3 lan fbmNoise (24 hash) moi fragment.
            float bumpFade =
                1.0 - smoothstep(5.0, 18.0, materialDistance);
            normal = perturbNormal(normal, vWorldPosition, uBumpStrength,
                                   bumpFade);
            normalLight = max(dot(normal, light), 0.0);
        }
    }
    // Lop Generic van dung hat min chung; cac lop procedural da co noise rieng
    // nen bo hat nay de tiet kiem mot lan valueNoise moi fragment.
    float surfaceGrain = 0.5;
    if (uMaterialEnabled == 0 || uMaterialClass == 0) {
        surfaceGrain = valueNoise(vWorldPosition * 0.75);
    }
    float textureWeight = mix(0.05, 0.13, roughness) *
                          (1.0 - 0.65 * metallic);
    albedo *= 1.0 + (surfaceGrain - 0.5) * textureWeight;
    roughness = clamp(
        roughness + (surfaceGrain - 0.5) * 0.08 * roughness, 0.04, 1.0);
    float normalView = max(dot(normal, view), 0.0);
    vec3 reflectanceAtZero = mix(vec3(0.04), albedo, metallic);
    float distribution =
        distributionGGX(normal, halfway, roughness);
    float geometry = geometrySmith(normal, view, light, roughness);
    vec3 fresnel = fresnelSchlick(max(dot(halfway, view), 0.0),
                                  reflectanceAtZero);
    vec3 specular = distribution * geometry * fresnel /
                    max(4.0 * normalView * normalLight, 0.001);
    vec3 diffuseWeight = (vec3(1.0) - fresnel) * (1.0 - metallic);
    vec3 radiance = uSunColor * uSunIntensity;
    vec3 direct = (diffuseWeight * albedo / kPi + specular) *
                  radiance * normalLight * shadowVisibility;
    float hemisphere = normal.y * 0.5 + 0.5;
    vec3 ambientColor =
        mix(uAmbientGroundColor, uAmbientSkyColor, hemisphere);
    vec3 ambientDiffuse = albedo * ambientColor * (1.0 - metallic);
    vec3 ambientSpecular =
        reflectanceAtZero * mix(uAmbientGroundColor, uAmbientSkyColor, 0.35);
    vec3 ambient = ambientDiffuse + ambientSpecular;
    if (uDebugMode == 1) {
        FragColor = vec4(pow(clamp(direct, 0.0, 1.0),
                             vec3(1.0 / 2.2)),
                         1.0);
        return;
    }
    if (uDebugMode == 2) {
        FragColor = vec4(pow(clamp(ambient, 0.0, 1.0),
                             vec3(1.0 / 2.2)),
                         1.0);
        return;
    }
    vec3 shaded = ambient + direct;

    if (uHighlighted != 0) {
        shaded = mix(shaded, vec3(1.0, 0.55, 0.08), 0.45);
    }
    if (uFogEnabled != 0) {
        float distanceToCamera = length(uCameraPosition - vWorldPosition);
        float fogAmount =
            clamp(1.0 - exp(-uFogDensity * distanceToCamera), 0.0, 1.0);
        shaded = mix(shaded, uFogColor, fogAmount);
    }
    FragColor = vec4(applyColorTransform(shaded), 1.0);
}
)GLSL";

inline constexpr char kDepthVertex[] = R"GLSL(#version 330 core
layout (location = 0) in vec3 aPosition;
uniform mat4 uModel;
uniform mat4 uLightSpaceMatrix;
out vec3 vWorldPosition;
void main() {
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);
    vWorldPosition = worldPosition.xyz;
    gl_Position = uLightSpaceMatrix * worldPosition;
}
)GLSL";

inline constexpr char kDepthFragment[] = R"GLSL(#version 330 core
in vec3 vWorldPosition;
uniform vec3 uShadowRegionCenter;
uniform float uShadowRegionRadius;
void main() {
    if (distance(vWorldPosition, uShadowRegionCenter) >
        uShadowRegionRadius) {
        discard;
    }
}
)GLSL";

// --- Luoi mau (wireframe) -----------------------------------------------
// Chi doc thuoc tinh vi tri (location 0) tren VBO chung cua mesh; mau theo
// node gui qua uniform. Ve bang GL_LINES voi danh sach canh da loc o CPU.
inline constexpr char kWireframeVertex[] = R"GLSL(#version 330 core
layout (location = 0) in vec3 aPosition;
uniform mat4 uMvp;
void main() {
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
)GLSL";

// Pre-pass chi ghi depth cho che do "Chi luoi mau": khong ghi mau.
inline constexpr char kWireframeDepthFragment[] = R"GLSL(#version 330 core
void main() {}
)GLSL";

inline constexpr char kWireframeFragmentDeclarations[] = R"GLSL(
out vec4 FragColor;
uniform vec3 uWireframeColor;
uniform float uWireframeOpacity;
// 1 = che do "Chi luoi mau" (nen toi): bo ACES/exposure de mau khong bi
// nhat, chi gamma mot lan. 0 = che do phu len be mat: giu nguyen pipeline cu.
uniform int uWireframeVivid;
)GLSL";

inline constexpr char kWireframeFragmentMain[] = R"GLSL(
void main() {
    if (uWireframeVivid != 0) {
        // Tang do bao hoa quanh do sang (luma) de cac nhom node khac nhau ro
        // tren nen toi; sau do gamma mot lan, khong qua ACES/exposure.
        float luma = dot(uWireframeColor,
                         vec3(0.2126, 0.7152, 0.0722));
        vec3 vivid = mix(vec3(luma), uWireframeColor, 1.30);
        vivid = clamp(vivid, 0.0, 1.0);
        FragColor = vec4(pow(vivid, vec3(1.0 / 2.2)), uWireframeOpacity);
        return;
    }
    // Cung applyColorTransform voi shader be mat: tranh gamma kep, giu mau
    // luoi khop voi anh nen.
    FragColor = vec4(applyColorTransform(uWireframeColor), uWireframeOpacity);
}
)GLSL";

// --- Debug triangulation --------------------------------------------------
// Duong ve rieng, khong dung chung fragment voi luoi mau. Mau duoc gui theo
// tung mesh/node tu wireframeColorForNode() nen giu dung quy uoc palette cua
// luoi mau cu; ba che do wireframe khong bi anh huong. Tang do bao hoa
// quanh luma giong nhanh vivid de canh doc duoc tren be mat, sau do chi gamma
// mot lan (khong ACES/exposure) nen khong bi gamma kep.
inline constexpr char kTriangleDebugFragment[] = R"GLSL(#version 330 core
out vec4 FragColor;
uniform vec3 uTriangleDebugColor;
uniform float uTriangleDebugOpacity;
void main() {
    vec3 color = clamp(uTriangleDebugColor, 0.0, 1.0);
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    vec3 vivid = clamp(mix(vec3(luma), color, 1.30), 0.0, 1.0);
    FragColor = vec4(pow(vivid, vec3(1.0 / 2.2)), uTriangleDebugOpacity);
}
)GLSL";

inline constexpr char kSkyVertex[] = R"GLSL(#version 330 core
out vec2 vNdc;
void main() {
    vec2 position;
    if (gl_VertexID == 0) {
        position = vec2(-1.0, -1.0);
    } else if (gl_VertexID == 1) {
        position = vec2(3.0, -1.0);
    } else {
        position = vec2(-1.0, 3.0);
    }
    vNdc = position;
    gl_Position = vec4(position, 1.0, 1.0);
}
)GLSL";

inline constexpr char kSkyFragmentDeclarations[] = R"GLSL(
in vec2 vNdc;
out vec4 FragColor;
uniform mat4 uInverseViewProjection;
uniform vec3 uCameraPosition;
uniform vec3 uSunDirection;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyTopColor;
uniform vec3 uSkyHorizonColor;
)GLSL";

inline constexpr char kSkyFragmentMain[] = R"GLSL(
void main() {
    vec4 farPoint =
        uInverseViewProjection * vec4(vNdc, 1.0, 1.0);
    vec3 worldPoint = farPoint.xyz / farPoint.w;
    vec3 rayDirection = normalize(worldPoint - uCameraPosition);
    float gradient = smoothstep(0.0, 0.40, max(rayDirection.y, 0.0));
    vec3 sky = mix(uSkyHorizonColor, uSkyTopColor, gradient);
    float sunAlignment =
        max(dot(rayDirection, normalize(uSunDirection)), 0.0);
    float halo = pow(sunAlignment, 24.0) * 0.20;
    float sunDisc = pow(sunAlignment, 384.0);
    sky += uSunColor * uSunIntensity * (halo + sunDisc);
    FragColor = vec4(applyColorTransform(sky), 1.0);
}
)GLSL";

inline constexpr char kShadowDepthDebugFragment[] = R"GLSL(#version 330 core
in vec2 vNdc;
out vec4 FragColor;
uniform sampler2D uShadowDepth;
void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    float depth = texture(uShadowDepth, uv).r;
    FragColor = vec4(vec3(depth), 1.0);
}
)GLSL";

inline std::string composeFragmentShader(const char* declarations,
                                         const char* mainSource) {
    std::string source = "#version 330 core\n";
    source += declarations;
    source += '\n';
    source += kColorTransform;
    source += '\n';
    source += mainSource;
    return source;
}

}  // namespace vlt::shader_sources
