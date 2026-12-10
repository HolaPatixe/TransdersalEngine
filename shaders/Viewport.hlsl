struct GpuLight
{
    float4 positionType;     // xyz = position, w = type (0=Dir,1=Point,2=Spot,3=Rect)
    float4 directionRange;   // xyz = normalized forward dir, w = range
    float4 colorIntensity;   // rgb = color, w = intensity
    float4 spotParams;       // x = cosInner, y = cosOuter, z = rectW, w = rectH
    float4 shadowMeta;       // x = additional-map slice (-1 if none), y = lightIndex, z = primary CSM selector
};

cbuffer FrameConstants : register(b0)
{
    float4x4 viewProjection;
    float4x4 invViewProjection;
    float4x4 viewMatrix;
    float4x4 cascadeViewProjection[4];
    float4 cascadeSplits;    // xyz = first 3 cascade far view depths, w = 4th cascade far depth
    float4 shadowConfig;     // x = shadowTexelSize, y = normalBias, z = pcfRadius, w = activeCascades
    float4 shadowBiasConfig; // x = depthBias, y = slopeBias, z = localShadowTexelSize, w = localShadowSliceCount
    float4x4 localShadowVP[96];
    float4 cameraPosition;   // xyz = camPos, w = time
    float4 fogColor;         // rgb = fogColor, w = fogDensity
    float4 environment;      // x = fogEnabled, y = skyEnabled, z = shadowEnabled, w = lightCount
    float4 sunDirection;     // xyz = dir TO sun, w = viewMode
    float4 aoConfig;         // x = aoEnabled, y = aoIntensity, z = invViewportW, w = invViewportH
    GpuLight lights[16];
};

cbuffer ObjectConstants : register(b1)
{
    float4x4 world;
    float4x4 worldInvTranspose;
    float4 baseColor;        // rgba
    float4 materialParams;   // x = metallic, y = roughness, z = emissiveIntensity, w = opacity
    float4 emissiveColor;    // rgb = emissive, w = flags (bit0: albedoTex, bit1: normalTex, bit2: roughTex, bit3: selected, bit4: useVertexColor,
                             // bit5: metallicTex, bit6: aoTex, bit7: emissiveTex)
    float4 materialExtra;    // xy = UV tiling, zw = UV offset
    float4 materialSurface;  // x = material ambient occlusion, yzw unused
};

cbuffer ShadowPassConstants : register(b2)
{
    float4x4 activeShadowViewProjection;
};

Texture2D AlbedoTex : register(t0);
Texture2D NormalTex : register(t1);
Texture2D RoughnessTex : register(t2);
Texture2DArray<float> ShadowCascadeArray : register(t3);
Texture2DArray<float> LocalShadowArray : register(t4);
Texture2D AoTex : register(t5);
Texture2D MetallicTex : register(t6);
Texture2D MaterialAoTex : register(t7);
Texture2D EmissiveTex : register(t8);

SamplerState LinearWrap : register(s0);
SamplerState PointClamp : register(s1);
SamplerState LinearClamp : register(s2);

static const float PI = 3.14159265359f;

struct MeshVertexInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;
    float2 uv : TEXCOORD0;
};

struct MeshPixelInput
{
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float4 vertexColor : COLOR;
    float2 uv : TEXCOORD2;
    float viewDepth : TEXCOORD3;
};

MeshPixelInput MeshVS(MeshVertexInput input)
{
    MeshPixelInput output;
    float4 wp = mul(float4(input.position, 1.0f), world);
    output.worldPos = wp.xyz;
    output.position = mul(wp, viewProjection);
    output.worldNormal = normalize(mul(float4(input.normal, 0.0f), worldInvTranspose).xyz);
    output.vertexColor = input.color;
    output.uv = input.uv;
    float4 vp = mul(wp, viewMatrix);
    output.viewDepth = vp.z;
    return output;
}

float4 ShadowVS(MeshVertexInput input) : SV_POSITION
{
    float4 wp = mul(float4(input.position, 1.0f), world);
    return mul(wp, activeShadowViewProjection);
}

float DistributionGGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = (NdotH * NdotH) * (a2 - 1.0f) + 1.0f;
    return a2 / max(PI * denom * denom, 0.0001f);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;
    return NdotV / max(NdotV * (1.0f - k) + k, 0.0001f);
}

float GeometrySmith(float NdotV, float NdotL, float roughness)
{
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

float3 FresnelSchlick(float cosTheta, float3 F0)
{
    return F0 + (1.0f - F0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

float SampleCascadeSlice(int slice, float3 worldPos, float3 worldN, float NdotL, out float outDepthDelta)
{
    outDepthDelta = 0.0f;
    float normalOffset = shadowConfig.y * (1.0f + slice * 0.65f) * saturate(1.0f - NdotL);
    float3 biasedPos = worldPos + worldN * normalOffset;
    float4 shadowPos = mul(float4(biasedPos, 1.0f), cascadeViewProjection[slice]);
    float3 proj = shadowPos.xyz / max(shadowPos.w, 0.0001f);
    float2 uv = float2(proj.x * 0.5f + 0.5f, -proj.y * 0.5f + 0.5f);
    if (uv.x <= 0.002f || uv.x >= 0.998f || uv.y <= 0.002f || uv.y >= 0.998f || proj.z <= 0.0f || proj.z >= 1.0f)
        return 1.0f;

    float bias = shadowBiasConfig.x + shadowBiasConfig.y * (1.0f - NdotL);
    float texel = max(shadowConfig.x, 1.0f / 4096.0f) * max(shadowConfig.z, 0.35f);
    float shadow = 0.0f;
    float centerDepth = ShadowCascadeArray.SampleLevel(PointClamp, float3(uv, (float)slice), 0.0f);
    outDepthDelta = proj.z - centerDepth;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float d = ShadowCascadeArray.SampleLevel(PointClamp, float3(uv + float2(x, y) * texel, (float)slice), 0.0f);
            shadow += (proj.z - bias <= d) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}

int SelectCascade(float viewDepth, out float blendFactor)
{
    blendFactor = 0.0f;
    int maxC = clamp((int)(shadowConfig.w + 0.5f), 1, 4);
    float splits[4] = { cascadeSplits.x, cascadeSplits.y, cascadeSplits.z, cascadeSplits.w };
    int idx = maxC - 1;
    for (int i = 0; i < maxC; ++i)
    {
        if (viewDepth <= splits[i])
        {
            idx = i;
            break;
        }
    }
    if (idx < maxC - 1)
    {
        float prevSplit = idx == 0 ? 0.0f : splits[idx - 1];
        float curSplit = splits[idx];
        float band = max((curSplit - prevSplit) * 0.16f, 0.5f);
        blendFactor = saturate((viewDepth - (curSplit - band)) / band);
    }
    return idx;
}

float ComputeCascadedShadowFactor(float3 worldPos, float3 worldN, float viewDepth, float NdotL, out int outCascade, out float outDelta)
{
    outCascade = 0;
    outDelta = 0.0f;
    if (environment.z < 0.5f) return 1.0f;
    int maxC = clamp((int)(shadowConfig.w + 0.5f), 1, 4);
    if (viewDepth > cascadeSplits[maxC - 1])
    {
        outCascade = maxC - 1;
        return 1.0f;
    }

    float blend = 0.0f;
    outCascade = SelectCascade(viewDepth, blend);
    float d0 = 0.0f;
    float s0 = SampleCascadeSlice(outCascade, worldPos, worldN, NdotL, d0);
    outDelta = d0;
    if (blend > 0.01f && outCascade + 1 < maxC)
    {
        float d1 = 0.0f;
        float s1 = SampleCascadeSlice(outCascade + 1, worldPos, worldN, NdotL, d1);
        return lerp(s0, s1, blend);
    }
    return s0;
}

float ComputeLocalShadowFactor(int slice, float3 worldPos, float3 worldN, float NdotL)
{
    if (slice < 0 || slice >= (int)(shadowBiasConfig.w + 0.5f)) return 1.0f;
    float3 biasedPos = worldPos + worldN * (shadowConfig.y * 0.75f * saturate(1.0f - NdotL));
    float4 shadowPos = mul(float4(biasedPos, 1.0f), localShadowVP[slice]);
    if (shadowPos.w <= 0.001f) return 1.0f;
    float3 proj = shadowPos.xyz / shadowPos.w;
    float2 uv = float2(proj.x * 0.5f + 0.5f, -proj.y * 0.5f + 0.5f);
    if (uv.x <= 0.002f || uv.x >= 0.998f || uv.y <= 0.002f || uv.y >= 0.998f || proj.z <= 0.0f || proj.z >= 1.0f)
        return 1.0f;

    float bias = shadowBiasConfig.x * 0.85f + shadowBiasConfig.y * 0.5f * (1.0f - NdotL);
    float texel = max(shadowBiasConfig.z, 1.0f / 2048.0f);
    float shadow = 0.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float d = LocalShadowArray.SampleLevel(PointClamp, float3(uv + float2(x, y) * texel, (float)slice), 0.0f);
            shadow += (proj.z - bias <= d) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}

float ComputePointShadowFactor(int baseSlice, float3 lightPosition, float3 worldPos, float3 worldN, float NdotL)
{
    float3 fromLight = worldPos - lightPosition;
    float3 absDir = abs(fromLight);
    int face;
    if (absDir.x >= absDir.y && absDir.x >= absDir.z)
        face = fromLight.x >= 0.0f ? 0 : 1;
    else if (absDir.y >= absDir.z)
        face = fromLight.y >= 0.0f ? 2 : 3;
    else
        face = fromLight.z >= 0.0f ? 4 : 5;
    return ComputeLocalShadowFactor(baseSlice + face, worldPos, worldN, NdotL);
}

float4 MeshPS(MeshPixelInput input) : SV_TARGET
{
    int flags = (int)(emissiveColor.w + 0.5f);
    bool hasAlbedoTex = (flags & 1) != 0;
    bool hasNormalTex = (flags & 2) != 0;
    bool hasRoughTex = (flags & 4) != 0;
    bool isSelected = (flags & 8) != 0;
    bool useVertexColor = (flags & 16) != 0;
    int viewMode = (int)(sunDirection.w + 0.5f);

    bool hasMetallicTex = (flags & 32) != 0;
    bool hasMaterialAoTex = (flags & 64) != 0;
    bool hasEmissiveTex = (flags & 128) != 0;

    // UV transform shared by every texture channel. Defaults are neutral
    // (tiling 1,1 / offset 0,0), so materials without UV settings are unchanged.
    float2 uv = input.uv * materialExtra.xy + materialExtra.zw;

    float3 albedo = baseColor.rgb;
    if (useVertexColor) albedo *= input.vertexColor.rgb;
    if (hasAlbedoTex)
    {
        float3 texRgb = AlbedoTex.Sample(LinearWrap, uv).rgb;
        albedo *= pow(max(texRgb, 0.0001f), 2.2f);
    }

    float metallic = saturate(materialParams.x);
    if (hasMetallicTex)
    {
        metallic = saturate(metallic * MetallicTex.Sample(LinearWrap, uv).r);
    }

    float roughness = clamp(materialParams.y, 0.04f, 1.0f);
    if (hasRoughTex)
    {
        roughness = clamp(roughness * RoughnessTex.Sample(LinearWrap, uv).g, 0.04f, 1.0f);
    }

    // Material ambient occlusion (scalar) combined with the AO map when assigned.
    float materialAo = saturate(materialSurface.x);
    if (hasMaterialAoTex)
    {
        materialAo *= saturate(MaterialAoTex.Sample(LinearWrap, uv).r);
    }

    float3 N = normalize(input.worldNormal);
    if (hasNormalTex)
    {
        float3 mapN = NormalTex.Sample(LinearWrap, uv).xyz * 2.0f - 1.0f;
        float3 dp1 = ddx(input.worldPos);
        float3 dp2 = ddy(input.worldPos);
        float2 duv1 = ddx(uv);
        float2 duv2 = ddy(uv);
        float det = duv1.x * duv2.y - duv1.y * duv2.x;
        if (abs(det) > 1e-6f)
        {
            float3 dp2perp = cross(dp2, N);
            float3 dp1perp = cross(N, dp1);
            float3 T = dp2perp * duv1.x + dp1perp * duv2.x;
            float3 B = dp2perp * duv1.y + dp1perp * duv2.y;
            float invmax = rsqrt(max(dot(T, T), dot(B, B)) + 1e-8f);
            N = normalize(T * (mapN.x * invmax) + B * (mapN.y * invmax) + N * mapN.z);
        }
        else
        {
            float3 upVec = abs(N.y) < 0.99f ? float3(0, 1, 0) : float3(1, 0, 0);
            float3 T = normalize(cross(upVec, N));
            float3 B = cross(N, T);
            N = normalize(T * mapN.x + B * mapN.y + N * mapN.z);
        }
    }

    float3 emissive = emissiveColor.rgb * materialParams.z;
    if (hasEmissiveTex)
    {
        emissive *= pow(max(EmissiveTex.Sample(LinearWrap, uv).rgb, 0.0001f), 2.2f);
    }
    float alpha = saturate(baseColor.a * materialParams.w);

    // Unlit mode (1)
    if (viewMode == 1)
    {
        float3 unlitCol = albedo + emissive;
        if (isSelected) unlitCol = lerp(unlitCol, float3(0.24f, 0.84f, 0.64f), 0.16f);
        return float4(unlitCol, alpha);
    }

    // Scene Depth debug (6)
    if (viewMode == 6)
    {
        float d = saturate(1.0f - exp(-input.viewDepth * 0.025f));
        return float4(d, d, d, 1.0f);
    }

    float2 screenUV = input.position.xy * aoConfig.zw;
    float aoFactor = 1.0f;
    if (aoConfig.x > 0.5f)
    {
        aoFactor = saturate(AoTex.SampleLevel(LinearClamp, screenUV, 0).r);
    }
    aoFactor *= materialAo;

    // AO Only / AO Raw / AO Blurred debug views (8, 9, 10)
    if (viewMode == 8 || viewMode == 9 || viewMode == 10)
    {
        return float4(aoFactor, aoFactor, aoFactor, 1.0f);
    }

    float3 V = normalize(cameraPosition.xyz - input.worldPos);
    float NdotV = max(dot(N, V), 0.001f);
    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);

    // Material Preview mode (3): neutral 2-light studio rig without shadows or fog
    if (viewMode == 3)
    {
        float3 keyDir = normalize(float3(0.5f, 0.75f, 0.45f));
        float3 fillDir = normalize(float3(-0.6f, 0.25f, -0.5f));
        float3 dirs[2] = { keyDir, fillDir };
        float3 cols[2] = { float3(2.4f, 2.35f, 2.25f), float3(0.55f, 0.68f, 0.82f) };
        float3 studioLo = float3(0, 0, 0);
        for (int s = 0; s < 2; ++s)
        {
            float ndl = max(dot(N, dirs[s]), 0.0f);
            if (ndl <= 0.0f) continue;
            float3 H = normalize(V + dirs[s]);
            float NDF = DistributionGGX(max(dot(N, H), 0.0f), roughness);
            float G = GeometrySmith(NdotV, ndl, roughness);
            float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);
            float3 kD = (1.0f - F) * (1.0f - metallic);
            studioLo += (kD * albedo / PI + (NDF * G * F) / (4.0f * NdotV * ndl + 0.0001f)) * cols[s] * ndl;
        }
        float3 studioAmb = float3(0.14f, 0.16f, 0.18f) * albedo * (1.0f - metallic * 0.4f);
        return float4(studioAmb + studioLo + emissive, alpha);
    }

    float3 Lo = float3(0.0f, 0.0f, 0.0f);
    int count = clamp((int)(environment.w + 0.5f), 0, 16);
    bool debugShadowCaptured = false;
    int debugCascade = 0;
    float debugShadowVal = 1.0f;
    float debugDepthDelta = 0.0f;
    float debugPrimaryNdotL = 1.0f;

    [loop]
    for (int i = 0; i < count; ++i)
    {
        GpuLight light = lights[i];
        int type = (int)(light.positionType.w + 0.5f);
        float3 L = float3(0, 1, 0);
        float attenuation = 1.0f;
        float shadow = 1.0f;

        if (type == 0) // Directional
        {
            L = normalize(-light.directionRange.xyz);
            float rawNdotL = max(dot(N, L), 0.0f);
            if (light.shadowMeta.z > 0.5f)
            {
                shadow = ComputeCascadedShadowFactor(input.worldPos, N, input.viewDepth, rawNdotL, debugCascade, debugDepthDelta);
                debugShadowVal = shadow;
                debugPrimaryNdotL = rawNdotL;
                debugShadowCaptured = true;
            }
            else if (light.shadowMeta.x >= 0.0f)
            {
                shadow = ComputeLocalShadowFactor((int)round(light.shadowMeta.x), input.worldPos, N, rawNdotL);
                if (!debugShadowCaptured) { debugShadowVal = shadow; debugShadowCaptured = true; }
            }
        }
        else if (type == 1) // Point
        {
            float3 toLight = light.positionType.xyz - input.worldPos;
            float dist = length(toLight);
            float range = max(light.directionRange.w, 0.01f);
            if (dist > range) continue;
            L = toLight / max(dist, 0.0001f);
            float ratio = saturate(1.0f - pow(dist / range, 4.0f));
            attenuation = (ratio * ratio) / (1.0f + dist * dist * 0.35f);
            int pointBaseSlice = (int)round(light.shadowMeta.x);
            if (pointBaseSlice >= 0)
            {
                shadow = ComputePointShadowFactor(pointBaseSlice, light.positionType.xyz, input.worldPos, N, max(dot(N, L), 0.0f));
                if (!debugShadowCaptured) { debugShadowVal = shadow; debugShadowCaptured = true; }
            }
        }
        else if (type == 2) // Spot
        {
            float3 toLight = light.positionType.xyz - input.worldPos;
            float dist = length(toLight);
            float range = max(light.directionRange.w, 0.01f);
            if (dist > range) continue;
            L = toLight / max(dist, 0.0001f);
            float theta = dot(L, normalize(-light.directionRange.xyz));
            float epsilon = max(light.spotParams.x - light.spotParams.y, 0.001f);
            float cone = saturate((theta - light.spotParams.y) / epsilon);
            float ratio = saturate(1.0f - pow(dist / range, 4.0f));
            attenuation = cone * (ratio * ratio) / (1.0f + dist * dist * 0.35f);
            int spotSlice = (int)round(light.shadowMeta.x);
            if (spotSlice >= 0)
            {
                shadow = ComputeLocalShadowFactor(spotSlice, input.worldPos, N, max(dot(N, L), 0.0f));
                if (!debugShadowCaptured) { debugShadowVal = shadow; debugShadowCaptured = true; }
            }
        }
        else // Rect analytical closest-point approximation
        {
            float3 rectFwd = normalize(light.directionRange.xyz);
            float3 refUp = abs(rectFwd.y) < 0.99f ? float3(0, 1, 0) : float3(1, 0, 0);
            float3 rectRight = normalize(cross(refUp, rectFwd));
            float3 rectUp = cross(rectFwd, rectRight);
            float3 rel = input.worldPos - light.positionType.xyz;
            float halfW = max(light.spotParams.z, 0.05f) * 0.5f;
            float halfH = max(light.spotParams.w, 0.05f) * 0.5f;
            float clampedX = clamp(dot(rel, rectRight), -halfW, halfW);
            float clampedY = clamp(dot(rel, rectUp), -halfH, halfH);
            float3 closestOnRect = light.positionType.xyz + rectRight * clampedX + rectUp * clampedY;
            float3 toLight = closestOnRect - input.worldPos;
            float dist = length(toLight);
            float range = max(light.directionRange.w, 0.01f);
            if (dist > range) continue;
            L = toLight / max(dist, 0.0001f);
            float facing = saturate(dot(-L, rectFwd));
            float areaScale = clamp(sqrt(max(light.spotParams.z * light.spotParams.w, 0.05f)), 0.35f, 3.0f);
            float ratio = saturate(1.0f - pow(dist / range, 4.0f));
            attenuation = facing * areaScale * (ratio * ratio) / (1.0f + dist * dist * 0.35f);
            int rectSlice = (int)round(light.shadowMeta.x);
            if (rectSlice >= 0)
            {
                shadow = ComputeLocalShadowFactor(rectSlice, input.worldPos, N, max(dot(N, L), 0.0f));
                if (!debugShadowCaptured) { debugShadowVal = shadow; debugShadowCaptured = true; }
            }
        }

        float NdotL = max(dot(N, L), 0.0f);
        if (NdotL <= 0.0f) continue;

        float3 H = normalize(V + L);
        float NDF = DistributionGGX(max(dot(N, H), 0.0f), roughness);
        float G = GeometrySmith(NdotV, NdotL, roughness);
        float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);

        float3 kS = F;
        float3 kD = (1.0f - kS) * (1.0f - metallic);
        float3 numerator = NDF * G * F;
        float denominator = 4.0f * NdotV * NdotL + 0.0001f;
        float3 specular = numerator / denominator;

        float3 radiance = light.colorIntensity.rgb * light.colorIntensity.w * attenuation * shadow;
        Lo += (kD * albedo / PI + specular) * radiance * NdotL;
    }

    // Shadow Map debug (4): visualize direct shadow factor
    if (viewMode == 4)
    {
        return float4(debugShadowVal, debugShadowVal, debugShadowVal, 1.0f);
    }

    // Cascade Index debug (5): visualize cascade split bands over subtle shading
    if (viewMode == 5)
    {
        float3 cColors[4] = {
            float3(0.20f, 0.85f, 0.35f),
            float3(0.95f, 0.85f, 0.20f),
            float3(0.95f, 0.45f, 0.15f),
            float3(0.90f, 0.18f, 0.25f)
        };
        float3 tintC = cColors[clamp(debugCascade, 0, 3)];
        float shade = 0.25f + 0.75f * debugShadowVal;
        return float4(lerp(albedo * 0.35f, tintC, 0.55f) * shade, 1.0f);
    }

    // Bias debug (7): heatmap of depth delta & grazing bias
    if (viewMode == 7)
    {
        float overBias = saturate(-debugDepthDelta * 80.0f);
        float acneRisk = saturate(debugDepthDelta * 120.0f);
        float grazing = saturate(1.0f - debugPrimaryNdotL);
        return float4(acneRisk, 0.25f + 0.5f * grazing, overBias, 1.0f);
    }

    // Hemisphere ambient lighting modulated strictly by Ambient Occlusion
    float hemi = N.y * 0.5f + 0.5f;
    float3 skyAmbient = environment.y > 0.5f ? float3(0.14f, 0.19f, 0.23f) : float3(0.08f, 0.10f, 0.11f);
    float3 groundAmbient = float3(0.05f, 0.06f, 0.06f);
    float3 ambient = lerp(groundAmbient, skyAmbient, hemi) * albedo * (1.0f - metallic * 0.45f) * aoFactor;

    float3 color = ambient + Lo + emissive;

    if (environment.x > 0.5f)
    {
        float dist = length(input.worldPos - cameraPosition.xyz);
        float fogFactor = saturate(1.0f - exp(-fogColor.w * dist));
        color = lerp(color, fogColor.rgb, fogFactor);
    }

    if (isSelected)
    {
        color = lerp(color, float3(0.24f, 0.84f, 0.64f), 0.16f);
    }

    return float4(color, alpha);
}

struct SkyPixelInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float2 ndc : TEXCOORD1;
};

SkyPixelInput SkyVS(uint vertexId : SV_VertexID)
{
    SkyPixelInput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.ndc = uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f);
    output.position = float4(output.ndc, 0.9999f, 1.0f);
    output.uv = uv;
    return output;
}

float SkyHash(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float SkyNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    float a = SkyHash(i);
    float b = SkyHash(i + float2(1, 0));
    float c = SkyHash(i + float2(0, 1));
    float d = SkyHash(i + float2(1, 1));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float4 SkyPS(SkyPixelInput input) : SV_TARGET
{
    int viewMode = (int)(sunDirection.w + 0.5f);
    if (viewMode == 8 || viewMode == 9 || viewMode == 10)
        return float4(1.0f, 1.0f, 1.0f, 1.0f);
    if (viewMode == 3)
        return float4(0.06f, 0.07f, 0.08f, 1.0f);
    if (environment.y < 0.5f)
        return float4(fogColor.rgb * 0.45f, 1.0f);

    float4 farWorld = mul(float4(input.ndc, 1.0f, 1.0f), invViewProjection);
    float3 rayDir = normalize(farWorld.xyz / max(farWorld.w, 0.0001f) - cameraPosition.xyz);

    float upDot = clamp(rayDir.y, -1.0f, 1.0f);
    float skyBand = saturate(upDot * 1.4f);
    float3 zenith = float3(0.024f, 0.058f, 0.105f);
    float3 horizon = fogColor.rgb * 0.55f + float3(0.045f, 0.075f, 0.088f);
    float3 ground = float3(0.025f, 0.032f, 0.035f);
    float3 sky = upDot >= 0.0f
        ? lerp(horizon, zenith, pow(skyBand, 0.65f))
        : lerp(horizon, ground, saturate(-upDot * 3.0f));

    if (upDot > 0.01f)
    {
        float2 cloudUV = rayDir.xz / max(upDot + 0.18f, 0.18f) * 1.6f;
        float n = SkyNoise(cloudUV) * 0.65f + SkyNoise(cloudUV * 2.3f + 4.1f) * 0.35f;
        float clouds = smoothstep(0.62f, 0.88f, n) * smoothstep(0.02f, 0.25f, upDot) * 0.16f;
        sky = lerp(sky, float3(0.26f, 0.31f, 0.34f), clouds);
    }

    float3 sunDir = normalize(sunDirection.xyz);
    float sunAlign = max(dot(rayDir, sunDir), 0.0f);
    float sunGlow = pow(sunAlign, 24.0f) * 0.22f + pow(sunAlign, 240.0f) * 1.1f;
    sky += float3(1.0f, 0.85f, 0.62f) * sunGlow;

    return float4(sky, 1.0f);
}

struct LineVertexInput
{
    float3 position : POSITION;
    float4 color : COLOR;
};

struct LinePixelInput
{
    float4 position : SV_POSITION;
    float4 color : COLOR;
};

LinePixelInput LineVS(LineVertexInput input)
{
    LinePixelInput output;
    output.position = mul(float4(input.position, 1.0f), viewProjection);
    output.color = input.color;
    return output;
}

float4 LinePS(LinePixelInput input) : SV_TARGET
{
    return input.color;
}
