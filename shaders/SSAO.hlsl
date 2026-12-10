cbuffer SsaoFrameConstants : register(b0)
{
    float4x4 viewMatrix;
    float4x4 projectionMatrix;
    float4x4 invProjectionMatrix;
    float4 ssaoParams;       // x = radius, y = bias, z = intensity, w = sampleCount
    float4 ssaoRejectParams; // x = depthRejection, y = normalRejection, z = width, w = height
    float4 blurDir;          // xy = texelStep * dir, z = depthReject, w = normalReject
    float4 kernelSamples[32];
};

cbuffer SsaoObjectConstants : register(b1)
{
    float4x4 world;
    float4x4 worldInvTranspose;
    float4x4 viewProjection;
};

Texture2D<float> SceneDepthTex : register(t0);
Texture2D NormalTex : register(t1);
Texture2D NoiseTex : register(t2);
Texture2D AoInputTex : register(t3);

SamplerState PointClamp : register(s0);
SamplerState LinearClamp : register(s1);
SamplerState PointWrap : register(s2);

struct PrepassVertexInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;
    float2 uv : TEXCOORD0;
};

struct PrepassPixelInput
{
    float4 position : SV_POSITION;
    float3 viewNormal : TEXCOORD0;
    float viewDepth : TEXCOORD1;
};

PrepassPixelInput PrepassVS(PrepassVertexInput input)
{
    PrepassPixelInput output;
    float4 wp = mul(float4(input.position, 1.0f), world);
    output.position = mul(wp, viewProjection);
    float3 worldN = normalize(mul(float4(input.normal, 0.0f), worldInvTranspose).xyz);
    output.viewNormal = normalize(mul(float4(worldN, 0.0f), viewMatrix).xyz);
    float4 vp = mul(wp, viewMatrix);
    output.viewDepth = vp.z;
    return output;
}

float4 PrepassPS(PrepassPixelInput input) : SV_TARGET
{
    float3 N = normalize(input.viewNormal);
    return float4(N * 0.5f + 0.5f, input.viewDepth);
}

struct FullscreenInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

FullscreenInput FullscreenVS(uint vertexId : SV_VertexID)
{
    FullscreenInput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.position = float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    output.uv = uv;
    return output;
}

float3 ReconstructViewPos(float2 uv, float depth)
{
    float4 ndc = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f);
    float4 vp = mul(ndc, invProjectionMatrix);
    return vp.xyz / max(vp.w, 1e-5f);
}

float4 SsaoPS(FullscreenInput input) : SV_TARGET
{
    float depth = SceneDepthTex.SampleLevel(PointClamp, input.uv, 0).r;
    if (depth >= 0.9999f)
        return float4(1.0f, 1000.0f, 0.0f, 1.0f);

    float3 viewPos = ReconstructViewPos(input.uv, depth);
    float4 nSample = NormalTex.SampleLevel(PointClamp, input.uv, 0);
    float3 N = normalize(nSample.xyz * 2.0f - 1.0f);

    float2 noiseScale = float2(max(ssaoRejectParams.z, 1.0f) / 4.0f, max(ssaoRejectParams.w, 1.0f) / 4.0f);
    float3 randVec = normalize(NoiseTex.SampleLevel(PointWrap, input.uv * noiseScale, 0).xyz * 2.0f - 1.0f);

    float3 tangent = normalize(randVec - N * dot(randVec, N));
    float3 bitangent = cross(N, tangent);
    float3x3 TBN = float3x3(tangent, bitangent, N);

    float radius = max(ssaoParams.x, 0.05f);
    float bias = ssaoParams.y;
    float intensity = ssaoParams.z;
    int count = clamp((int)(ssaoParams.w + 0.5f), 4, 32);

    float occlusion = 0.0f;
    [loop]
    for (int i = 0; i < count; ++i)
    {
        float3 sDir = mul(kernelSamples[i].xyz, TBN);
        float3 samplePos = viewPos + sDir * radius;

        float4 offset = mul(float4(samplePos, 1.0f), projectionMatrix);
        if (offset.w <= 1e-4f) continue;
        float2 sampleUV = offset.xy / offset.w * float2(0.5f, -0.5f) + 0.5f;
        if (sampleUV.x < 0.0f || sampleUV.x > 1.0f || sampleUV.y < 0.0f || sampleUV.y > 1.0f) continue;

        float sampleDepth = SceneDepthTex.SampleLevel(PointClamp, sampleUV, 0).r;
        if (sampleDepth >= 0.9999f) continue;

        float3 actualPos = ReconstructViewPos(sampleUV, sampleDepth);
        float3 sampleNormal = normalize(NormalTex.SampleLevel(PointClamp, sampleUV, 0).xyz * 2.0f - 1.0f);
        float normalAlign = dot(N, sampleNormal);
        float depthDiff = abs(viewPos.z - actualPos.z);

        // Reject distant silhouettes and coplanar surfaces inside normal threshold
        float rangeCheck = smoothstep(0.0f, 1.0f, radius / max(depthDiff, 1e-4f));
        float normalWeight = (normalAlign > ssaoRejectParams.y) ? 0.5f : 1.0f;
        if (actualPos.z + bias < samplePos.z)
        {
            occlusion += rangeCheck * normalWeight;
        }
    }

    float ao = 1.0f - (occlusion / (float)count);
    ao = saturate(pow(saturate(ao), max(intensity, 0.1f)));
    return float4(ao, viewPos.z, 0.0f, 1.0f);
}

float4 SsaoBlurPS(FullscreenInput input) : SV_TARGET
{
    float4 center = AoInputTex.SampleLevel(PointClamp, input.uv, 0);
    float centerAo = center.r;
    float centerDepth = center.g;
    if (centerDepth > 900.0f)
        return float4(1.0f, centerDepth, 0.0f, 1.0f);

    float3 centerNormal = normalize(NormalTex.SampleLevel(PointClamp, input.uv, 0).xyz * 2.0f - 1.0f);
    float2 stepUv = blurDir.xy;
    float depthReject = max(blurDir.z, 0.01f);
    float normalReject = clamp(blurDir.w, 0.0f, 0.99f);

    static const float weights[5] = { 0.06f, 0.24f, 0.40f, 0.24f, 0.06f };
    float totalWeight = weights[2];
    float accum = centerAo * weights[2];

    [unroll]
    for (int offset = -2; offset <= 2; ++offset)
    {
        if (offset == 0) continue;
        float2 uv = input.uv + stepUv * (float)offset;
        float4 sampleVal = AoInputTex.SampleLevel(LinearClamp, uv, 0);
        float3 sampleN = normalize(NormalTex.SampleLevel(PointClamp, uv, 0).xyz * 2.0f - 1.0f);

        float dDiff = abs(centerDepth - sampleVal.g) / max(depthReject * max(centerDepth * 0.15f, 1.0f), 0.01f);
        float nDot = saturate(dot(centerNormal, sampleN));
        float depthWeight = exp(-dDiff * dDiff * 2.5f);
        float normWeight = nDot >= normalReject ? nDot : 0.0f;

        float w = weights[offset + 2] * depthWeight * normWeight;
        accum += sampleVal.r * w;
        totalWeight += w;
    }

    return float4(saturate(accum / max(totalWeight, 1e-4f)), centerDepth, 0.0f, 1.0f);
}
