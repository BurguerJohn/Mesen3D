const char ModelSliceShader[] = R"(
struct ModelVertex
{
    float3 Position;
    float3 Normal;
    float2 Uv;
};

struct ModelSlice
{
    uint2 AssetId;
    uint Metadata;
    uint DebugId;
    float4 TransformRow0;
    float4 TransformRow1;
    float4 TransformRow2;
    float4 ClipRect;
};

StructuredBuffer<ModelVertex> g_ModelVertices;
StructuredBuffer<ModelSlice> g_ModelSlices;
Texture2D g_BaseColor;
SamplerState g_ModelSampler;
RWStructuredBuffer<uint> g_SourceVisibilityWrite;
StructuredBuffer<uint> g_SourceVisibilityRead;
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
    float g_Padding1;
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
    uint2 g_VisibilityTraceSize;
    uint2 g_SourceVisibilityRasterSize;
    uint2 g_SourceVisibilityRasterPadding;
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
    uint2 g_EnhancedLightingPadding;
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

cbuffer DirectionalShadowConstants
{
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
};

float3 ResolveModelLayerOffset(uint metadata)
{
    if((metadata & 0x40000000u) != 0u) {
        return g_LayerOffsets[4].xyz;
    }
    if((metadata & 0x80000000u) == 0u) return 0.0;
    uint encodedLayer = (metadata >> 20u) & 0x07u;
    return encodedLayer >= 1u && encodedLayer <= 4u
        ? g_LayerOffsets[encodedLayer - 1u].xyz
        : 0.0;
}

struct ModelVertexOutput
{
    float4 Position : SV_Position;
    float3 Normal : NORMAL0;
    float2 Uv : TEXCOORD0;
    float3 WorldPosition : TEXCOORD1;
    nointerpolation float4 ClipRect : TEXCOORD2;
    nointerpolation uint Metadata : META0;
    nointerpolation uint DebugId : DEBUG0;
    float2 ViewClip : SV_ClipDistance0;
};

uint ModelSourceVisibilityGroup(uint metadata)
{
    if((metadata & 0x40000000u) != 0u) return 4u;
    if((metadata & 0x80000000u) != 0u) {
        uint encodedLayer = (metadata >> 20u) & 0x07u;
        if(encodedLayer >= 1u && encodedLayer <= 4u) {
            return encodedLayer - 1u;
        }
    }
    return 5u;
}

uint ModelSourceVisibilityIndex(uint2 pixel, uint group)
{
    return group * g_SourceVisibilityRasterSize.x *
        g_SourceVisibilityRasterSize.y +
        pixel.y * g_SourceVisibilityRasterSize.x + pixel.x;
}

bool ModelSourceVisibilityAllows(
    uint metadata,
    float2 targetPixelPosition,
    uint2 targetSize)
{
    if(g_VisibilityMode != 3u) return true;
    if(any(g_SourceVisibilityRasterSize == 0u) ||
        any(targetSize == 0u)) return false;
    float2 rasterPosition = targetPixelPosition *
        (float2(g_SourceVisibilityRasterSize) / float2(targetSize));
    uint2 pixel = min(
        uint2(rasterPosition),
        g_SourceVisibilityRasterSize - 1u
    );
    bool hasAuthoredSource = false;
    [unroll]
    for(uint authoredGroup = 0u; authoredGroup < 5u; authoredGroup++) {
        hasAuthoredSource = hasAuthoredSource ||
            g_SourceVisibilityRead[
                ModelSourceVisibilityIndex(pixel, authoredGroup)
            ] != 0xFFFFFFFFu;
    }
    float bestScore = 3.402823466e+38;
    float bestDistance = 3.402823466e+38;
    uint bestPriority = 0u;
    uint bestGroup = 0xFFFFFFFFu;
    float advantage = max(g_PriorityAdvantageVoxelsPerLevel, 0.0);
    [unroll]
    for(uint group = 0u; group < 6u; group++) {
        if(group == 5u && hasAuthoredSource) continue;
        uint packed = g_SourceVisibilityRead[
            ModelSourceVisibilityIndex(pixel, group)
        ];
        if(packed == 0xFFFFFFFFu) continue;
        float distance = asfloat(packed & 0xFFFFFFF0u);
        uint priority = 15u - (packed & 0x0Fu);
        float score = distance - float(priority) * advantage;
        bool better = score < bestScore ||
            (score == bestScore && priority > bestPriority) ||
            (score == bestScore && priority == bestPriority &&
                distance < bestDistance) ||
            (score == bestScore && priority == bestPriority &&
                distance == bestDistance && group < bestGroup);
        if(better) {
            bestScore = score;
            bestDistance = distance;
            bestPriority = priority;
            bestGroup = group;
        }
    }
    return ModelSourceVisibilityGroup(metadata) == bestGroup;
}

struct ModelDirectionalShadowOutput
{
    float4 Position : SV_Position;
    float2 Uv : TEXCOORD0;
    float3 WorldPosition : TEXCOORD1;
    nointerpolation float4 ClipRect : TEXCOORD2;
};

float ModelSrgbChannelToLinear(float value)
{
    return value <= 0.04045
        ? value / 12.92
        : pow(max((value + 0.055) / 1.055, 0.0), 2.4);
}

float3 ModelSrgbToLinear(float3 color)
{
    return float3(
        ModelSrgbChannelToLinear(color.r),
        ModelSrgbChannelToLinear(color.g),
        ModelSrgbChannelToLinear(color.b)
    );
}

float3 ModelReflectionFilter(float3 baseColor)
{
    float peak = max(baseColor.r, max(baseColor.g, baseColor.b));
    float3 normalizedHue = saturate(baseColor / max(peak, 0.04));
    float3 absorbedColor = lerp(
        float3(0.08, 0.08, 0.08),
        normalizedHue,
        0.88 * sqrt(saturate(peak))
    );
    return lerp(
        float3(1.0, 1.0, 1.0),
        absorbedColor,
        saturate(g_ReflectionTint)
    );
}

float3 ModelEnvironment(float3 direction)
{
    direction = normalize(direction);
    if(g_EnvironmentEnabled == 0u) {
        return 0.0;
    }
    float elevation = direction.z;
    float blendAmount = pow(saturate(abs(elevation)), 0.65);
    float3 gradient = elevation >= 0.0
        ? lerp(g_HorizonColor, g_SkyColor, blendAmount)
        : lerp(g_HorizonColor, g_GroundColor, blendAmount);
    float sunCosine = saturate(dot(
        direction,
        -normalize(g_LightDirection)
    ));
    float sunExponent = min(
        4096.0,
        2.0 / max(g_SunAngularRadius * g_SunAngularRadius, 0.000001)
    );
    return max(
        gradient * g_EnvironmentIntensity +
            g_DirectionalColor * (
                pow(sunCosine, sunExponent) *
                g_SunDiskIntensity * g_DirectionalIntensity
            ),
        0.0
    );
}

float ModelEnvironmentDiffuseWeight()
{
    return 0.60;
}

float3 PbrNeutralToneMap(float3 color)
{
    color = max(color, 0.0);
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;
    float darkest = min(color.r, min(color.g, color.b));
    float offset = darkest < 0.08
        ? darkest - 6.25 * darkest * darkest
        : 0.04;
    color -= offset;
    float peak = max(color.r, max(color.g, color.b));
    if(peak < startCompression) {
        return color;
    }
    const float compressionRange = 1.0 - startCompression;
    float newPeak = 1.0 -
        compressionRange * compressionRange /
        (peak + compressionRange - startCompression);
    color *= newPeak / peak;
    float desaturationAmount = 1.0 -
        rcp(desaturation * (peak - newPeak) + 1.0);
    return lerp(color, newPeak.xxx, desaturationAmount);
}

float ModelLuminance(float3 color)
{
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

float3 ModelAgxContrast(float3 value)
{
    float3 value2 = value * value;
    float3 value4 = value2 * value2;
    return 15.5 * value4 * value2 - 40.14 * value4 * value +
        31.96 * value4 - 6.868 * value2 * value +
        0.4298 * value2 + 0.1191 * value - 0.00232;
}

float3 ModelAgxToneMap(float3 color)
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
    color = ModelAgxContrast(color);
    color = max(mul(outset, color), 0.0);
    return pow(max(color, 0.0), 2.2);
}

float3 ModelToneMapAndGrade(float3 color)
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
        float hdrLuma = ModelLuminance(color);
        float3 tint = lerp(
            g_ShadowTint,
            g_HighlightTint,
            smoothstep(0.16, 1.10, hdrLuma)
        );
        float3 tinted = color * max(tint, 0.0);
        color = tinted * (hdrLuma / max(ModelLuminance(tinted), 0.0001));
    }
    color = g_ToneMapper == 1u
        ? ModelAgxToneMap(color)
        : PbrNeutralToneMap(color);
    if(g_ColorGradingEnabled != 0u) {
        color = max(
            0.18 + (color - 0.18) * g_GradingContrast,
            0.0
        );
        float luma = ModelLuminance(color);
        float saturation = g_GradingSaturation * lerp(
            1.0,
            g_HighlightSaturation,
            smoothstep(0.58, 1.0, luma)
        );
        color = max(lerp(luma.xxx, color, saturation), 0.0);
    }
    return color;
}
)" R"(

float ModelLinearToSrgbChannel(float value)
{
    value = max(value, 0.0);
    return value <= 0.0031308
        ? value * 12.92
        : 1.055 * pow(value, 1.0 / 2.4) - 0.055;
}

float3 ModelLinearToSrgb(float3 color)
{
    return float3(
        ModelLinearToSrgbChannel(color.r),
        ModelLinearToSrgbChannel(color.g),
        ModelLinearToSrgbChannel(color.b)
    );
}

float DistributionGgx(float noH, float alpha)
{
    float alphaSquared = alpha * alpha;
    float factor = (noH * alphaSquared - noH) * noH + 1.0;
    return alphaSquared /
        max(3.14159265 * factor * factor, 0.000001);
}

float VisibilitySmithGgxCorrelated(float noV, float noL, float alpha)
{
    float alphaSquared = alpha * alpha;
    float ggxLight = noV * sqrt(
        (-noL * alphaSquared + noL) * noL + alphaSquared
    );
    float ggxView = noL * sqrt(
        (-noV * alphaSquared + noV) * noV + alphaSquared
    );
    return 0.5 / max(ggxLight + ggxView, 0.00001);
}

float3 FresnelSchlick(float cosine, float3 f0)
{
    float grazing = pow(1.0 - saturate(cosine), 5.0);
    return f0 + (1.0 - f0) * grazing;
}

float3 EvaluateModelDirectLight(
    float3 normal,
    float3 viewDirection,
    float3 lightDirection,
    float3 radiance,
    float3 baseColor,
    float3 f0,
    float3 reflectionFilter,
    float perceptualRoughness)
{
    float noL = saturate(dot(normal, lightDirection));
    float noV = max(abs(dot(normal, viewDirection)), 0.0001);
    float3 halfSum = lightDirection + viewDirection;
    float3 halfVector = halfSum *
        rsqrt(max(dot(halfSum, halfSum), 0.00001));
    float noH = saturate(dot(normal, halfVector));
    float loH = saturate(dot(lightDirection, halfVector));
    float alpha = max(
        perceptualRoughness * perceptualRoughness,
        0.0064
    );
    float distribution = DistributionGgx(noH, alpha);
    float visibility = VisibilitySmithGgxCorrelated(noV, noL, alpha);
    float3 energyFresnel = FresnelSchlick(loH, f0);
    float3 reflectedFresnel = energyFresnel * reflectionFilter;
    float3 diffuse = baseColor * (1.0 - energyFresnel);
    return (diffuse +
        distribution * visibility * reflectedFresnel * 3.14159265) *
        radiance * noL;
}

)" R"(
float ModelProjectVisibilityDepth(float viewZ, float farPlane)
{
    float safeFar = max(farPlane, g_NearPlane + 0.0001);
    float safeViewZ = max(viewZ, g_NearPlane + 0.0001);
    return saturate(
        safeFar / (safeFar - g_NearPlane) -
        (g_NearPlane * safeFar) /
            ((safeFar - g_NearPlane) * safeViewZ)
    );
}

float ModelResolvePrimaryVisibilityDepth(float viewZ, uint metadata)
{
    float geometryDepth = ModelProjectVisibilityDepth(viewZ, g_FarPlane);
    const bool syntheticBackdrop =
        (metadata & 0x80700000u) == 0x80500000u;
    if(syntheticBackdrop) return 0.999999;
    uint priority = (metadata >> 16u) & 0x0Fu;
    if(g_VisibilityMode == 0u) return geometryDepth;
	if(g_VisibilityMode == 3u) return geometryDepth;
    if(g_VisibilityMode == 2u) {
        float band = float(15u - priority);
        return (band + min(geometryDepth, 0.999999) * 0.9999) / 16.0;
    }
    float advantage = max(g_PriorityAdvantageVoxelsPerLevel, 0.0);
    if(advantage <= 0.000001) return geometryDepth;
    float extendedFar = g_FarPlane + 15.0 * advantage;
    float effectiveViewZ = viewZ + float(15u - priority) * advantage;
    float hybridDepth = ModelProjectVisibilityDepth(
        effectiveViewZ,
        extendedFar
    );
    return saturate(hybridDepth - float(priority) * 1e-7);
}

ModelVertexOutput modelVS(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    ModelVertex vertex = g_ModelVertices[vertexId];
    ModelSlice slice = g_ModelSlices[instanceId];
    float4 local = float4(vertex.Position, 1.0);
    float3 world = float3(
        dot(slice.TransformRow0, local),
        dot(slice.TransformRow1, local),
        dot(slice.TransformRow2, local)
    );
    float3 layerOffset = ResolveModelLayerOffset(slice.Metadata);
    world += layerOffset;
    float3 normal = normalize(float3(
        dot(slice.TransformRow0.xyz, vertex.Normal),
        dot(slice.TransformRow1.xyz, vertex.Normal),
        dot(slice.TransformRow2.xyz, vertex.Normal)
    ));
    float3 relativeToCamera = world - g_CameraPosition;
    float viewX = dot(relativeToCamera, g_CameraRight);
    float viewY = dot(relativeToCamera, g_CameraUp);
    float viewZ = dot(relativeToCamera, g_CameraForward);
    float safeViewZ = max(viewZ, 0.0001);
    float projectionScale = rcp(g_TanHalfFieldOfView);
    float ndcX = viewX * projectionScale / (g_AspectRatio * safeViewZ);
    float ndcY = viewY * projectionScale / safeViewZ;
    float geometryDepth = ModelResolvePrimaryVisibilityDepth(
        safeViewZ,
        slice.Metadata
    );
    ModelVertexOutput output;
    output.Position = float4(
        ndcX * safeViewZ,
        ndcY * safeViewZ,
        geometryDepth * safeViewZ,
        safeViewZ
    );
    output.Normal = normal;
    output.Uv = vertex.Uv;
    output.WorldPosition = world;
    output.ClipRect = slice.ClipRect + float4(
        layerOffset.x, layerOffset.x,
        layerOffset.y, layerOffset.y
    );
    output.Metadata = slice.Metadata;
    output.DebugId = slice.DebugId;
    output.ViewClip = float2(viewZ - g_NearPlane, g_FarPlane - viewZ);
    return output;
}

ModelDirectionalShadowOutput directionalShadowModelVS(
    uint vertexId : SV_VertexID,
    uint instanceId : SV_InstanceID
)
{
    ModelVertex vertex = g_ModelVertices[vertexId];
    ModelSlice slice = g_ModelSlices[instanceId];
    float4 local = float4(vertex.Position, 1.0);
    float3 world = float3(
        dot(slice.TransformRow0, local),
        dot(slice.TransformRow1, local),
        dot(slice.TransformRow2, local)
    );
    float3 layerOffset = ResolveModelLayerOffset(slice.Metadata);
    world += layerOffset;
    float3 shadowPosition = float3(
        (dot(world, g_DirectionalShadowRight) -
            g_DirectionalShadowMinimumU) *
            g_DirectionalShadowInverseExtent.x,
        (dot(world, g_DirectionalShadowUp) -
            g_DirectionalShadowMinimumV) *
            g_DirectionalShadowInverseExtent.y,
        (dot(world, g_DirectionalShadowForward) -
            g_DirectionalShadowMinimumDepth) *
            g_DirectionalShadowInverseExtent.z
    );
    ModelDirectionalShadowOutput output;
    output.Position = float4(
        shadowPosition.x * 2.0 - 1.0,
        1.0 - shadowPosition.y * 2.0,
        shadowPosition.z,
        1.0
    );
    output.Uv = vertex.Uv;
    output.WorldPosition = world;
    output.ClipRect = slice.ClipRect + float4(
        layerOffset.x, layerOffset.x,
        layerOffset.y, layerOffset.y
    );
    return output;
}

void directionalShadowModelPS(ModelDirectionalShadowOutput input)
{
    clip(input.WorldPosition.x - input.ClipRect.x);
    clip(input.ClipRect.y - input.WorldPosition.x);
    clip(input.WorldPosition.y - input.ClipRect.z);
    clip(input.ClipRect.w - input.WorldPosition.y);
    clip(g_BaseColor.Sample(g_ModelSampler, input.Uv).a - (1.0 / 255.0));
}

float4 SampleModelColor(ModelVertexOutput input)
{
    clip(input.WorldPosition.x - input.ClipRect.x);
    clip(input.ClipRect.y - input.WorldPosition.x);
    clip(input.WorldPosition.y - input.ClipRect.z);
    clip(input.ClipRect.w - input.WorldPosition.y);
    float4 baseColor = g_BaseColor.Sample(g_ModelSampler, input.Uv);
    clip(baseColor.a - (1.0 / 255.0));
    return baseColor;
}

void modelSourceVisibilityPrepassPS(ModelVertexOutput input)
{
    if(g_VisibilityMode != 3u) return;
    SampleModelColor(input);
    uint2 pixel = uint2(input.Position.xy);
    if(any(pixel >= g_SourceVisibilityRasterSize)) return;
    float viewZ = dot(
        input.WorldPosition - g_CameraPosition,
        g_CameraForward
    );
    uint distanceBits = asuint(max(viewZ, 0.0001)) & 0xFFFFFFF0u;
    uint priority = (input.Metadata >> 16u) & 0x0Fu;
    uint packed = distanceBits | (15u - priority);
    uint group = ModelSourceVisibilityGroup(input.Metadata);
    InterlockedMin(
        g_SourceVisibilityWrite[
            ModelSourceVisibilityIndex(pixel, group)
        ],
        packed
    );
}

float ModelSpecularAa(float3 normal, float roughness)
{
    if(g_SpecularAaEnabled == 0u || g_SpecularAaStrength <= 0.0001)
        return roughness;
    float3 normalDx = ddx(normal);
    float3 normalDy = ddy(normal);
    float variance = min(
        0.25,
        (dot(normalDx, normalDx) + dot(normalDy, normalDy)) *
            (0.50 * g_SpecularAaStrength)
    );
    return sqrt(saturate(roughness * roughness + variance));
}

)" R"(
float3 EvaluateModelLighting(
    ModelVertexOutput input,
    float3 baseColor,
    out float3 directionalLight,
    out float3 unoccludedLight)
{
    float3 normal = normalize(input.Normal);
    float3 lightToSurface = -normalize(g_LightDirection);
    float3 cameraDelta = g_CameraPosition - input.WorldPosition;
    float cameraDistance = length(cameraDelta);
    float3 cameraDirection = cameraDelta / max(cameraDistance, 0.0001);
    float cameraAttenuation = pow(
        saturate(
            1.0 - cameraDistance /
                max(g_CameraLightRange, 0.0001)
        ),
        2.0
    );
    float hemisphere = 0.65 + 0.35 * saturate(normal.z);
    float3 irradiance = g_AmbientColor * g_AmbientIntensity * hemisphere;
    irradiance += ModelEnvironment(normal) *
        (ModelEnvironmentDiffuseWeight() * hemisphere);
    if(g_GiEnabled != 0) {
        irradiance += g_AmbientColor * (g_GiIntensity * 0.12 * hemisphere);
    }
    float3 viewDirection = normalize(cameraDelta);
    float3 color = baseColor * irradiance;
    float modelRoughness = ModelSpecularAa(normal, 0.72);
    const float3 modelF0 = float3(0.04, 0.04, 0.04);
    float3 reflectionFilter = ModelReflectionFilter(baseColor);
    directionalLight = EvaluateModelDirectLight(
        normal,
        viewDirection,
        lightToSurface,
        g_DirectionalColor *
			g_DirectionalIntensity,
        baseColor,
        modelF0,
        reflectionFilter,
        modelRoughness
    );
    color += directionalLight;
    float3 cameraLight = EvaluateModelDirectLight(
        normal,
        viewDirection,
        cameraDirection,
        g_CameraLightColor *
            (g_CameraLightIntensity * cameraAttenuation),
        baseColor,
        modelF0,
        reflectionFilter,
        modelRoughness
    );
    color += cameraLight;
    // Match the global transmission control used by cuboids. Models do not
    // carry authored reflectivity, so their base color alone absorbs and
    // tints light arriving through the back face.
    float directionalBackLight = saturate(dot(-normal, lightToSurface));
    float cameraBackLight = saturate(dot(-normal, cameraDirection));
    float transmissionSilhouette = pow(
        1.0 - saturate(abs(dot(normal, viewDirection))),
        2.0
    );
    float transmissionShape = lerp(0.40, 0.85, transmissionSilhouette);
    float3 transmittedLight = lerp(
        g_DirectionalColor,
        baseColor,
        0.55
    ) * (g_DirectionalIntensity * directionalBackLight);
    transmittedLight += lerp(
        g_CameraLightColor,
        baseColor,
        0.48
    ) * (
        g_CameraLightIntensity * cameraAttenuation * cameraBackLight
    );
    float3 transmissionRadiance = transmittedLight *
        (transmissionShape * g_TransmissionIntensity) *
        sqrt(saturate(baseColor));
    color += transmissionRadiance;
    float3 reflectedEnvironment = ModelEnvironment(
        reflect(-viewDirection, normal)
    );
    color += reflectedEnvironment *
        FresnelSchlick(saturate(dot(normal, viewDirection)), modelF0) *
        reflectionFilter *
        lerp(0.20, 0.07, modelRoughness);
    if(g_FresnelEnabled != 0u && g_FresnelStrength > 0.0001) {
        float artisticFresnel = pow(
            1.0 - saturate(dot(normal, viewDirection)),
            clamp(g_FresnelPower, 0.25, 16.0)
        );
        float3 fresnelColor = lerp(baseColor, g_HighlightTint, 0.65);
        float fresnelLuma = dot(
            fresnelColor,
            float3(0.2126, 0.7152, 0.0722)
        );
        fresnelColor = max(lerp(
            fresnelLuma.xxx,
            fresnelColor,
            g_HighlightSaturation
        ), 0.0);
        color += fresnelColor * artisticFresnel * g_FresnelStrength;
    }
    unoccludedLight = max(
        (cameraLight + transmissionRadiance) * g_Exposure,
        0.0
    );
    return max(color * g_Exposure, 0.0);
}

float4 modelPS(ModelVertexOutput input) : SV_Target
{
	if(!ModelSourceVisibilityAllows(
		input.Metadata, input.Position.xy, g_RenderTargetSize
	)) discard;
    float3 baseColor = ModelSrgbToLinear(SampleModelColor(input).rgb);
    float3 directionalLight = 0.0;
    float3 unoccludedLight = 0.0;
    float3 linearColor = EvaluateModelLighting(
        input,
        baseColor,
        directionalLight,
        unoccludedLight
    );
    const bool syntheticBackdrop =
        (input.Metadata & 0x80700000u) == 0x80500000u;
    if(g_AerialPerspectiveEnabled != 0u && !syntheticBackdrop &&
        g_AerialPerspectiveStrength > 0.0001) {
        float viewDepth = dot(
            input.WorldPosition - g_CameraPosition,
            g_CameraForward
        );
        float depthRatio = saturate(
            (viewDepth - g_NearPlane) /
            max(g_FarPlane - g_NearPlane, 0.0001)
        );
        float aerialWeight = saturate(g_AerialPerspectiveStrength) *
            smoothstep(
                g_AerialPerspectiveStartDepthRatio,
                g_AerialPerspectiveEndDepthRatio,
                depthRatio
            );
        float3 aerialRadiance = (g_EnvironmentEnabled != 0u
            ? g_HorizonColor * g_EnvironmentIntensity
            : g_AmbientColor * g_AmbientIntensity) * g_Exposure;
        linearColor = lerp(linearColor, aerialRadiance, aerialWeight);
    }
    return float4(ModelLinearToSrgb(
        ModelToneMapAndGrade(linearColor)
    ), 1.0);
}

struct ModelEnhancedLightingOutput
{
    float4 Indirect : SV_Target0;
    float4 Direct : SV_Target1;
    float4 Unoccluded : SV_Target2;
};

ModelEnhancedLightingOutput modelEnhancedLinearPS(ModelVertexOutput input)
{
	if(!ModelSourceVisibilityAllows(
		input.Metadata, input.Position.xy, g_RenderTargetSize
	)) discard;
    float3 baseColor = ModelSrgbToLinear(SampleModelColor(input).rgb);
    float3 directionalLight = 0.0;
    float3 unoccludedLight = 0.0;
    float3 total = EvaluateModelLighting(
        input,
        baseColor,
        directionalLight,
        unoccludedLight
    );
    float hemisphere = 0.65 + 0.35 * saturate(normalize(input.Normal).z);
    // Safe retains the inexpensive raster fill. Balanced/High/Ultra remove it
    // only when the effective tier actually traces a diffuse bounce.
    float3 rasterGi = g_GiEnabled != 0 &&
        g_EffectiveDiffuseBounce != 0u
        ? baseColor * g_AmbientColor *
            (g_GiIntensity * 0.12 * hemisphere * g_Exposure)
        : 0.0;
    ModelEnhancedLightingOutput output;
    output.Indirect = float4(max(
        total - directionalLight * g_Exposure -
            unoccludedLight - rasterGi,
        0.0
    ), 1.0);
    output.Direct = float4(
        max(directionalLight * g_Exposure, 0.0),
        1.0
    );
    output.Unoccluded = float4(unoccludedLight, 1.0);
    return output;
}

uint HashModelEnhancedSurface(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

struct ModelEnhancedGBufferOutput
{
    float4 PositionDepth : SV_Target0;
    float4 NormalRoughness : SV_Target1;
    uint SurfaceData : SV_Target2;
    float2 PresentationAmbient : SV_Target3;
};

ModelEnhancedGBufferOutput modelEnhancedGBufferPS(ModelVertexOutput input)
{
	if(!ModelSourceVisibilityAllows(
		input.Metadata, input.Position.xy, g_VisibilityTraceSize
	)) discard;
	SampleModelColor(input);
    float3 normal = normalize(input.Normal);
    float roughness = ModelSpecularAa(normal, 0.72);
    float viewZ = dot(
        input.WorldPosition - g_CameraPosition,
        g_CameraForward
    );
    uint surfaceId = (HashModelEnhancedSurface(input.DebugId) & 0x7ffffffeu) | 1u;
    if((input.Metadata & 0x40000000u) != 0u) {
        surfaceId |= 0x80000000u;
    }
    ModelEnhancedGBufferOutput output;
    output.PositionDepth = float4(input.WorldPosition, viewZ);
    output.NormalRoughness = float4(normal, roughness);
    output.SurfaceData = surfaceId;
    output.PresentationAmbient = float2(1.0, 1.0);
    return output;
}
)";
