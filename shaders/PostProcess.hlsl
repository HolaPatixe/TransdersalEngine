cbuffer PostConstants : register(b0)
{
    float4 bloomParams;      // x = threshold, y = softKnee, z = intensity, w = enabled
    float4 texelParams;      // xy = sourceTexelSize, zw = passScale / outputMode
    float4 exposureParams;   // x = exposure, y = contrast, z = saturation, w = brightness
    float4 gradingParams;    // x = temperature, y = tint, z = sharpening, w = tonemapEnabled
    float4 colorBalance;     // xyz = balance, w = postEnabled
    float4 vignetteParams;   // x = intensity, y = radius, z = smoothness, w = vignetteEnabled
    float4 vignetteExtra;    // xy = center, z = debugMode, w = outputLinearForSharpen
    float4 vignetteColor;    // rgb = color, w = unused
};

Texture2D SourceTex : register(t0);
Texture2D BloomTex : register(t1);
Texture2D AvgLumTex : register(t2);

SamplerState LinearClamp : register(s0);
SamplerState PointClamp : register(s1);

struct PostVSInput
{
    uint vertexId : SV_VertexID;
};

struct PostPSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PostPSInput PostVS(uint vertexId : SV_VertexID)
{
    PostPSInput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.position = float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    output.uv = uv;
    return output;
}

float Luminance(float3 c)
{
    return dot(c, float3(0.2126f, 0.7152f, 0.0722f));
}

float3 ACESFilm(float3 x)
{
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float4 BrightPassPS(PostPSInput input) : SV_TARGET
{
    float3 hdr = SourceTex.SampleLevel(LinearClamp, input.uv, 0).rgb;
    hdr = clamp(hdr, 0.0f, 32.0f);
    float br = max(hdr.r, max(hdr.g, hdr.b));
    float threshold = max(bloomParams.x, 0.05f);
    float knee = threshold * clamp(bloomParams.y, 0.01f, 1.0f);
    float soft = br - threshold + knee;
    soft = clamp(soft, 0.0f, 2.0f * knee);
    soft = (soft * soft) / max(4.0f * knee, 1e-5f);
    float contrib = max(soft, br - threshold) / max(br, 1e-5f);
    return float4(hdr * max(contrib, 0.0f), 1.0f);
}

float4 DownsamplePS(PostPSInput input) : SV_TARGET
{
    float2 d = texelParams.xy;
    float3 c = SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x, -d.y), 0).rgb * 0.25f;
    c += SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x, -d.y), 0).rgb * 0.25f;
    c += SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x,  d.y), 0).rgb * 0.25f;
    c += SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x,  d.y), 0).rgb * 0.25f;
    return float4(max(c, 0.0f), 1.0f);
}

float4 UpsampleBlurPS(PostPSInput input) : SV_TARGET
{
    float2 d = texelParams.xy;
    float3 up = SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x, -d.y), 0).rgb * 1.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv + float2(0.0f, -d.y), 0).rgb * 2.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x, -d.y), 0).rgb * 1.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x, 0.0f), 0).rgb * 2.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv, 0).rgb * 4.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x, 0.0f), 0).rgb * 2.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x,  d.y), 0).rgb * 1.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv + float2(0.0f,  d.y), 0).rgb * 2.0f;
    up += SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x,  d.y), 0).rgb * 1.0f;
    up *= (1.0f / 16.0f);

    float3 prev = BloomTex.SampleLevel(LinearClamp, input.uv, 0).rgb;
    return float4(prev + up, 1.0f);
}

float4 LuminancePS(PostPSInput input) : SV_TARGET
{
    float3 hdr = SourceTex.SampleLevel(LinearClamp, input.uv, 0).rgb;
    float l = clamp(Luminance(hdr), 0.002f, 32.0f);
    return float4(log2(l), 0.0f, 0.0f, 1.0f);
}

float4 LumDownsamplePS(PostPSInput input) : SV_TARGET
{
    float2 d = texelParams.xy;
    float a = SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x, -d.y), 0).r;
    float b = SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x, -d.y), 0).r;
    float c = SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x,  d.y), 0).r;
    float e = SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x,  d.y), 0).r;
    return float4((a + b + c + e) * 0.25f, 0.0f, 0.0f, 1.0f);
}

float3 ApplyColorGrading(float3 col)
{
    // Temperature & Tint in linear white-balance space
    float temp = gradingParams.x;
    float tint = gradingParams.y;
    float3 wb = float3(
        1.0f + temp * 0.16f + tint * 0.06f,
        1.0f - tint * 0.12f,
        1.0f - temp * 0.16f + tint * 0.06f
    );
    col *= max(wb * colorBalance.rgb, 0.05f);

    // Brightness & Contrast around mid-gray
    col += exposureParams.w;
    col = (col - 0.18f) * exposureParams.y + 0.18f;
    col = max(col, 0.0f);

    // Saturation
    float lum = Luminance(col);
    col = max(lerp(float3(lum, lum, lum), col, exposureParams.z), 0.0f);
    return col;
}

float4 PostCompositePS(PostPSInput input) : SV_TARGET
{
    int debugMode = (int)(vignetteExtra.z + 0.5f);
    bool postEnabled = colorBalance.w > 0.5f;
    bool outputLinear = vignetteExtra.w > 0.5f;

    float3 hdr = max(SourceTex.SampleLevel(PointClamp, input.uv, 0).rgb, 0.0f);

    // ViewportViewMode::PostHdr (12)
    if (debugMode == 12)
    {
        float3 col = saturate(hdr);
        return float4(outputLinear ? col : pow(col, 1.0f / 2.2f), 1.0f);
    }

    // ViewportViewMode::PostBloom (13)
    if (debugMode == 13)
    {
        float3 bloom = max(BloomTex.SampleLevel(LinearClamp, input.uv, 0).rgb, 0.0f) * bloomParams.z;
        float3 mapped = ACESFilm(bloom);
        return float4(outputLinear ? mapped : pow(mapped, 1.0f / 2.2f), 1.0f);
    }

    if (!postEnabled)
    {
        float3 mapped = gradingParams.w > 0.5f ? ACESFilm(hdr) : saturate(hdr);
        return float4(outputLinear ? mapped : pow(max(mapped, 0.0f), 1.0f / 2.2f), 1.0f);
    }

    float3 color = hdr * max(exposureParams.x, 0.01f);

    // ViewportViewMode::PostExposure (14)
    if (debugMode == 14)
    {
        float3 vis = saturate(color / (1.0f + color * 0.15f));
        return float4(outputLinear ? vis : pow(vis, 1.0f / 2.2f), 1.0f);
    }

    if (bloomParams.w > 0.5f)
    {
        float3 bloom = max(BloomTex.SampleLevel(LinearClamp, input.uv, 0).rgb, 0.0f);
        color += bloom * max(bloomParams.z, 0.0f);
    }

    if (debugMode != 15) // Skip grading on PostTonemap debug view
    {
        color = ApplyColorGrading(color);
    }

    color = gradingParams.w > 0.5f ? ACESFilm(color) : saturate(color);

    if (debugMode != 15 && vignetteParams.w > 0.5f && vignetteParams.x > 0.001f)
    {
        float2 distVec = input.uv - vignetteExtra.xy;
        float dist = length(distVec) * 1.4142135f;
        float vig = smoothstep(vignetteParams.y, max(vignetteParams.y - vignetteParams.z, 0.001f), dist);
        color = lerp(lerp(color, vignetteColor.rgb, saturate(vignetteParams.x)), color, vig);
    }

    color = saturate(color);
    return float4(outputLinear ? color : pow(color, 1.0f / 2.2f), 1.0f);
}

float4 SharpenOutputPS(PostPSInput input) : SV_TARGET
{
    float2 d = texelParams.xy;
    float3 c = max(SourceTex.SampleLevel(PointClamp, input.uv, 0).rgb, 0.0f);
    float3 n = max(SourceTex.SampleLevel(LinearClamp, input.uv + float2(0.0f, -d.y), 0).rgb, 0.0f);
    float3 s = max(SourceTex.SampleLevel(LinearClamp, input.uv + float2(0.0f,  d.y), 0).rgb, 0.0f);
    float3 e = max(SourceTex.SampleLevel(LinearClamp, input.uv + float2( d.x, 0.0f), 0).rgb, 0.0f);
    float3 w = max(SourceTex.SampleLevel(LinearClamp, input.uv + float2(-d.x, 0.0f), 0).rgb, 0.0f);

    float3 minRgb = min(c, min(min(n, s), min(e, w)));
    float3 maxRgb = max(c, max(max(n, s), max(e, w)));
    float3 avg = (n + s + e + w) * 0.25f;
    float contrast = saturate(max(maxRgb.g - minRgb.g, 0.0f));
    float amount = clamp(gradingParams.z, 0.0f, 1.0f) * lerp(0.55f, 0.15f, contrast);
    float3 sharpened = clamp(c + (c - avg) * amount, minRgb * 0.9f, maxRgb * 1.08f);
    sharpened = saturate(sharpened);
    return float4(pow(sharpened, 1.0f / 2.2f), 1.0f);
}
