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
    float surfaceGrain = valueNoise(vWorldPosition * 0.75);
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
