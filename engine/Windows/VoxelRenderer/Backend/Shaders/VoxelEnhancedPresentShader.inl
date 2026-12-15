const char VoxelEnhancedPresentShader[] = R"(
Texture2D<float4> g_RasterIndirect;
Texture2D<float4> g_RasterDirect;
Texture2D<float3> g_RasterUnoccluded;
Texture2D<float4> g_FilteredGtao;
Texture2D<float4> g_FilteredVolumetric;
Texture2D<float4> g_GBufferPositionDepth;
Texture2D<float4> g_GBufferNormalRoughness;
Texture2D<float2> g_GBufferPresentationFactor;
Texture2D<uint> g_GBufferSurfaceData;
Texture2D<float3> g_ComposedHdr;
Texture2D<float3> g_BloomTexture;
Texture2D<float3> g_BloomInput;
Texture2D<float3> g_BloomLow;
Texture2D<float> g_DirectionalShadowMap;
SamplerState g_EnhancedSampler;

cbuffer EnhancedPresentConstants
{
    uint2 g_OutputSize;
    uint2 g_FullTargetSize;
    uint2 g_ViewportOrigin;
    uint2 g_ViewportSize;
    uint g_BloomLevels;
    float g_GtaoDirectStrength;
    float g_UpsampleSharpness;
    uint g_GtaoReady;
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
    uint g_FresnelEnabled;
    float g_FresnelStrength;
    float g_FresnelPower;
    uint g_AerialPerspectiveEnabled;
    float g_AerialPerspectiveStrength;
    float g_AerialPerspectiveStartDepthRatio;
    float g_AerialPerspectiveEndDepthRatio;
    uint g_AdvancedLightingPadding;
    float3 g_AerialRadiance;
    float g_AerialNearPlane;
    float g_AerialFarPlane;
    float3 g_AerialPadding;
    float3 g_DirectionalShadowRight;
    float g_DirectionalShadowMinimumU;
    float3 g_DirectionalShadowUp;
    float g_DirectionalShadowMinimumV;
    float3 g_DirectionalShadowForward;
    float g_DirectionalShadowMinimumDepth;
    float3 g_DirectionalShadowInverseExtent;
    float g_DirectionalShadowTexelWorldSize;
    uint g_DirectionalShadowEnabled;
    float g_DirectionalShadowStrength;
    float g_DirectionalShadowAngularRadius;
    float g_DirectionalShadowDepthBias;
    uint g_VolumetricReady;
    uint3 g_VolumetricPadding;
};

struct PresentOutput { float4 Position : SV_Position; };

PresentOutput enhancedPresentVS(uint vertexId : SV_VertexID)
{
    float2 position = vertexId == 0u
        ? float2(-1.0, -1.0)
        : (vertexId == 1u ? float2(-1.0, 3.0) : float2(3.0, -1.0));
    PresentOutput output;
    output.Position = float4(position, 0.0, 1.0);
    return output;
}

float3 PbrNeutralToneMap(float3 color)
{
    color = max(color, 0.0);
    const float startCompression = 0.76;
    const float desaturation = 0.15;
    float darkest = min(color.r, min(color.g, color.b));
    float offset = darkest < 0.08
        ? darkest - 6.25 * darkest * darkest
        : 0.04;
    color -= offset;
    float peak = max(color.r, max(color.g, color.b));
    if(peak < startCompression) return color;
    const float compressionRange = 1.0 - startCompression;
    float newPeak = 1.0 -
        compressionRange * compressionRange /
        (peak + compressionRange - startCompression);
    color *= newPeak / peak;
    float desaturationAmount = 1.0 -
        rcp(desaturation * (peak - newPeak) + 1.0);
    return lerp(color, newPeak.xxx, desaturationAmount);
}

float EnhancedLuminance(float3 color)
{
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

float3 EnhancedAgxContrastApproximation(float3 value)
{
    float3 value2 = value * value;
    float3 value4 = value2 * value2;
    return 15.5 * value4 * value2 -
        40.14 * value4 * value +
        31.96 * value4 -
        6.868 * value2 * value +
        0.4298 * value2 +
        0.1191 * value - 0.00232;
}

float3 EnhancedAgxToneMap(float3 color)
{
    const float3x3 inset = float3x3(
        0.856627, 0.095121, 0.048252,
        0.137319, 0.761242, 0.101439,
        0.111898, 0.076799, 0.811302
    );
    const float3x3 outset = float3x3(
        1.127100, -0.110607, -0.016494,
       -0.141330,  1.157824, -0.016494,
       -0.141330, -0.110607,  1.251936
    );
    color = mul(inset, max(color, 0.0));
    color = clamp(
        (log2(max(color, 1e-10)) + 12.47393) / 16.5,
        0.0,
        1.0
    );
    color = EnhancedAgxContrastApproximation(color);
    color = max(mul(outset, color), 0.0);
    return pow(max(color, 0.0), 2.2);
}

float3 EnhancedToneMapAndGrade(float3 color)
{
    color = max(color, 0.0);
    if(g_ColorGradingEnabled != 0u) {
        color *= exp2(g_GradingExposure);
        float temperature = clamp(g_GradingTemperature, -1.0, 1.0);
        color *= float3(
            1.0 + temperature * 0.12,
            1.0,
            1.0 - temperature * 0.12
        );
        float hdrLuma = EnhancedLuminance(color);
        float3 tint = lerp(
            g_ShadowTint,
            g_HighlightTint,
            smoothstep(0.16, 1.10, hdrLuma)
        );
        float3 tinted = color * max(tint, 0.0);
        color = tinted * (hdrLuma / max(EnhancedLuminance(tinted), 0.0001));
    }
    color = g_ToneMapper == 1u
        ? EnhancedAgxToneMap(color)
        : PbrNeutralToneMap(color);
    if(g_ColorGradingEnabled != 0u) {
        color = max(
            0.18 + (color - 0.18) * g_GradingContrast,
            0.0
        );
        float luma = EnhancedLuminance(color);
        float saturation = g_GradingSaturation * lerp(
            1.0,
            g_HighlightSaturation,
            smoothstep(0.58, 1.0, luma)
        );
        color = max(lerp(luma.xxx, color, saturation), 0.0);
    }
    return color;
}

float LinearChannelToSrgb(float value)
{
    value = max(value, 0.0);
    return value <= 0.0031308
        ? value * 12.92
        : 1.055 * pow(value, 1.0 / 2.4) - 0.055;
}

float3 LinearToSrgb(float3 color)
{
    return float3(
        LinearChannelToSrgb(color.r),
        LinearChannelToSrgb(color.g),
        LinearChannelToSrgb(color.b)
    );
}

float UpsampleGeometryWeight(
    float4 centerPosition,
    float4 samplePosition,
    float3 centerNormal,
    float3 sampleNormal)
{
    float normalWeight = pow(saturate(dot(
        centerNormal,
        sampleNormal
    )), 24.0);
    float depthWeight = exp(
        -abs(samplePosition.w - centerPosition.w) /
        max(0.45 + abs(centerPosition.w) * 0.008, 0.0001)
    );
    float planeWeight = exp(
        -abs(dot(
            samplePosition.xyz - centerPosition.xyz,
            centerNormal
        )) / 0.35
    );
    return normalWeight * depthWeight * planeWeight;
}

void UpsampleGtaoAndMetadata(
    float2 localUv,
    out float ambientOcclusion,
    out float localAmbientAccess,
    out float viewDepth,
    out float3 worldPosition,
    out float3 worldNormal)
{
    ambientOcclusion = 1.0;
    localAmbientAccess = 1.0;
    viewDepth = 0.0;
    worldPosition = 0.0;
    worldNormal = float3(0.0, 0.0, 1.0);

    uint traceWidth = 0u;
    uint traceHeight = 0u;
    g_FilteredGtao.GetDimensions(traceWidth, traceHeight);
    int2 traceSize = int2(max(uint2(traceWidth, traceHeight), 1u));
    int2 maximumPixel = traceSize - 1;
    float2 sourcePosition = localUv * float2(traceSize) - 0.5;
    int2 firstPixel = int2(floor(sourcePosition));
    float2 fractionValue = frac(sourcePosition);
    int2 centerPixel = clamp(
        int2(localUv * float2(traceSize)),
        int2(0, 0),
        maximumPixel
    );
    if(g_GBufferSurfaceData.Load(int3(centerPixel, 0)) == 0u) return;

    float4 centerPosition = g_GBufferPositionDepth.Load(
        int3(centerPixel, 0)
    );
    float3 centerNormal = normalize(
        g_GBufferNormalRoughness.Load(int3(centerPixel, 0)).xyz
    );
    float centerAo = g_FilteredGtao.Load(int3(centerPixel, 0)).a;
    float aoSum = 0.0;
    float aoWeightSum = 0.0;

    [unroll]
    for(int y = 0; y < 2; y++) {
        [unroll]
        for(int x = 0; x < 2; x++) {
            int2 samplePixel = clamp(
                firstPixel + int2(x, y),
                int2(0, 0),
                maximumPixel
            );
            if(g_GBufferSurfaceData.Load(int3(samplePixel, 0)) == 0u)
                continue;
            float2 linearWeight = float2(
                x == 0 ? 1.0 - fractionValue.x : fractionValue.x,
                y == 0 ? 1.0 - fractionValue.y : fractionValue.y
            );
            float4 samplePosition = g_GBufferPositionDepth.Load(
                int3(samplePixel, 0)
            );
            float3 sampleNormal = normalize(
                g_GBufferNormalRoughness.Load(int3(samplePixel, 0)).xyz
            );
            float weight = linearWeight.x * linearWeight.y *
                UpsampleGeometryWeight(
                    centerPosition,
                    samplePosition,
                    centerNormal,
                    sampleNormal
                );
            aoSum += g_FilteredGtao.Load(int3(samplePixel, 0)).a * weight;
            aoWeightSum += weight;
        }
    }

    ambientOcclusion = aoWeightSum > 0.00001
        ? aoSum / aoWeightSum
        : centerAo;
    ambientOcclusion = saturate(
        ambientOcclusion +
        (centerAo - ambientOcclusion) * saturate(g_UpsampleSharpness)
    );
    localAmbientAccess = saturate(
        g_GBufferPresentationFactor.Load(int3(centerPixel, 0)).y
    );
    viewDepth = centerPosition.w;
    worldPosition = centerPosition.xyz;
    worldNormal = centerNormal;
}
void LoadRasterMetadata(
    float2 localUv,
    out float localAmbientAccess,
    out float viewDepth,
    out float3 worldPosition,
    out float3 worldNormal)
{
    uint traceWidth = 0u;
    uint traceHeight = 0u;
    g_GBufferPositionDepth.GetDimensions(traceWidth, traceHeight);
    int2 traceSize = int2(max(uint2(traceWidth, traceHeight), 1u));
    int2 centerPixel = clamp(
        int2(localUv * float2(traceSize)),
        int2(0, 0),
        traceSize - 1
    );
    if(g_GBufferSurfaceData.Load(int3(centerPixel, 0)) == 0u) {
        localAmbientAccess = 1.0;
        viewDepth = 0.0;
        worldPosition = 0.0;
        worldNormal = float3(0.0, 0.0, 1.0);
        return;
    }
    localAmbientAccess = saturate(
        g_GBufferPresentationFactor.Load(int3(centerPixel, 0)).y
    );
    float4 positionDepth = g_GBufferPositionDepth.Load(int3(centerPixel, 0));
    viewDepth = positionDepth.w;
    worldPosition = positionDepth.xyz;
	worldNormal = normalize(
		g_GBufferNormalRoughness.Load(int3(centerPixel, 0)).xyz
	);
}
)" R"(

float SampleDirectionalShadowVisibility(
    float2 pixel,
    float receiverDepth,
    int2 shadowSize
)
{
    float2 maximumPixel = float2(shadowSize - 1);
    float2 clampedPixel = clamp(pixel, 0.0, maximumPixel);
    int2 minimumSample = int2(floor(clampedPixel));
    int2 maximumSample = min(minimumSample + 1, shadowSize - 1);
    float2 blend = frac(clampedPixel);
    float4 depths = float4(
        g_DirectionalShadowMap.Load(int3(minimumSample, 0)),
        g_DirectionalShadowMap.Load(int3(maximumSample.x, minimumSample.y, 0)),
        g_DirectionalShadowMap.Load(int3(minimumSample.x, maximumSample.y, 0)),
        g_DirectionalShadowMap.Load(int3(maximumSample, 0))
    );
    float4 visible = step(
        float4(receiverDepth, receiverDepth, receiverDepth, receiverDepth),
        depths
    );
    return lerp(
        lerp(visible.x, visible.y, blend.x),
        lerp(visible.z, visible.w, blend.x),
        blend.y
    );
}

float DirectionalShadowVisibility(float3 worldPosition, float3 worldNormal)
{
    if(g_DirectionalShadowEnabled == 0u ||
        g_DirectionalShadowStrength <= 0.0001) return 1.0;
    float3 shadowPosition = float3(
        (dot(worldPosition, g_DirectionalShadowRight) -
            g_DirectionalShadowMinimumU) *
            g_DirectionalShadowInverseExtent.x,
        (dot(worldPosition, g_DirectionalShadowUp) -
            g_DirectionalShadowMinimumV) *
            g_DirectionalShadowInverseExtent.y,
        (dot(worldPosition, g_DirectionalShadowForward) -
            g_DirectionalShadowMinimumDepth) *
            g_DirectionalShadowInverseExtent.z
    );
    if(any(shadowPosition.xy <= 0.0) ||
        any(shadowPosition.xy >= 1.0) ||
        shadowPosition.z <= 0.0 || shadowPosition.z >= 1.0) return 1.0;

    uint shadowWidth = 0u;
    uint shadowHeight = 0u;
    g_DirectionalShadowMap.GetDimensions(shadowWidth, shadowHeight);
    int2 shadowSize = int2(max(uint2(shadowWidth, shadowHeight), 1u));
    float2 shadowPixel = shadowPosition.xy * float2(shadowSize) - 0.5;
    float slope = 1.0 - saturate(abs(dot(
        normalize(worldNormal),
        normalize(g_DirectionalShadowForward)
    )));
    float receiverDepth = shadowPosition.z -
        g_DirectionalShadowDepthBias * (1.0 + 2.0 * slope);
    static const int2 blockerOffsets[12] = {
        int2(-3, -1), int2(-1, -3), int2(1, -3), int2(3, -1),
        int2(3, 1), int2(1, 3), int2(-1, 3), int2(-3, 1),
        int2(-2, 0), int2(0, -2), int2(2, 0), int2(0, 2)
    };
    float blockerDepth = 0.0;
    float blockerCount = 0.0;
    [unroll]
    for(uint blockerIndex = 0u; blockerIndex < 12u; blockerIndex++) {
        int2 samplePixel = clamp(
            int2(round(shadowPixel)) + blockerOffsets[blockerIndex],
            int2(0, 0),
            shadowSize - 1
        );
        float sampleDepth = g_DirectionalShadowMap.Load(
            int3(samplePixel, 0)
        );
        if(sampleDepth < receiverDepth) {
            blockerDepth += sampleDepth;
            blockerCount += 1.0;
        }
    }
    if(blockerCount < 0.5) return 1.0;
    blockerDepth /= blockerCount;
    float separationWorld = max(
        receiverDepth - blockerDepth,
        0.0
    ) / max(g_DirectionalShadowInverseExtent.z, 0.000001);
    float penumbraWorld = tan(max(g_DirectionalShadowAngularRadius, 0.0)) *
        separationWorld;
    float minimumFilterRadius = g_DirectionalShadowAngularRadius > 0.0001
        ? 2.0 : 0.5;
    float filterRadius = clamp(
        penumbraWorld / max(g_DirectionalShadowTexelWorldSize, 0.0001),
        minimumFilterRadius,
        18.0
    );
    static const float2 filterOffsets[16] = {
        float2(-0.9420, -0.3991), float2(0.9456, -0.7689),
        float2(-0.0942, -0.9294), float2(0.3449, 0.2939),
        float2(-0.9159, 0.4577), float2(-0.8154, -0.8791),
        float2(-0.3828, 0.2768), float2(0.9748, 0.7565),
        float2(0.4432, -0.9751), float2(0.5374, -0.4737),
        float2(-0.2649, -0.4189), float2(0.7919, 0.1909),
        float2(-0.2419, 0.9971), float2(-0.8141, 0.9144),
        float2(0.1998, 0.7864), float2(0.1438, -0.1410)
    };
    float visibility = 0.0;
    [unroll]
    for(uint filterIndex = 0u; filterIndex < 16u; filterIndex++) {
        visibility += SampleDirectionalShadowVisibility(
            shadowPixel + filterOffsets[filterIndex] * filterRadius,
            receiverDepth,
            shadowSize
        );
    }
    visibility *= 1.0 / 16.0;
    return lerp(1.0, visibility, saturate(g_DirectionalShadowStrength));
}
)" R"(

float3 SelectBloomEnergy(float3 color)
{
    float brightness = max(color.r, max(color.g, color.b));
    float knee = max(g_BloomThreshold * g_BloomSoftKnee, 0.0001);
    float soft = clamp(
        brightness - g_BloomThreshold + knee,
        0.0,
        2.0 * knee
    );
    soft = soft * soft / (4.0 * knee + 0.0001);
    float contribution = max(
        brightness - g_BloomThreshold,
        soft
    ) / max(brightness, 0.0001);
    return max(color, 0.0) * saturate(contribution);
}

float3 SampleFilteredBloom(float2 uv)
{
    if(g_BloomEnabled == 0u || g_BloomIntensity <= 0.0001)
        return 0.0;
    return g_BloomTexture.SampleLevel(g_EnhancedSampler, saturate(uv), 0.0) *
        g_BloomIntensity;
}

float4 enhancedBloomExtractPS(PresentOutput input) : SV_Target
{
    // SV_Position already addresses the center of the output texel. Dividing
    // it directly by the pass size maps a half-resolution texel to the center
    // of its corresponding 2x2 full-resolution HDR footprint.
    float2 uv = input.Position.xy / float2(max(g_OutputSize, 1u));
    return float4(SelectBloomEnergy(
        g_ComposedHdr.SampleLevel(g_EnhancedSampler, saturate(uv), 0.0)
    ), 1.0);
}

float4 enhancedBloomDownsamplePS(PresentOutput input) : SV_Target
{
    uint width = 0u;
    uint height = 0u;
    g_BloomInput.GetDimensions(width, height);
    float2 inverseSource = rcp(float2(max(uint2(width, height), 1u)));
    float2 uv = input.Position.xy / float2(max(g_OutputSize, 1u));
    float2 offset = inverseSource * (0.75 * g_BloomRadius);
    float3 first = g_BloomInput.SampleLevel(
        g_EnhancedSampler, uv + float2(-offset.x, -offset.y), 0.0
    );
    float3 second = g_BloomInput.SampleLevel(
        g_EnhancedSampler, uv + float2(offset.x, -offset.y), 0.0
    );
    float3 third = g_BloomInput.SampleLevel(
        g_EnhancedSampler, uv + float2(-offset.x, offset.y), 0.0
    );
    float3 fourth = g_BloomInput.SampleLevel(
        g_EnhancedSampler, uv + float2(offset.x, offset.y), 0.0
    );
    return float4((first + second + third + fourth) * 0.25, 1.0);
}

float4 enhancedBloomUpsamplePS(PresentOutput input) : SV_Target
{
    uint lowWidth = 0u;
    uint lowHeight = 0u;
    g_BloomLow.GetDimensions(lowWidth, lowHeight);
    float2 inverseLow = rcp(float2(max(uint2(lowWidth, lowHeight), 1u)));
    float2 uv = input.Position.xy / float2(max(g_OutputSize, 1u));
    float2 offset = inverseLow * (0.60 * g_BloomRadius);
    float3 high = g_BloomInput.SampleLevel(g_EnhancedSampler, uv, 0.0);
    float3 lowFirst = g_BloomLow.SampleLevel(
        g_EnhancedSampler, uv + float2(-offset.x, 0.0), 0.0
    );
    float3 lowSecond = g_BloomLow.SampleLevel(
        g_EnhancedSampler, uv + float2(offset.x, 0.0), 0.0
    );
    float3 lowThird = g_BloomLow.SampleLevel(
        g_EnhancedSampler, uv + float2(0.0, -offset.y), 0.0
    );
    float3 lowFourth = g_BloomLow.SampleLevel(
        g_EnhancedSampler, uv + float2(0.0, offset.y), 0.0
    );
    float3 reconstructed = high * 0.55 +
        (lowFirst + lowSecond + lowThird + lowFourth) * 0.1125;
    return float4(reconstructed, 1.0);
}

float4 enhancedComposePS(PresentOutput input) : SV_Target
{
    uint2 pixel = uint2(input.Position.xy);
    float4 indirectRaster = g_RasterIndirect.Load(int3(pixel, 0));
    float4 directRaster = g_RasterDirect.Load(int3(pixel, 0));
    float3 unoccludedRaster = g_RasterUnoccluded.Load(int3(pixel, 0));
    float3 indirectBase = indirectRaster.rgb;
    float3 directBase = directRaster.rgb;
    // The native-resolution raster is authoritative for primary visibility.
    // A low-resolution trace texel may cover geometry while a particular
    // output pixel lies just outside its rotated silhouette; its HDR MRT alpha
    // prevents traced light from turning that mismatch into a square halo.
    float rasterCoverage = saturate(max(indirectRaster.a, directRaster.a));
    float3 linearColor = indirectBase + directBase + unoccludedRaster;
    float viewDepth = 0.0;
    if(rasterCoverage > 0.0 && all(pixel >= g_ViewportOrigin) &&
        all(pixel < g_ViewportOrigin + g_ViewportSize)) {
        float2 localUv =
            (float2(pixel - g_ViewportOrigin) + 0.5) /
            float2(max(g_ViewportSize, 1u));
        float ambientOcclusion = 1.0;
        float localAmbientAccess = 1.0;
        float3 worldPosition = 0.0;
        float3 worldNormal = float3(0.0, 0.0, 1.0);
        [branch]
        if(g_GtaoReady != 0u) {
            UpsampleGtaoAndMetadata(
                localUv,
                ambientOcclusion,
                localAmbientAccess,
                viewDepth,
                worldPosition,
                worldNormal
            );
        } else {
            // Bloom-only and aerial-only frames have a current G-buffer but no
            // GTAO producer, so only deterministic raster metadata is read.
            LoadRasterMetadata(
                localUv,
                localAmbientAccess,
                viewDepth,
                worldPosition,
                worldNormal
            );
        }
        // Local corner AO and screen-space horizon AO describe overlapping
        // visibility, so select the stronger occluder once instead of
        // multiplying them. Emission, transmission and camera light live in
        // the unoccluded raster target and never pass through this factor.
        float hybridAccess = min(
            saturate(localAmbientAccess),
            g_GtaoEnabled != 0u ? saturate(ambientOcclusion) : 1.0
        );
        float directAccess = g_GtaoEnabled != 0u
            ? lerp(
                1.0,
                hybridAccess,
                min(saturate(g_GtaoDirectStrength), 0.35)
            )
            : 1.0;
        float directionalShadow = DirectionalShadowVisibility(
            worldPosition,
            worldNormal
        );
        linearColor = indirectBase * hybridAccess +
            directBase * directionalShadow * directAccess +
            unoccludedRaster;
    }
    if(g_AerialPerspectiveEnabled != 0u && viewDepth > 0.0 &&
        g_AerialPerspectiveStrength > 0.0001) {
        float depthRatio = saturate(
            (viewDepth - g_AerialNearPlane) /
            max(g_AerialFarPlane - g_AerialNearPlane, 0.0001)
        );
        float aerialWeight = saturate(g_AerialPerspectiveStrength) *
            smoothstep(
                g_AerialPerspectiveStartDepthRatio,
                g_AerialPerspectiveEndDepthRatio,
                depthRatio
            );
        linearColor = lerp(linearColor, g_AerialRadiance, aerialWeight);
    }
    if(g_VolumetricReady != 0u &&
        all(pixel >= g_ViewportOrigin) &&
        all(pixel < g_ViewportOrigin + g_ViewportSize)) {
        float2 localUv =
            (float2(pixel - g_ViewportOrigin) + 0.5) /
            float2(max(g_ViewportSize, 1u));
        float4 volumetric = g_FilteredVolumetric.SampleLevel(
            g_EnhancedSampler,
            saturate(localUv),
            0.0
        );
        linearColor = linearColor * saturate(volumetric.a) +
            max(volumetric.rgb, 0.0);
    }
    // ActiveLighting.Exposure is already the normalized effective exposure and
    // was applied exactly once while producing raster and traced radiance.
    // ExposureCompensationEv remains in the V6 look packet for reporting and
    // profile round-tripping; applying it here would expose the image twice.
    return float4(max(linearColor, 0.0), 1.0);
}

float4 enhancedPresentPS(PresentOutput input) : SV_Target
{
    uint2 pixel = uint2(input.Position.xy);
    float2 uv = input.Position.xy / float2(max(g_FullTargetSize, 1u));
    float3 linearColor = g_ComposedHdr.Load(int3(pixel, 0));
    linearColor += SampleFilteredBloom(uv);
    return float4(saturate(LinearToSrgb(
		EnhancedToneMapAndGrade(linearColor)
	)), 1.0);
}
)";
