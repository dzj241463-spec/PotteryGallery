#version 330 core
in vec3 vWorldPosition;
in vec3 vNormal;
in vec2 vUV;
in float vLocalHeight;
out vec4 fragColor;

struct Spotlight {
    vec3 position;
    vec3 target;
};

struct Footprint {
    vec2 center;
    vec2 halfSize;
};

struct PotteryFoot {
    vec3 position;
    float radius;
};

const int spotCount = 6;
const int plinthCount = 4;
const float pi = 3.14159265;
uniform Spotlight uSpots[spotCount];
uniform Footprint uPlinths[plinthCount];
uniform PotteryFoot uFeet[spotCount];
uniform mat4 uLightVP[spotCount + 6];
uniform sampler2DArrayShadow uShadows;
uniform bool uDepthPass;
uniform bool uPlinthTop;
uniform vec3 uRoomLimits;
uniform vec3 uFillPosition;
uniform vec3 uCameraPosition;
uniform float uLightIntensity;
uniform float uSpotLevels[spotCount];
uniform float uStageBlend;
uniform vec3 uColor;
uniform float uRoughness;
uniform float uMicroRelief;
uniform bool uCeramic;
uniform bool uToon;
uniform int uBands;
uniform sampler2D uTexture;
uniform float uTextureStrength;
uniform vec2 uUVScale;
uniform float uEmission;

vec3 glazeNormal(vec3 n, vec2 uv) {
    // Build a local surface frame from position derivatives, even on the rim and inner wall.
    vec3 dx = dFdx(vWorldPosition), dy = dFdy(vWorldPosition);
    vec3 acrossX = cross(dy, n), acrossY = cross(n, dx);
    float area = dot(dx, acrossX);
    vec2 duvdx = dFdx(uv), duvdy = dFdy(uv);
    vec2 stepUV = 1.5 / vec2(textureSize(uTexture, 0));
    vec2 uvX = vec2(stepUV.x, 0.0), uvY = vec2(0.0, stepUV.y);
    float dhdu = (textureGrad(uTexture, uv + uvX, duvdx, duvdy).a -
                  textureGrad(uTexture, uv - uvX, duvdx, duvdy).a) / (2.0 * stepUV.x);
    float dhdv = (textureGrad(uTexture, uv + uvY, duvdx, duvdy).a -
                  textureGrad(uTexture, uv - uvY, duvdx, duvdy).a) / (2.0 * stepUV.y);
    vec2 heightGradient = vec2(dhdu, dhdv);
    vec3 gradient = dot(heightGradient, duvdx) * acrossX + dot(heightGradient, duvdy) * acrossY;
    if (abs(area) < 1e-10) return n;
    return normalize(n - uMicroRelief * gradient / area);
}

vec3 directLight(vec3 n, vec3 v, vec3 l, vec3 base, float roughness) {
    float nl = max(dot(n, l), 0.0);
    if (nl <= 0.0) return vec3(0.0);
    vec3 halfVector = normalize(l + v);
    float nh = max(dot(n, halfVector), 0.0);
    if (uToon) {
        float steps = float(max(uBands, 2) - 1);
        float band = floor(nl * steps + 0.5) / steps;
        return (base * band + vec3(0.22 * step(0.981, nh))) / pi;
    }

    // Dielectric GGX: neutral specular reflection over the colored glaze.
    float nv = max(dot(n, v), 0.001);
    float vh = clamp(dot(v, halfVector), 0.0, 1.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - vh, 5.0);
    float alpha = roughness * roughness;
    float a2 = alpha * alpha;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float distribution = a2 / (pi * d * d);
    float geometry = 2.0 * nl * nv /
        (nl * sqrt(a2 + (1.0 - a2) * nv * nv) + nv * sqrt(a2 + (1.0 - a2) * nl * nl));
    float specular = distribution * geometry * fresnel / (4.0 * nv * nl);
    return (base * (1.0 - fresnel) / pi + vec3(specular)) * nl;
}

float shadowVisibility(int light, vec3 normal) {
    vec4 clip = uLightVP[light] * vec4(vWorldPosition + 0.014 * normal, 1.0);
    if (clip.w <= 0.0) return 1.0;
    vec3 p = clip.xyz / clip.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 1.0;
    vec2 texel = 2.20 / vec2(textureSize(uShadows, 0).xy);
    // Perspective point-light depth has a much smaller range at distant receivers.
    float bias = light < spotCount ? 0.00055 : 0.000018;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += texture(uShadows, vec4(p.xy + vec2(x, y) * texel, float(light), p.z - bias));
    return sum / 9.0;
}

float fillShadowVisibility(vec3 normal) {
    vec3 direction = vWorldPosition - uFillPosition;
    vec3 magnitude = abs(direction);
    int face;
    if (magnitude.x >= magnitude.y && magnitude.x >= magnitude.z)
        face = direction.x >= 0.0 ? 0 : 1;
    else if (magnitude.y >= magnitude.z)
        face = direction.y >= 0.0 ? 2 : 3;
    else
        face = direction.z >= 0.0 ? 4 : 5;
    return shadowVisibility(spotCount + face, normal);
}

float contactLighting(vec3 normal) {
    float visibility = 1.0;
    if (!uCeramic && normal.y > 0.85 && vWorldPosition.y < 0.006) {
        for (int i = 0; i < plinthCount; ++i) {
            vec2 edge = max(abs(vWorldPosition.xz - uPlinths[i].center) - uPlinths[i].halfSize, vec2(0.0));
            visibility = min(visibility, mix(0.40, 1.0, smoothstep(0.0, 0.56, length(edge))));
        }
        float wall = min(uRoomLimits.x - abs(vWorldPosition.x),
            min(vWorldPosition.z - uRoomLimits.y, uRoomLimits.z - vWorldPosition.z));
        visibility *= mix(0.54, 1.0, smoothstep(0.0, 1.4, wall));
    }
    if (uPlinthTop && normal.y > 0.85) {
        for (int i = 0; i < spotCount; ++i) {
            vec3 delta = vWorldPosition - uFeet[i].position;
            float edge = length(delta.xz) - uFeet[i].radius;
            float onLevel = 1.0 - smoothstep(0.04, 0.12, abs(delta.y));
            visibility = min(visibility, 1.0 - onLevel * 0.57 * (1.0 - smoothstep(0.0, 0.25, edge)));
        }
    }
    return visibility;
}

vec3 galleryReflection(vec3 n, vec3 v, float roughness) {
    // Broad reflections from the long ceiling coves and the warm display wall.
    vec3 r = reflect(-v, n);
    float grazing = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 4.0);
    float width = mix(0.095, 0.26, roughness);
    float left = (r.x + 0.54) / width;
    float right = (r.x - 0.54) / width;
    float cove = (exp(-left*left) + exp(-right*right)) * smoothstep(0.12, 0.70, r.y);
    float backdrop = smoothstep(-0.2, 0.68, r.y);
    return (vec3(1.0, 0.91, 0.74) * (0.29 * cove * (1.0 - roughness) + 0.035 * backdrop)
           + vec3(0.052, 0.055, 0.058)) * (0.40 + 0.75 * grazing);
}

void main() {
    if (uDepthPass) return;
    vec3 surfaceNormal = normalize(vNormal);
    if (!gl_FrontFacing) surfaceNormal = -surfaceNormal;
    vec2 uv = vUV * uUVScale;
    vec4 texel = texture(uTexture, uv);
    vec3 base = uColor * mix(vec3(1.0), texel.rgb, uTextureStrength);
    vec3 n = surfaceNormal;
    if (uCeramic && !uToon) n = glazeNormal(n, uv);
    vec3 v = normalize(uCameraPosition - vWorldPosition);
    float roughness = clamp(uRoughness + (texel.a - 0.5) * 0.24, 0.14, 0.92);
    float glaze = 1.0;
    if (uCeramic) {
        glaze = smoothstep(0.035, 0.105, vLocalHeight + (texel.a - 0.5) * 0.14);
        float pooling = clamp((texel.a - 0.5) * 4.2 + 0.5, 0.0, 1.0);
        vec3 glazedBase = base * mix(vec3(0.89, 0.94, 0.96), vec3(1.06, 1.02, 0.99), pooling);
        base = mix(base * 0.32 + vec3(0.13, 0.083, 0.048), glazedBase, glaze);
        roughness = mix(0.77, roughness, glaze);
    }

    vec3 ambient = mix(vec3(0.125, 0.110, 0.092), vec3(0.41, 0.385, 0.335), 0.5 + 0.5 * n.y);
    if (!uCeramic && surfaceNormal.y < -0.8) ambient += vec3(0.22, 0.209, 0.185);
    if (!uCeramic && abs(surfaceNormal.y) < 0.2) {
        float wash = exp(-pow((vWorldPosition.y - 4.4) / 2.0, 2.0));
        ambient += vec3(0.17, 0.141, 0.103) * wash;
    }
    if (!uCeramic && surfaceNormal.y < -0.8) {
        float coveDistance = abs(abs(vWorldPosition.x) - (uRoomLimits.x - 2.96));
        ambient += vec3(0.14, 0.109, 0.070) * exp(-1.35 * coveDistance);
    }
    vec3 light = base * ambient;
    if (uCeramic && !uToon) light += galleryReflection(n, v, roughness) * glaze;
    if (!uCeramic && surfaceNormal.y > 0.9 && vWorldPosition.y < 0.006)
        light += 0.24 * galleryReflection(n, v, roughness);
    vec3 direct = vec3(0.0);
    float outerCone = mix(0.81, 0.914, uStageBlend);
    float innerCone = mix(0.944, 0.975, uStageBlend);
    for (int i = 0; i < spotCount; ++i) {
        vec3 toLight = uSpots[i].position - vWorldPosition;
        float distance2 = dot(toLight, toLight);
        vec3 l = toLight * inversesqrt(max(distance2, 0.001));
        vec3 axis = normalize(uSpots[i].position - uSpots[i].target);
        float cone = smoothstep(outerCone, innerCone, dot(l, axis));
        if (cone > 0.0 && dot(n, l) > 0.0) {
            float power = 45.0 * cone * uSpotLevels[i] / (distance2 + 2.6);
            float visibility = mix(0.10, 1.0, shadowVisibility(i, surfaceNormal));
            direct += vec3(1.0, 0.88, 0.72) * power * visibility
                    * directLight(n, v, l, base, max(roughness, 0.21));
        }
    }
    vec3 fill = uFillPosition - vWorldPosition;
    float fillDistance2 = dot(fill, fill);
    float fillVisibility = mix(0.10, 1.0, fillShadowVisibility(surfaceNormal));
    direct += vec3(0.84, 0.91, 1.0) * (45.0 * mix(1.0, 0.13, uStageBlend) / (fillDistance2 + 14.0))
        * fillVisibility * directLight(n, v, fill * inversesqrt(max(fillDistance2, 0.001)), base, max(roughness, 0.32));
    float contact = contactLighting(surfaceNormal);
    vec3 linearColor = light * contact * mix(1.0, 0.16, uStageBlend)
                     + direct * mix(0.62, 1.0, contact) * uLightIntensity + base * uEmission;
    vec3 mapped = vec3(1.0) - exp(-1.26 * max(linearColor, vec3(0.0)));
    fragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
