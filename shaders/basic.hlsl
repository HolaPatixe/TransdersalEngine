cbuffer Scene : register(b0)
{
    float4x4 viewProjection;
    float4x4 reflectionViewProjection;
    float4 cameraPosition;
    float4 voxelMinimum;
    float4 voxelExtent;
    float4 lightPositionRadius[4];
    float4 lightColorIntensity[4];
    float4 renderParameters;
}

Texture3D<float4> VoxelRadiance : register(t0);
Texture2D<float4> PlanarReflection : register(t1);
SamplerState VoxelSampler : register(s0);

struct VertexInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float4 color : COLOR;
    float3 normal : NORMAL;
    float3 worldPosition : TEXCOORD0;
    float4 reflectionPosition : TEXCOORD1;
};

PixelInput VSMain(VertexInput input)
{
    PixelInput output;
    output.position = mul(float4(input.position, 1.0f), viewProjection);
    output.color = input.color;
    output.normal = input.normal;
    output.worldPosition = input.position;
    output.reflectionPosition = mul(float4(input.position,1.0f),reflectionViewProjection);
    return output;
}

float Hash31(float3 p)
{
    p = frac(p * 0.1031f);
    p += dot(p, p.yzx + 33.33f);
    return frac((p.x + p.y) * p.z);
}

float ValueNoise(float3 p)
{
    float3 cell = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    float n000 = Hash31(cell + float3(0,0,0));
    float n100 = Hash31(cell + float3(1,0,0));
    float n010 = Hash31(cell + float3(0,1,0));
    float n110 = Hash31(cell + float3(1,1,0));
    float n001 = Hash31(cell + float3(0,0,1));
    float n101 = Hash31(cell + float3(1,0,1));
    float n011 = Hash31(cell + float3(0,1,1));
    float n111 = Hash31(cell + float3(1,1,1));
    return lerp(lerp(lerp(n000,n100,f.x),lerp(n010,n110,f.x),f.y),
                lerp(lerp(n001,n101,f.x),lerp(n011,n111,f.x),f.y),f.z);
}

float3 TriplanarNoise(float3 p, float3 n, float scale)
{
    float3 weights = pow(abs(n), 4.0f);
    weights /= max(dot(weights, float3(1.0f,1.0f,1.0f)), 0.0001f);
    float3 px = float3(p.y, p.z, p.x) * scale;
    float3 py = float3(p.x, p.z, p.y) * scale;
    float3 pz = float3(p.x, p.y, p.z) * scale;
    return float3(ValueNoise(px),ValueNoise(py),ValueNoise(pz)) * weights;
}

float Hash21(float2 p)
{
    return Hash31(float3(p.x, p.y, 17.13f));
}

float2 SurfaceUV(float3 p, float3 n)
{
    float3 a = abs(n);
    if (a.y >= a.x && a.y >= a.z) return p.xz;
    if (a.x >= a.z) return p.zy;
    return p.xy;
}

float3 SurfaceTangentU(float3 n)
{
    float3 a = abs(n);
    if (a.y >= a.x && a.y >= a.z) return float3(1,0,0);
    if (a.x >= a.z) return float3(0,0,1);
    return float3(1,0,0);
}

float3 SurfaceTangentV(float3 n)
{
    float3 a = abs(n);
    if (a.y >= a.x && a.y >= a.z) return float3(0,0,1);
    return float3(0,1,0);
}

float CellularCracks(float2 uv)
{
    float2 p = uv * 0.68f;
    float2 cell = floor(p);
    float2 f = frac(p);
    float nearest = 10.0f;
    float second = 10.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float2 offset = float2(x, y);
            float2 neighbor = cell + offset;
            float2 crackPoint = float2(Hash21(neighbor), Hash21(neighbor + float2(29.3f, 71.7f)));
            float distanceToPoint = length(offset + crackPoint - f);
            if (distanceToPoint < nearest)
            {
                second = nearest;
                nearest = distanceToPoint;
            }
            else if (distanceToPoint < second)
            {
                second = distanceToPoint;
            }
        }
    }
    float variableWidth = lerp(0.009f, 0.032f, ValueNoise(float3(uv * 8.7f, 51.3f)));
    return 1.0f - smoothstep(0.006f, variableWidth, second - nearest);
}

float3 PerturbNormal(float3 geometricNormal, float2 uv, float scale, float strength)
{
    float2 stepUV = float2(0.018f, 0.018f);
    float center = ValueNoise(float3(uv * scale, 31.7f));
    float alongU = ValueNoise(float3((uv + float2(stepUV.x, 0)) * scale, 31.7f));
    float alongV = ValueNoise(float3((uv + float2(0, stepUV.y)) * scale, 31.7f));
    float3 tangentU = SurfaceTangentU(geometricNormal);
    float3 tangentV = SurfaceTangentV(geometricNormal);
    float slopeU = (alongU - center) * strength;
    float slopeV = (alongV - center) * strength;
    return normalize(geometricNormal - tangentU * slopeU - tangentV * slopeV);
}

float3 TraceCone(float3 origin, float3 direction, float coneWidth, int maxSteps)
{
    float3 radiance = 0.0f;
    float transmittance = 1.0f;
    float distanceAlongCone = voxelExtent.w * 1.5f;
    const float voxelWorldSize = voxelExtent.w;
    [loop]
    for (int step = 0; step < maxSteps; ++step)
    {
        float3 position = origin + direction * distanceAlongCone;
        float3 uvw = (position - voxelMinimum.xyz) / voxelExtent.xyz;
        if (any(uvw < 0.0f) || any(uvw > 1.0f)) break;

        float diameter = max(voxelWorldSize, distanceAlongCone * coneWidth);
        float lod = clamp(log2(max(1.0f, diameter / voxelWorldSize)), 0.0f, 7.0f);
        float4 voxel = VoxelRadiance.SampleLevel(VoxelSampler, uvw, lod);
        radiance += transmittance * voxel.rgb;
        transmittance *= 1.0f - voxel.a;
        if (transmittance < 0.08f) break;
        distanceAlongCone += max(voxelWorldSize, diameter * 0.72f);
    }
    return radiance;
}

float TraceVisibility(float3 origin, float3 direction, float maxDistance)
{
    float visibility = 1.0f;
    const float3 ray = direction * maxDistance;
    [unroll]
    for (int step=0; step<4; ++step)
    {
        float t = (step + 1.0f) * 0.2f;
        float3 uvw = (origin + ray*t - voxelMinimum.xyz) / voxelExtent.xyz;
        if (any(uvw < 0.0f) || any(uvw > 1.0f)) continue;
        float4 voxel = VoxelRadiance.SampleLevel(VoxelSampler,uvw,0.0f);
        visibility *= 1.0f - voxel.a * (step==0 ? 0.32f : 0.72f);
        if (visibility < 0.12f) break;
    }
    return saturate(visibility);
}

float3 ConcreteAlbedo(float3 baseColor, float3 p, float3 n, out float roughness)
{
    float2 uv = SurfaceUV(p, n);
    float broad = ValueNoise(float3(uv * 0.72f, 2.1f));
    float medium = ValueNoise(float3(uv * 4.7f, 8.4f));
    float fine = ValueNoise(float3(uv * 22.0f, 13.8f));
    float pores = smoothstep(0.59f, 0.84f, fine) * 0.16f;
    float mottling = (broad - 0.5f) * 0.38f + (medium - 0.5f) * 0.23f + (fine - 0.5f) * 0.08f;
    float warpX = ValueNoise(float3(uv * 0.83f, 28.1f));
    float warpY = ValueNoise(float3(uv * 0.83f, 39.4f));
    float2 warpedUV = uv + (float2(warpX, warpY) - 0.5f) * 0.30f;
    float crackBreakup = smoothstep(0.30f, 0.69f, ValueNoise(float3(uv * float2(7.2f, 9.3f), 47.2f)));
    float cracks = CellularCracks(warpedUV) * crackBreakup;
    float grime = 1.0f - smoothstep(0.22f, 1.72f, p.y);
    float dampNoise = ValueNoise(float3(uv.x * 8.0f, uv.y * 0.27f, 42.0f));
    float dampStreaks = smoothstep(0.57f, 0.82f, dampNoise) * (1.0f - smoothstep(0.25f, 3.8f, p.y));
    float seams = 1.0f - (1.0f - smoothstep(0.478f, 0.495f, abs(frac(uv.x * 0.62f) - 0.5f))) * 0.13f;
    float3 color = baseColor * (0.69f + mottling - pores - grime * 0.19f - dampStreaks * 0.12f);
    color *= seams * (1.0f - cracks * 0.30f);
    roughness = lerp(0.96f, 0.76f, saturate(dampStreaks * 0.75f + grime * 0.28f));
    return color;
}

float3 FloorAlbedo(float3 baseColor, float3 p, out float wetness, out float roughness)
{
    float2 tile=p.xz;
    float2 cell=frac(tile*1.15f);
    float edge=min(min(cell.x,1-cell.x),min(cell.y,1-cell.y));
    float seam=1.0f-smoothstep(0.018f,0.035f,edge);
    float tileNoise=Hash31(float3(floor(tile*1.15f),2.0f));
    float puddleNoise=ValueNoise(float3(tile.x*1.35f,0.0f,tile.y*1.35f))*0.58f+ValueNoise(float3(tile.x*3.7f,2.0f,tile.y*3.7f))*0.42f;
    float stains=ValueNoise(float3(tile.x*5.1f,4.0f,tile.y*5.1f));
    wetness=smoothstep(0.37f,0.64f,puddleNoise)*(1.0f-seam*0.78f);
    float scuff=smoothstep(0.70f,0.92f,stains)*0.14f;
    float3 dry=baseColor*(0.69f+tileNoise*0.20f-seam*0.30f-scuff);
    float3 wet=baseColor*(0.28f+tileNoise*0.09f-scuff*0.35f);
    roughness=lerp(0.86f,0.105f,wetness);
    return lerp(dry,wet,wetness*0.90f);
}

float3 MetalAlbedo(float3 baseColor, float3 p, float3 n, out float roughness)
{
    float2 uv = SurfaceUV(p, n);
    float brushed = ValueNoise(float3(uv.x * 3.5f, uv.y * 46.0f, 5.6f));
    float oxidation = ValueNoise(float3(uv * 2.4f, 16.2f));
    float scratches = smoothstep(0.76f, 0.94f, ValueNoise(float3(uv.x * 5.5f, uv.y * 93.0f, 28.4f)));
    roughness = lerp(0.39f, 0.69f, oxidation);
    return baseColor * (0.69f + brushed * 0.27f + oxidation * 0.09f - scratches * 0.17f);
}

float3 WoodAlbedo(float3 baseColor, float3 p, float3 n, out float roughness)
{
    float2 uv = SurfaceUV(p, n);
    float warp = ValueNoise(float3(uv * float2(1.7f, 0.65f), 3.7f));
    float fibers = ValueNoise(float3((uv.x + warp * 0.045f) * 8.0f, uv.y * 0.62f, 12.9f));
    float fineGrain = ValueNoise(float3((uv.x + warp * 0.018f) * 34.0f, uv.y * 0.82f, 24.2f));
    float rings = pow(saturate(0.5f + 0.5f * sin((uv.x + warp * 0.035f) * 54.0f)), 18.0f);
    roughness = 0.72f + fineGrain * 0.12f;
    return baseColor * (0.74f + fibers * 0.34f + fineGrain * 0.08f - rings * 0.11f);
}

float3 PaperAlbedo(float3 baseColor, float3 p, float3 n)
{
    float2 uv = SurfaceUV(p, n);
    float fiber = ValueNoise(float3(uv.x * 8.0f, uv.y * 92.0f, 20.5f));
    float speckle = smoothstep(0.78f, 0.96f, ValueNoise(float3(uv * 27.0f, 37.1f)));
    return baseColor * (0.87f + fiber * 0.17f - speckle * 0.10f);
}

float3 ForestAlbedo(float3 baseColor, float3 p)
{
    float canopy = ValueNoise(float3(p.x * 3.1f, p.y * 5.8f, p.z * 3.1f));
    float needles = ValueNoise(float3(p.x * 31.0f, p.y * 43.0f, p.z * 31.0f));
    float3 foliage = baseColor * (0.69f + canopy * 0.46f + needles * 0.12f);
    float mist = smoothstep(12.7f, 17.2f, p.x) * 0.46f;
    return lerp(foliage, float3(0.075f, 0.115f, 0.105f), mist);
}

float4 PSMain(PixelInput input) : SV_TARGET
{
    float3 geometricNormal = normalize(input.normal);
    float3 normal=geometricNormal;
    float wetness=0.0f;
    float roughness=0.82f;
    float materialSpecular=0.022f;
    float3 albedo=input.color.rgb;
    float materialTag=input.color.a;
    bool floorSurface=materialTag>0.16f && materialTag<0.24f && abs(geometricNormal.y)>0.86f && input.worldPosition.y<0.18f;
    bool concreteSurface=materialTag<0.16f;
    bool metalSurface=materialTag>0.25f && materialTag<0.35f;
    bool woodSurface=materialTag>0.35f && materialTag<0.46f;
    bool glassSurface=materialTag>0.46f && materialTag<0.55f;
    bool paperSurface=materialTag>0.55f && materialTag<0.66f;
    bool forestSurface=input.worldPosition.x>12.6f && input.color.g>input.color.r*1.35f && input.color.g>input.color.b*1.0f && input.color.r<0.12f;
    if(floorSurface)
    {
        albedo=FloorAlbedo(albedo,input.worldPosition,wetness,roughness);
        normal=PerturbNormal(geometricNormal,input.worldPosition.xz,16.0f,0.105f);
        materialSpecular=lerp(0.008f,0.105f,wetness);
    }
    else if(concreteSurface)
    {
        albedo=ConcreteAlbedo(albedo,input.worldPosition,geometricNormal,roughness);
        normal=PerturbNormal(geometricNormal,SurfaceUV(input.worldPosition,geometricNormal),25.0f,0.18f);
        materialSpecular=0.010f;
    }
    else if(metalSurface)
    {
        albedo=MetalAlbedo(albedo,input.worldPosition,geometricNormal,roughness);
        normal=PerturbNormal(geometricNormal,SurfaceUV(input.worldPosition,geometricNormal),42.0f,0.11f);
        materialSpecular=0.115f;
    }
    else if(woodSurface)
    {
        albedo=WoodAlbedo(albedo,input.worldPosition,geometricNormal,roughness);
        normal=PerturbNormal(geometricNormal,SurfaceUV(input.worldPosition,geometricNormal),31.0f,0.075f);
        materialSpecular=0.024f;
    }
    else if(paperSurface)
    {
        albedo=PaperAlbedo(albedo,input.worldPosition,geometricNormal);
        roughness=0.91f;
        materialSpecular=0.008f;
    }
    else if(glassSurface)
    {
        albedo*=0.58f;
        roughness=0.22f;
        materialSpecular=0.12f;
    }
    else if(forestSurface)
    {
        albedo=ForestAlbedo(albedo,input.worldPosition);
        roughness=0.94f;
        materialSpecular=0.006f;
    }
    else if(input.color.r>input.color.g*1.15f && input.color.r>0.22f)
    {
        float grain=TriplanarNoise(input.worldPosition,geometricNormal,5.5f).x;
        albedo*=0.83f+grain*0.26f;
        roughness=0.64f;
        materialSpecular=0.045f;
    }
    if(renderParameters.x>0.5f)
    {
        if(floorSurface)return float4(0,0,0,1);
        float3 mirrorLight=normalize(float3(-0.35f,0.8f,0.48f));
        float3 mirrorColor=albedo*(0.12f+0.88f*saturate(dot(geometricNormal,mirrorLight)));
        if(input.color.g>input.color.r*1.65f && input.color.g>input.color.b*1.2f)mirrorColor+=input.color.rgb*.8f;
        if(input.color.r>input.color.g*2.6f && input.color.r>.45f)mirrorColor+=input.color.rgb*.9f;
        if(input.color.r>.8f && input.color.g>.2f && input.color.g<.5f && input.color.b<.22f)mirrorColor+=input.color.rgb*.5f;
        return float4(mirrorColor,1.0f);
    }
    float3 lightDirection = normalize(float3(-0.35f, 0.8f, 0.48f));
    float3 direct = float3(0.010f, 0.012f, 0.010f) + 0.11f * saturate(dot(normal, lightDirection));
    float3 specular=0.0f;
    float3 viewDirection=normalize(cameraPosition.xyz-input.worldPosition);
    [unroll]
    for (int lightIndex=0; lightIndex<4; ++lightIndex)
    {
        float3 toLight = lightPositionRadius[lightIndex].xyz - input.worldPosition;
        float lightDistance = length(toLight);
        float attenuation = saturate(1.0f - lightDistance / lightPositionRadius[lightIndex].w);
        attenuation *= attenuation;
        float3 lightDir=toLight/max(lightDistance,0.0001f);
        float visibility=TraceVisibility(input.worldPosition+normal*voxelExtent.w*1.35f,lightDir,lightDistance);
        float ndotl=saturate(dot(normal,lightDir));
        float energy=lightColorIntensity[lightIndex].w*attenuation*visibility;
        direct += lightColorIntensity[lightIndex].rgb*energy*ndotl*0.62f;
        float3 halfDir=normalize(lightDir+viewDirection);
        float exponent=lerp(150.0f,8.0f,saturate(roughness));
        float specPower=pow(saturate(dot(normal,halfDir)),exponent);
        specular+=lightColorIntensity[lightIndex].rgb*energy*specPower*materialSpecular;
    }

    float3 helper = abs(normal.y) < 0.92f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    float3 tangent = normalize(cross(helper, normal));
    float3 sideA = normalize(normal * 0.78f + tangent * 0.62f);
    float3 sideB = normalize(normal * 0.78f - tangent * 0.62f);
    float3 origin = input.worldPosition + normal * voxelExtent.w * 1.35f;
    float3 indirect = TraceCone(origin, normal, 0.44f,6) * 0.78f;
    indirect += TraceCone(origin, sideA, 0.72f,5) * 0.30f;
    indirect += TraceCone(origin, sideB, 0.72f,5) * 0.30f;
    float ao=TraceVisibility(origin,normal,1.15f)*0.54f
        +TraceVisibility(origin,sideA,1.15f)*0.23f
        +TraceVisibility(origin,sideB,1.15f)*0.23f;
    float3 reflectedDirection=reflect(-viewDirection,normal);
    float3 reflection=floorSurface?0.0f:TraceCone(input.worldPosition+normal*voxelExtent.w*1.35f,reflectedDirection,0.34f,5);
    if(floorSurface && wetness>0.015f && input.reflectionPosition.w>0.0f)
    {
        float2 reflectionUv=input.reflectionPosition.xy/input.reflectionPosition.w*float2(.5f,-.5f)+.5f;
        if(all(reflectionUv>0.0f)&&all(reflectionUv<1.0f))
        {
            float rippleX=ValueNoise(float3(input.worldPosition.x*3.2f,0.0f,input.worldPosition.z*3.2f));
            float rippleY=ValueNoise(float3(input.worldPosition.x*4.7f,3.0f,input.worldPosition.z*4.7f));
            reflectionUv+=(float2(rippleX,rippleY)-0.5f)*wetness*0.0012f;
            float2 blur=renderParameters.yz*lerp(3.2f,.65f,wetness);
            reflection=PlanarReflection.SampleLevel(VoxelSampler,reflectionUv,0).rgb*.40f;
            reflection+=PlanarReflection.SampleLevel(VoxelSampler,reflectionUv+float2(blur.x,0),0).rgb*.15f;
            reflection+=PlanarReflection.SampleLevel(VoxelSampler,reflectionUv-float2(blur.x,0),0).rgb*.15f;
            reflection+=PlanarReflection.SampleLevel(VoxelSampler,reflectionUv+float2(0,blur.y),0).rgb*.15f;
            reflection+=PlanarReflection.SampleLevel(VoxelSampler,reflectionUv-float2(0,blur.y),0).rgb*.15f;
        }
    }
    float reflectionAmount=floorSurface?wetness*.82f:.035f;
    float3 emission=0.0f;
    if(input.color.g>input.color.r*1.65f && input.color.g>input.color.b*1.2f)
    {
        float phosphor=0.93f+0.07f*sin(input.worldPosition.y*280.0f);
        emission=input.color.rgb*0.62f*phosphor;
    }
    if(input.color.r>input.color.g*2.6f && input.color.r>0.45f) emission=input.color.rgb*0.82f;
    if(input.color.r>0.8f && input.color.g>0.2f && input.color.g<0.5f && input.color.b<0.22f) emission=input.color.rgb*0.45f;
    float3 color = albedo*(direct+indirect*0.36f)*lerp(0.34f,1.0f,ao)+specular+reflection*reflectionAmount+emission;
    float distanceFog=1.0f-exp(-length(cameraPosition.xyz-input.worldPosition)*0.009f);
    color=lerp(color,float3(.035f,.060f,.052f),saturate(distanceFog));
    // ACES filmic + salida sRGB, equivalente al acabado del renderizador Three.js fuente.
    float3 mapped = saturate((color * (2.51f * color + 0.03f)) /
        (color * (2.43f * color + 0.59f) + 0.14f));
    return float4(pow(mapped, 1.0f / 2.2f), 1.0f);
}
