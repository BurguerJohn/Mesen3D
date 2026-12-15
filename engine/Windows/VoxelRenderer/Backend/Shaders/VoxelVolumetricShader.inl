const char VoxelVolumetricShader[] = R"(
cbuffer VolumetricConstants
{
    uint2 g_VolumetricTraceSize;
    uint g_VolumetricDenoiseStep;
    uint g_VolumetricStepCount;
    float3 g_VolumetricCameraPosition;
    float g_VolumetricTanHalfFieldOfView;
    float3 g_VolumetricCameraRight;
    float g_VolumetricAspectRatio;
    float3 g_VolumetricCameraUp;
    float g_VolumetricNearPlane;
    float3 g_VolumetricCameraForward;
    float g_VolumetricFarPlane;
    float3 g_VolumetricLightDirection;
    float g_VolumetricEmulatedSeconds;
    float3 g_VolumetricDirectionalRadiance;
    float g_VolumetricPadding0;
    uint g_VolumetricEnabled;
    float g_VolumetricScatteringStrength;
    float g_VolumetricDensity;
    float g_VolumetricAnisotropy;
    float g_VolumetricMaxDistanceVoxels;
    float g_VolumetricNoiseStrength;
    float g_VolumetricNoiseScaleVoxels;
    float g_VolumetricNoiseSpeedVoxelsPerSecond;
    float3 g_VolumetricShadowRight;
    float g_VolumetricShadowMinimumU;
    float3 g_VolumetricShadowUp;
    float g_VolumetricShadowMinimumV;
    float3 g_VolumetricShadowForward;
    float g_VolumetricShadowMinimumDepth;
    float3 g_VolumetricShadowInverseExtent;
    float g_VolumetricShadowTexelWorldSize;
    uint g_VolumetricShadowEnabled;
    float g_VolumetricShadowStrength;
    float g_VolumetricShadowAngularRadius;
    float g_VolumetricShadowDepthBias;
};

Texture2D<float4> g_VolumetricPositionDepth;
Texture2D<uint> g_VolumetricSurfaceData;
Texture2D<float2> g_VolumetricBlueNoise;
Texture2D<float> g_VolumetricShadowMap;
RWTexture2D<float4> g_VolumetricOutput;

Texture2D<float4> g_VolumetricFilterPositionDepth;
Texture2D<uint> g_VolumetricFilterSurfaceData;
Texture2D<float4> g_VolumetricFilterInput;
RWTexture2D<float4> g_VolumetricFilterOutput;

float VolumetricHash(float3 value)
{
    value = frac(value * 0.1031);
    value += dot(value, value.yzx + 33.33);
    return frac((value.x + value.y) * value.z);
}

float VolumetricValueNoise(float3 position)
{
    float3 cell = floor(position);
    float3 fractionValue = frac(position);
    float3 blend = fractionValue * fractionValue *
        (3.0 - 2.0 * fractionValue);
    float n000 = VolumetricHash(cell);
    float n100 = VolumetricHash(cell + float3(1.0, 0.0, 0.0));
    float n010 = VolumetricHash(cell + float3(0.0, 1.0, 0.0));
    float n110 = VolumetricHash(cell + float3(1.0, 1.0, 0.0));
    float n001 = VolumetricHash(cell + float3(0.0, 0.0, 1.0));
    float n101 = VolumetricHash(cell + float3(1.0, 0.0, 1.0));
    float n011 = VolumetricHash(cell + float3(0.0, 1.0, 1.0));
    float n111 = VolumetricHash(cell + float3(1.0, 1.0, 1.0));
    float lower = lerp(lerp(n000, n100, blend.x),
        lerp(n010, n110, blend.x), blend.y);
    float upper = lerp(lerp(n001, n101, blend.x),
        lerp(n011, n111, blend.x), blend.y);
    return lerp(lower, upper, blend.z);
}

float VolumetricShadowComparison(float2 pixel, float receiverDepth,
    int2 shadowSize)
{
    int2 minimumSample = clamp(int2(floor(pixel)), int2(0, 0),
        shadowSize - 1);
    int2 maximumSample = min(minimumSample + 1, shadowSize - 1);
    float2 fractionValue = frac(pixel);
    float first = receiverDepth <=
        g_VolumetricShadowMap.Load(int3(minimumSample, 0)) +
            g_VolumetricShadowDepthBias ? 1.0 : 0.0;
    float second = receiverDepth <=
        g_VolumetricShadowMap.Load(int3(maximumSample.x,
            minimumSample.y, 0)) + g_VolumetricShadowDepthBias ? 1.0 : 0.0;
    float third = receiverDepth <=
        g_VolumetricShadowMap.Load(int3(minimumSample.x,
            maximumSample.y, 0)) + g_VolumetricShadowDepthBias ? 1.0 : 0.0;
    float fourth = receiverDepth <=
        g_VolumetricShadowMap.Load(int3(maximumSample, 0)) +
            g_VolumetricShadowDepthBias ? 1.0 : 0.0;
    return lerp(lerp(first, second, fractionValue.x),
        lerp(third, fourth, fractionValue.x), fractionValue.y);
}

float VolumetricShadowVisibility(float3 worldPosition)
{
    if(g_VolumetricShadowEnabled == 0u) return 1.0;
    float3 shadowPosition = float3(
        (dot(worldPosition, g_VolumetricShadowRight) -
            g_VolumetricShadowMinimumU) *
            g_VolumetricShadowInverseExtent.x,
        (dot(worldPosition, g_VolumetricShadowUp) -
            g_VolumetricShadowMinimumV) *
            g_VolumetricShadowInverseExtent.y,
        (dot(worldPosition, g_VolumetricShadowForward) -
            g_VolumetricShadowMinimumDepth) *
            g_VolumetricShadowInverseExtent.z
    );
    if(any(shadowPosition < 0.0) || any(shadowPosition > 1.0)) return 1.0;
    uint shadowWidth = 0u;
    uint shadowHeight = 0u;
    g_VolumetricShadowMap.GetDimensions(shadowWidth, shadowHeight);
    int2 shadowSize = int2(max(uint2(shadowWidth, shadowHeight), 1u));
    float2 pixel = shadowPosition.xy * float2(shadowSize) - 0.5;
    return VolumetricShadowComparison(pixel, shadowPosition.z, shadowSize);
}

[numthreads(8, 8, 1)]
void volumetricLightingCS(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy >= g_VolumetricTraceSize)) return;
    if(g_VolumetricEnabled == 0u ||
        g_VolumetricScatteringStrength <= 0.0001 ||
        g_VolumetricDensity <= 0.0001 ||
        dot(g_VolumetricDirectionalRadiance,
            g_VolumetricDirectionalRadiance) <= 0.000001) {
        g_VolumetricOutput[id.xy] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float2 uv = (float2(id.xy) + 0.5) /
        float2(max(g_VolumetricTraceSize, 1u));
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float3 reconstructedDirection = normalize(
        g_VolumetricCameraForward +
        g_VolumetricCameraRight * ndc.x *
            g_VolumetricAspectRatio * g_VolumetricTanHalfFieldOfView +
        g_VolumetricCameraUp * ndc.y *
            g_VolumetricTanHalfFieldOfView
    );
    uint surface = g_VolumetricSurfaceData.Load(int3(id.xy, 0));
    float3 rayDirection = reconstructedDirection;
    float rayLength = min(g_VolumetricMaxDistanceVoxels,
        g_VolumetricFarPlane);
    if(surface != 0u) {
        float3 endpoint = g_VolumetricPositionDepth.Load(int3(id.xy, 0)).xyz;
        float3 delta = endpoint - g_VolumetricCameraPosition;
        float endpointDistance = length(delta);
        if(endpointDistance > 0.0001) rayDirection = delta / endpointDistance;
        rayLength = min(rayLength, endpointDistance);
    }
    if(rayLength <= g_VolumetricNearPlane) {
        g_VolumetricOutput[id.xy] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    uint stepCount = clamp(g_VolumetricStepCount, 1u, 24u);
    float marchLength = rayLength - g_VolumetricNearPlane;
    float stepLength = marchLength / float(stepCount);
    float jitter = g_VolumetricBlueNoise.Load(int3(id.xy & 63u, 0)).x;
    float3 sunDirection = -normalize(g_VolumetricLightDirection);
    float phaseCosine = clamp(dot(rayDirection, sunDirection), -1.0, 1.0);
    float anisotropy = clamp(g_VolumetricAnisotropy, 0.0, 0.9);
    float phaseDenominator = max(1.0 + anisotropy * anisotropy -
        2.0 * anisotropy * phaseCosine, 0.04);
    float phase = clamp((1.0 - anisotropy * anisotropy) /
        pow(phaseDenominator, 1.5), 0.20, 3.0);
    float3 scatteringSource = g_VolumetricDirectionalRadiance *
        g_VolumetricScatteringStrength * phase;
    float baseExtinction = g_VolumetricDensity / 160.0;
    float noiseScale = max(g_VolumetricNoiseScaleVoxels, 8.0);
    float3 drift = float3(0.84, 0.31, 0.17) *
        g_VolumetricEmulatedSeconds *
        g_VolumetricNoiseSpeedVoxelsPerSecond;
    float transmittance = 1.0;
    float3 accumulated = 0.0;

    [loop]
    for(uint step = 0u; step < stepCount; step++) {
        float distanceAlongRay = g_VolumetricNearPlane +
            (float(step) + jitter) * stepLength;
        float3 worldPosition = g_VolumetricCameraPosition +
            rayDirection * distanceAlongRay;
        float noise = VolumetricValueNoise((worldPosition + drift) /
            noiseScale);
        float densityModulation = lerp(1.0, 0.55 + 0.90 * noise,
            saturate(g_VolumetricNoiseStrength));
        float stepTransmittance = exp(-baseExtinction *
            densityModulation * stepLength);
        float visibility = VolumetricShadowVisibility(worldPosition);
        accumulated += transmittance * (1.0 - stepTransmittance) *
            scatteringSource * visibility;
        transmittance *= stepTransmittance;
    }
    g_VolumetricOutput[id.xy] = float4(max(accumulated, 0.0),
        saturate(transmittance));
}

[numthreads(8, 8, 1)]
void volumetricFilterCS(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy >= g_VolumetricTraceSize)) return;
    int2 size = int2(max(g_VolumetricTraceSize, 1u));
    int2 pixel = int2(id.xy);
    uint centerSurface = g_VolumetricFilterSurfaceData.Load(int3(pixel, 0));
    float centerDepth = centerSurface == 0u
        ? g_VolumetricFarPlane
        : g_VolumetricFilterPositionDepth.Load(int3(pixel, 0)).w;
    int2 axis = g_VolumetricDenoiseStep == 1u
        ? int2(1, 0)
        : int2(0, 1);
    float4 sum = 0.0;
    float weightSum = 0.0;
    [unroll]
    for(int offset = -2; offset <= 2; offset++) {
        int2 samplePixel = clamp(pixel + axis * offset,
            int2(0, 0), size - 1);
        uint sampleSurface = g_VolumetricFilterSurfaceData.Load(
            int3(samplePixel, 0));
        float sampleDepth = sampleSurface == 0u
            ? g_VolumetricFarPlane
            : g_VolumetricFilterPositionDepth.Load(int3(samplePixel, 0)).w;
        float spatialWeight = offset == 0 ? 1.0 :
            (abs(offset) == 1 ? 0.72 : 0.34);
        float classWeight = (centerSurface == 0u) == (sampleSurface == 0u)
            ? 1.0 : 0.04;
        float depthScale = max(2.0, abs(centerDepth) * 0.035);
        float depthWeight = exp(-abs(sampleDepth - centerDepth) /
            depthScale);
        float weight = spatialWeight * classWeight * depthWeight;
        sum += g_VolumetricFilterInput.Load(int3(samplePixel, 0)) * weight;
        weightSum += weight;
    }
    g_VolumetricFilterOutput[id.xy] = weightSum > 0.0001
        ? sum / weightSum
        : g_VolumetricFilterInput.Load(int3(pixel, 0));
}
)";
