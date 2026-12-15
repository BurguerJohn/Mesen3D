// Dedicated, deterministic screen-space GTAO and edge-aware spatial filter.
// Directional soft shadows use the separate raster shadow-map pipeline.
const char VoxelGtaoShader[] = R"(
cbuffer FrameConstants
{
    float2 g_SourceSize;
    float g_AspectRatio;
    float g_TanHalfFieldOfView;
    float3 g_CameraPosition;
    float g_NearPlane;
    float3 g_CameraRight;
    float g_FarPlane;
    float3 g_CameraUp;
    uint g_EdgeMode;
    float3 g_CameraForward;
    float g_FramePadding1;
    float3 g_LightDirection;
    float g_DirectionalIntensity;
    float3 g_DirectionalColor;
    float g_AmbientIntensity;
    float3 g_AmbientColor;
    float g_EmissionIntensity;
    float3 g_CameraLightColor;
    float g_CameraLightIntensity;
    float g_CameraLightRange;
    float g_Exposure;
    float g_GiIntensity;
    uint g_GiEnabled;
    uint2 g_LightingPadding0;
    float g_TransmissionIntensity;
    uint g_LightingPadding;
    uint2 g_RenderTargetSize;
    uint2 g_FramePadding2;
    uint g_EnvironmentEnabled;
    uint g_MicroBevelEnabled;
    uint g_SpecularAaEnabled;
    uint g_SoftShadowsEnabled;
    uint g_GtaoEnabled;
    uint g_BloomEnabled;
    uint g_ColorGradingEnabled;
    uint g_ToneMapper;
    float3 g_SkyColor;
    float g_EnvironmentIntensity;
    float3 g_HorizonColor;
    float g_SunDiskIntensity;
    float3 g_GroundColor;
    float g_SunAngularRadius;
    float g_MicroBevelWidth;
    float g_MicroBevelStrength;
    float g_SpecularAaStrength;
    float g_ShadowAngularRadius;
    float g_GtaoRadius;
    float g_GtaoIntensity;
    uint g_GtaoQuality;
    uint g_VisualPadding0;
    float g_BloomThreshold;
    float g_BloomSoftKnee;
    float g_BloomIntensity;
    float g_BloomRadius;
    float g_GradingExposure;
    float g_GradingContrast;
    float g_GradingSaturation;
    float g_GradingTemperature;
    float3 g_ShadowTint;
    float g_HighlightSaturation;
    float3 g_HighlightTint;
    float g_ReflectionTint;
    float g_TracedDiffuseIntensity;
    float g_TracedReflectionIntensity;
    float g_ContactShadowStrength;
    float g_ExposureCompensationEv;
    uint g_EffectiveDiffuseBounce;
    uint g_EffectiveReflectionBounce;
    uint2 g_PathLightingPadding;
    uint g_ReservedWorldAtmosphere0;
    float g_ReservedWorldAtmosphere1;
    float g_EmissionFlickerSpatialScale;
    float g_ReservedWorldAtmosphere3;
    float2 g_ReservedWorldAtmosphere4;
    float g_ReservedWorldAtmosphere6;
    float g_ReservedWorldAtmosphere7;
    uint g_EmissionFlickerSeed;
    uint g_EmissionFlickerEnabled;
    float g_EmissionFlickerStrength;
    float g_EmissionFlickerSpeedHz;
    float2 g_EmissionFlickerSpatialOffset;
    float2 g_ReservedWorldAtmosphereOffset;
    float g_EmissionFlickerPhase;
    uint g_EmissionFlickerTextureReady;
    uint2 g_EmissionFlickerPadding;
    uint g_VisibilityMode;
    float g_PriorityAdvantageVoxelsPerLevel;
    uint2 g_VisibilityPadding;
    float4 g_LayerOffsets[5];
    uint g_FresnelEnabled;
    float g_FresnelStrength;
    float g_FresnelPower;
    uint g_AerialPerspectiveEnabled;
    float g_AerialPerspectiveStrength;
    float g_AerialPerspectiveStartDepthRatio;
    float g_AerialPerspectiveEndDepthRatio;
    uint g_AdvancedLightingPadding;
};

cbuffer GtaoConstants
{
    uint2 g_TraceSize;
    uint g_DenoiseStep;
    uint g_GtaoPadding;
};

Texture2D<float4> g_CurrentPositionDepth;
Texture2D<float4> g_CurrentNormalRoughness;
Texture2D<uint> g_CurrentSurfaceData;
Texture2D<float2> g_BlueNoise;
RWTexture2D<float4> g_OutputShadow;

Texture2D<float4> g_FilterPositionDepth;
Texture2D<float4> g_FilterNormalRoughness;
Texture2D<uint> g_FilterSurfaceData;
Texture2D<float4> g_FilterInputShadow;
RWTexture2D<float4> g_FilterOutputShadow;

float2 SpatialGtaoNoise(uint2 pixel)
{
    // The phase is frame-invariant, avoiding shimmer without temporal history.
    return g_BlueNoise.Load(int3(pixel & 63u, 0));
}

float3 GtaoWorldToViewVector(float3 worldVector)
{
    return float3(
        dot(worldVector, g_CameraRight),
        dot(worldVector, g_CameraUp),
        dot(worldVector, g_CameraForward)
    );
}

float GtaoIntegratedArc(float horizonAngle, float normalAngle, float cosNormal)
{
    return (
        cosNormal + 2.0 * horizonAngle * sin(normalAngle) -
        cos(2.0 * horizonAngle - normalAngle)
    ) * 0.25;
}

float ComputeGtao(uint2 pixel, float3 worldPosition, float3 normal, float viewZ)
{
    if(g_GtaoEnabled == 0u || g_GtaoIntensity <= 0.0001)
        return 1.0;

    // Two-sided slices use 8/12/18 total taps for Q1/Q2/Q3.
    uint sliceCount = g_GtaoQuality == 1u ? 2u : 3u;
    uint stepsPerSide = g_GtaoQuality >= 3u ? 3u : 2u;
    float worldPerPixel = max(
        0.04,
        2.0 * max(viewZ, g_NearPlane) * g_TanHalfFieldOfView /
            max(float(g_TraceSize.y), 1.0)
    );
    float pixelRadius = clamp(g_GtaoRadius / worldPerPixel, 1.0, 32.0);
    float2 spatialNoise = SpatialGtaoNoise(pixel);
    float3 centerView = GtaoWorldToViewVector(
        worldPosition - g_CameraPosition
    );
    float3 viewVector = normalize(-centerView);
    float3 viewNormal = normalize(GtaoWorldToViewVector(normal));
    float receiverBias = max(0.001, worldPerPixel * 0.035);
    float3 biasedCenterView = centerView + viewVector * receiverBias;
    float effectRadius = max(g_GtaoRadius, 0.0001);
    float falloffStart = effectRadius * 0.65;
    float inverseFalloffRange = rcp(max(
        effectRadius - falloffStart,
        0.0001
    ));
    float accumulatedVisibility = 0.0;
    float accumulatedOpenVisibility = 0.0;

    [loop]
    for(uint sliceIndex = 0u; sliceIndex < 3u; sliceIndex++) {
        if(sliceIndex >= sliceCount) break;
        float angle = 3.14159265359 *
            (float(sliceIndex) + spatialNoise.x) / float(sliceCount);
        float cosineAngle = cos(angle);
        float sineAngle = sin(angle);
        float2 screenDirection = float2(cosineAngle, -sineAngle);
        float3 directionVector = float3(cosineAngle, sineAngle, 0.0);
        float3 orthoDirection = directionVector -
            dot(directionVector, viewVector) * viewVector;
        float3 axisVector = cross(orthoDirection, viewVector);
        float axisLengthSquared = dot(axisVector, axisVector);
        if(axisLengthSquared <= 0.000001) continue;
        axisVector *= rsqrt(axisLengthSquared);
        float3 projectedNormal = viewNormal -
            axisVector * dot(viewNormal, axisVector);
        float projectedNormalLength = length(projectedNormal);
        if(projectedNormalLength <= 0.00001) continue;

        float cosNormal = saturate(
            dot(projectedNormal, viewVector) / projectedNormalLength
        );
        float normalSign = dot(orthoDirection, projectedNormal) < 0.0
            ? -1.0 : 1.0;
        float normalAngle = normalSign * acos(cosNormal);
        float lowHorizonCos0 = cos(normalAngle + 1.57079632679);
        float lowHorizonCos1 = cos(normalAngle - 1.57079632679);
        float horizonCos0 = lowHorizonCos0;
        float horizonCos1 = lowHorizonCos1;

        [loop]
        for(uint stepIndex = 0u; stepIndex < 3u; stepIndex++) {
            if(stepIndex >= stepsPerSide) break;
            float radiusNoise = frac(
                spatialNoise.y +
                float(sliceIndex + stepIndex * stepsPerSide) * 0.61803398875
            );
            float stepPhase = saturate(
                (float(stepIndex) + 0.5 + (radiusNoise - 0.5) * 0.70) /
                    float(stepsPerSide)
            );
            float sampleRadius = max(pixelRadius * stepPhase, 1.3);

            [loop]
            for(uint sideIndex = 0u; sideIndex < 2u; sideIndex++) {
                float sideSign = sideIndex == 0u ? 1.0 : -1.0;
                int2 samplePixel = int2(pixel) + int2(round(
                    screenDirection * (sideSign * sampleRadius)
                ));
                if(any(samplePixel < int2(0, 0)) ||
                    any(samplePixel >= int2(g_TraceSize)) ||
                    all(samplePixel == int2(pixel)) ||
                    g_CurrentSurfaceData.Load(int3(samplePixel, 0)) == 0u) {
                    continue;
                }

                float3 samplePosition = g_CurrentPositionDepth.Load(
                    int3(samplePixel, 0)
                ).xyz;
                float3 sampleView = GtaoWorldToViewVector(
                    samplePosition - g_CameraPosition
                );
                float3 sampleDelta = sampleView - biasedCenterView;
                float distanceValue = length(sampleDelta);
                if(distanceValue <= 0.001 || distanceValue > effectRadius)
                    continue;

                float adjustedDistance = length(float3(
                    sampleDelta.xy,
                    sampleDelta.z * 1.25
                ));
                float falloff = saturate(
                    (effectRadius - adjustedDistance) * inverseFalloffRange
                );
                float rearDepth = max(sampleView.z - centerView.z, 0.0);
                float frontDepthWeight = lerp(
                    0.35,
                    1.0,
                    saturate(1.0 - rearDepth /
                        max(worldPerPixel * 2.5, 0.0001))
                );
                float sampleWeight = falloff * frontDepthWeight;
                float sampleHorizonCos = dot(
                    sampleDelta / distanceValue,
                    viewVector
                );
                if(sideIndex == 0u) {
                    horizonCos0 = max(horizonCos0, lerp(
                        lowHorizonCos0,
                        sampleHorizonCos,
                        sampleWeight
                    ));
                } else {
                    horizonCos1 = max(horizonCos1, lerp(
                        lowHorizonCos1,
                        sampleHorizonCos,
                        sampleWeight
                    ));
                }
            }
        }

        projectedNormalLength = lerp(projectedNormalLength, 1.0, 0.05);
        float horizon0 = -acos(clamp(horizonCos1, -1.0, 1.0));
        float horizon1 = acos(clamp(horizonCos0, -1.0, 1.0));
        float integratedVisibility = projectedNormalLength * (
            GtaoIntegratedArc(horizon0, normalAngle, cosNormal) +
            GtaoIntegratedArc(horizon1, normalAngle, cosNormal)
        );
        float openHorizon0 = -acos(clamp(lowHorizonCos1, -1.0, 1.0));
        float openHorizon1 = acos(clamp(lowHorizonCos0, -1.0, 1.0));
        float openVisibility = projectedNormalLength * (
            GtaoIntegratedArc(openHorizon0, normalAngle, cosNormal) +
            GtaoIntegratedArc(openHorizon1, normalAngle, cosNormal)
        );
        accumulatedVisibility += max(integratedVisibility, 0.0);
        accumulatedOpenVisibility += max(openVisibility, 0.0);
    }

    float visibility = accumulatedOpenVisibility > 0.0001
        ? saturate(accumulatedVisibility / accumulatedOpenVisibility)
        : 1.0;
    return saturate(pow(max(visibility, 0.03), g_GtaoIntensity));
}

[numthreads(8, 8, 1)]
void gtaoCS(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy >= g_TraceSize)) return;
    uint surfaceData = g_CurrentSurfaceData.Load(int3(id.xy, 0));
    if(surfaceData == 0u) {
        g_OutputShadow[id.xy] = float4(1.0, 1.0, 0.0, 1.0);
        return;
    }

    float4 positionDepth = g_CurrentPositionDepth.Load(int3(id.xy, 0));
    float3 surfaceNormal = normalize(
        g_CurrentNormalRoughness.Load(int3(id.xy, 0)).xyz
    );
    float ambientOcclusion = ComputeGtao(
        id.xy,
        positionDepth.xyz,
        surfaceNormal,
        positionDepth.w
    );
    g_OutputShadow[id.xy] = float4(1.0, 1.0, 0.0, ambientOcclusion);
}

float GeometryWeight(
    float4 centerPosition,
    float4 samplePosition,
    float3 centerNormal,
    float3 sampleNormal,
    float stepSize)
{
    float normalWeight = pow(saturate(dot(
        centerNormal,
        sampleNormal
    )), 32.0);
    float depthScale = 0.35 + abs(centerPosition.w) * 0.006 +
        stepSize * 0.08;
    float depthWeight = exp(
        -abs(samplePosition.w - centerPosition.w) /
        max(depthScale, 0.0001)
    );
    float planeDistance = abs(dot(
        samplePosition.xyz - centerPosition.xyz,
        centerNormal
    ));
    float planeWeight = exp(
        -planeDistance / max(0.20 + stepSize * 0.12, 0.0001)
    );
    return normalWeight * depthWeight * planeWeight;
}

[numthreads(8, 8, 1)]
void gtaoDenoiseCS(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy >= g_TraceSize)) return;
    uint centerSurface = g_FilterSurfaceData.Load(int3(id.xy, 0));
    if(centerSurface == 0u) {
        g_FilterOutputShadow[id.xy] = float4(1.0, 1.0, 0.0, 1.0);
        return;
    }

    float4 centerPosition = g_FilterPositionDepth.Load(int3(id.xy, 0));
    float3 centerNormal = normalize(
        g_FilterNormalRoughness.Load(int3(id.xy, 0)).xyz
    );
    float centerAo = g_FilterInputShadow.Load(int3(id.xy, 0)).a;
    float aoSum = 0.0;
    float aoWeightSum = 0.0;
    int stepValue = int(max(g_DenoiseStep, 1u));
    int2 maximumPixel = int2(g_TraceSize) - 1;

    [unroll]
    for(int y = -1; y <= 1; y++) {
        [unroll]
        for(int x = -1; x <= 1; x++) {
            int2 samplePixel = clamp(
                int2(id.xy) + int2(x, y) * stepValue,
                int2(0, 0),
                maximumPixel
            );
            if(g_FilterSurfaceData.Load(int3(samplePixel, 0)) == 0u)
                continue;
            float4 samplePosition = g_FilterPositionDepth.Load(
                int3(samplePixel, 0)
            );
            float3 sampleNormal = normalize(
                g_FilterNormalRoughness.Load(int3(samplePixel, 0)).xyz
            );
            float sampleAo = g_FilterInputShadow.Load(
                int3(samplePixel, 0)
            ).a;
            float kernel = (x == 0 ? 2.0 : 1.0) *
                (y == 0 ? 2.0 : 1.0);
            float weight = kernel * GeometryWeight(
                centerPosition,
                samplePosition,
                centerNormal,
                sampleNormal,
                float(stepValue)
            ) * exp(-abs(sampleAo - centerAo) / 0.30);
            aoSum += sampleAo * weight;
            aoWeightSum += weight;
        }
    }

    float filteredAo = aoWeightSum > 0.00001
        ? aoSum / aoWeightSum : centerAo;
    g_FilterOutputShadow[id.xy] = float4(
        1.0, 1.0, 0.0, saturate(filteredAo)
    );
}
)";
