const char InstancedVoxelShader[] = R"(
struct VoxelInstance
{
    float3 Position;
    float SizeX;
    float SizeY;
    float SizeZ;
    uint PaletteReference;
    uint PackedColor;
    uint Metadata;
    uint DebugId;
    uint PackedMaterial;
    uint MaterialId;
    float4 HingeTransform;
    float4 TopCornerOffsets;
};

StructuredBuffer<VoxelInstance> g_Instances;
StructuredBuffer<VoxelInstance> g_EnhancedBlocksRaster;
StructuredBuffer<VoxelInstance> g_DirectionalShadowBlocks;
Texture2D<float> g_EmissionFlickerNoise;
SamplerState g_EmissionFlickerSampler;
RWStructuredBuffer<uint> g_SourceVisibilityWrite;
StructuredBuffer<uint> g_SourceVisibilityRead;

cbuffer SourceVisibilityConstants
{
    uint2 g_SourceVisibilitySize;
    uint g_SourceVisibilityGroupCount;
    uint g_SourceVisibilityEntryCount;
};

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
    float3 g_ShadowRight;
    float g_ShadowMinimumU;
    float3 g_ShadowUp;
    float g_ShadowMinimumV;
    float3 g_ShadowForward;
    float g_ShadowMinimumDepth;
    float3 g_ShadowInverseExtent;
    float g_ShadowTexelWorldSize;
    uint g_DirectionalShadowEnabled;
    float g_DirectionalShadowStrength;
    float g_DirectionalShadowAngularRadius;
    float g_DirectionalShadowDepthBias;
};

float3 ResolveLayerOffset(uint metadata)
{
    if((metadata & 0x40000000u) != 0u) {
        return g_LayerOffsets[4].xyz;
    }
    if((metadata & 0x80000000u) == 0u) return 0.0;
    uint encodedLayer = (metadata >> 20u) & 0x07u;
    // Encoded 1..4 are BG1..BG4. Zero is unknown and five is the backdrop,
    // neither of which belongs to one of the authored layer translations.
    return encodedLayer >= 1u && encodedLayer <= 4u
        ? g_LayerOffsets[encodedLayer - 1u].xyz
        : 0.0;
}

struct VertexOutput
{
    float4 Position : SV_Position;
    float4 Color : COLOR0;
    float3 Normal : NORMAL0;
    nointerpolation uint PackedMaterial : MATERIAL0;
    float3 WorldPosition : TEXCOORD0;
    nointerpolation uint PackedAmbientAccess : AMBIENT0;
    float SideHeight : TEXCOORD3;
    nointerpolation uint Metadata : META0;
    nointerpolation uint DebugId : DEBUG0;
    nointerpolation uint FaceMask : FACE0;
    nointerpolation uint FaceIndex : FACE1;
    nointerpolation float2 HingeSinCos : TEXCOORD4;
    float2 FaceUv : TEXCOORD5;
    float2 ClipDistance : SV_ClipDistance0;
};

uint SourceVisibilityGroup(uint metadata)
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

uint PackSourceVisibility(float viewZ, uint metadata)
{
    uint distanceBits = asuint(max(viewZ, 0.0001)) & 0xFFFFFFF0u;
    uint priority = (metadata >> 16u) & 0x0Fu;
    return distanceBits | (15u - priority);
}

uint SourceVisibilityIndex(uint2 pixel, uint group)
{
    return group * g_SourceVisibilityRasterSize.x *
        g_SourceVisibilityRasterSize.y +
        pixel.y * g_SourceVisibilityRasterSize.x + pixel.x;
}

bool SourceVisibilityAllows(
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
                SourceVisibilityIndex(pixel, authoredGroup)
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
            SourceVisibilityIndex(pixel, group)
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
    return SourceVisibilityGroup(metadata) == bestGroup;
}

void sourceVisibilityPrepassPS(VertexOutput input)
{
    if(g_VisibilityMode != 3u) return;
    uint2 pixel = uint2(input.Position.xy);
    if(any(pixel >= g_SourceVisibilityRasterSize)) return;
    float viewZ = dot(
        input.WorldPosition - g_CameraPosition,
        g_CameraForward
    );
    uint group = SourceVisibilityGroup(input.Metadata);
    uint packed = PackSourceVisibility(viewZ, input.Metadata);
    InterlockedMin(
        g_SourceVisibilityWrite[SourceVisibilityIndex(pixel, group)],
        packed
    );
}

[numthreads(256, 1, 1)]
void sourceVisibilityClearCS(uint3 dispatchId : SV_DispatchThreadID)
{
    if(dispatchId.x < g_SourceVisibilityEntryCount) {
        g_SourceVisibilityWrite[dispatchId.x] = 0xFFFFFFFFu;
    }
}

uint BlockPointIndex(uint vertexId)
{
    if(vertexId < 6) {
        if(vertexId == 0u || vertexId == 3u) return 0u;
        if(vertexId == 1u) return 1u;
        if(vertexId == 2u || vertexId == 4u) return 2u;
        return 3u;
    }
    if(vertexId < 30) {
        uint sideVertex = vertexId - 6;
        uint side = sideVertex / 6;
        uint corner = sideVertex % 6;
        uint nextSide = (side + 1) & 3;
        if(corner == 0 || corner == 3) return 4 + side;
        if(corner == 1) return 4 + nextSide;
        if(corner == 2 || corner == 4) return nextSide;
        return side;
    }
    uint bottomVertex = min(vertexId - 30u, 5u);
    if(bottomVertex == 0u || bottomVertex == 3u) return 4u;
    if(bottomVertex == 1u || bottomVertex == 5u) return 6u;
    if(bottomVertex == 2u) return 5u;
    return 7u;
}

uint BlockFaceBit(uint vertexId)
{
    if(vertexId < 6) return 1u;
    if(vertexId < 30) return 1u << (1u + (vertexId - 6u) / 6u);
    return 1u << 5u;
}

uint BlockFaceIndex(uint vertexId)
{
    if(vertexId < 6u) return 0u;
    if(vertexId < 30u) return 1u + (vertexId - 6u) / 6u;
    return 5u;
}

float2 BlockFaceUv(uint vertexId, uint pointIndex)
{
    if(vertexId < 6u || vertexId >= 30u) {
		uint corner = pointIndex & 3u;
		return float2(
			corner == 1u || corner == 2u ? 1.0 : 0.0,
			corner >= 2u ? 1.0 : 0.0
		);
    }
	uint corner = (vertexId - 6u) % 6u;
	if(corner == 0u || corner == 3u) return float2(0.0, 0.0);
	if(corner == 1u) return float2(1.0, 0.0);
	if(corner == 2u || corner == 4u) return float2(1.0, 1.0);
	return float2(0.0, 1.0);
}

bool BlockFaceVisible(VoxelInstance instance, uint vertexId)
{
    uint faceMask = instance.MaterialId & 0x3Fu;
    return faceMask == 0u || (faceMask & BlockFaceBit(vertexId)) != 0u;
}

float3 BlockPoint(VoxelInstance instance, uint pointIndex)
{
    float topZ = instance.Position.z + instance.SizeZ * 0.5;
    float baseZ = instance.Position.z - instance.SizeZ * 0.5;
    const float2 offsets[4] = {
        float2(-0.5, -0.5),
        float2( 0.5, -0.5),
        float2( 0.5,  0.5),
        float2(-0.5,  0.5)
    };
    uint corner = pointIndex & 3;
    float3 hingePoint = float3(
        instance.Position.xy +
            offsets[corner] * float2(instance.SizeX, instance.SizeY),
        pointIndex < 4 ? topZ + instance.TopCornerOffsets[corner] : baseZ
    );
    float relativeY = hingePoint.y - instance.HingeTransform.x;
    float relativeZ = hingePoint.z - instance.HingeTransform.y;
    hingePoint.y = instance.HingeTransform.x +
        relativeY * instance.HingeTransform.w -
        relativeZ * instance.HingeTransform.z;
    hingePoint.z = instance.HingeTransform.y +
        relativeY * instance.HingeTransform.z +
        relativeZ * instance.HingeTransform.w;
    return hingePoint + ResolveLayerOffset(instance.Metadata);
}

float4 UnpackColor(uint value)
{
    return float4(
        float((value >> 16) & 255),
        float((value >> 8) & 255),
        float(value & 255),
        float((value >> 24) & 255)
    ) / 255.0;
}

float SrgbChannelToLinear(float value)
{
    return value <= 0.04045
        ? value / 12.92
        : pow(max((value + 0.055) / 1.055, 0.0), 2.4);
}

float3 SrgbToLinear(float3 color)
{
    return float3(
        SrgbChannelToLinear(color.r),
        SrgbChannelToLinear(color.g),
        SrgbChannelToLinear(color.b)
    );
}

float PerceptualLuminance(float3 color)
{
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

float3 BoostChroma(float3 color, float saturation)
{
    float luminance = PerceptualLuminance(color);
    return max(lerp(luminance.xxx, color, saturation), 0.0);
}

float VoxelDiffuseEnergyShare(float authoredReflectivity)
{
    // Keep a deliberate 35% floor for the stylized SNES palette: a fully
    // reflective authored pixel reads as colored polished material instead of
    // becoming an unrealistically black metal in dim scenes.
    return lerp(1.0, 0.35, saturate(authoredReflectivity));
}

float3 VoxelReflectionFilter(float3 baseColor)
{
    // Normalize the material hue before applying its absorption. Using only
    // sqrt(baseColor) retained too much neutral energy in the weak channels,
    // so a white key light still produced a white Fresnel stripe. The low
    // luminance floor keeps black SNES pixels stable without whitening color.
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

float3 VoxelReflectiveF0(float3 baseColor, float authoredReflectivity)
{
    // Preserve the legacy normal-incidence response at reflectionTint=0. The
    // separate reflection filter colors this lobe, its grazing response and
    // environment/rim contributions together instead of affecting authored
    // reflection pixels only.
    float3 legacyReflector = lerp(
        float3(0.65, 0.65, 0.65),
        saturate(baseColor),
        0.18
    );
    return lerp(
        float3(0.03, 0.03, 0.03),
        legacyReflector,
        saturate(authoredReflectivity)
    );
}

)" R"(

float3 ProceduralEnvironment(float3 direction)
{
    direction = normalize(direction);
    if(g_EnvironmentEnabled == 0u) {
        // Ambient light has its own explicit term at each surface. Returning
        // it again here made Environment on/off nearly indistinguishable.
        return 0.0;
    }
    float elevation = direction.z;
    float blendAmount = pow(saturate(abs(elevation)), 0.65);
    float3 gradient = elevation >= 0.0
        ? lerp(g_HorizonColor, g_SkyColor, blendAmount)
        : lerp(g_HorizonColor, g_GroundColor, blendAmount);
    float3 sunDirection = -normalize(g_LightDirection);
    float sunCosine = saturate(dot(direction, sunDirection));
    float sunExponent = min(
        4096.0,
        2.0 / max(g_SunAngularRadius * g_SunAngularRadius, 0.000001)
    );
    float sun = pow(sunCosine, sunExponent) * g_SunDiskIntensity;
    return max(
        gradient * g_EnvironmentIntensity +
            g_DirectionalColor * (sun * g_DirectionalIntensity),
        0.0
    );
}

float EnvironmentDiffuseWeight()
{
    // The procedural gradient is a meaningful colored fill, not a faint
    // reflection-only accent. Keep this separate from ambientIntensity.
    return 0.60;
}

float VoxelSideGradient(float sideHeight)
{
    if(sideHeight < 0.0) {
        return 1.0;
    }
    float height = saturate(sideHeight);
    float smoothHeight = height * height * (3.0 - 2.0 * height);
    // A darker foot grounds each extrusion while the restrained upper lift
    // suggests a tiny bevel. The smooth curve avoids visible bands on tall
    // authored bumps and preserves the source hue.
    float shade = lerp(0.52, 1.02, smoothHeight);
    float softMiddleLift = 4.0 * height * (1.0 - height) * 0.02;
    float upperHighlight = smoothstep(0.58, 1.0, height) * 0.06;
    return shade + softMiddleLift + upperHighlight;
}

// Khronos PBR Neutral: a compact hue-preserving highlight shoulder intended
// for well-exposed PBR output. Input and output use the renderer's existing
// linear Rec.709 working convention.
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

float3 AgxContrastApproximation(float3 value)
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

float3 AgxToneMap(float3 color)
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
    color = AgxContrastApproximation(color);
    color = max(mul(outset, color), 0.0);
    // The sigmoid operates in a perceptual domain. Return display-linear so
    // the caller can apply the target's explicit sRGB transfer exactly once.
    return pow(max(color, 0.0), 2.2);
}

float3 ToneMapAndGrade(float3 color)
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
        float hdrLuma = PerceptualLuminance(color);
        float highlightWeight = smoothstep(0.16, 1.10, hdrLuma);
        float3 tint = lerp(g_ShadowTint, g_HighlightTint, highlightWeight);
        float3 tinted = color * max(tint, 0.0);
        color = tinted * (hdrLuma /
            max(PerceptualLuminance(tinted), 0.0001));
    }
    color = g_ToneMapper == 1u
        ? AgxToneMap(color)
        : PbrNeutralToneMap(color);
    if(g_ColorGradingEnabled != 0u) {
        color = max(
            0.18 + (color - 0.18) * g_GradingContrast,
            0.0
        );
        float luma = PerceptualLuminance(color);
        float highlightWeight = smoothstep(0.58, 1.0, luma);
        float saturation = g_GradingSaturation * lerp(
            1.0,
            g_HighlightSaturation,
            highlightWeight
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

float3 EvaluateDirectLight(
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
    float3 specular = distribution * visibility * reflectedFresnel;
    // PI compensates for the project's legacy light-intensity calibration:
    // Lambert diffuse remains numerically comparable while Fresnel removes
    // energy that is reflected by the microfacet lobe.
    // Absorbed wavelengths become heat rather than being returned to diffuse.
    // Keep the unfiltered Fresnel term for energy removal and apply the
    // material-color filter only to light that actually leaves as reflection.
    float3 diffuse = baseColor * (1.0 - energyFresnel);
    return (diffuse + specular * 3.14159265) * radiance * noL;
}

float ComputeSpecularAmbientAccess(
    float noV,
    float ambientAccess,
    float perceptualRoughness)
{
    return saturate(
        pow(
            noV + ambientAccess,
            exp2(-16.0 * perceptualRoughness - 1.0)
        ) -
        1.0 + ambientAccess
    );
}

uint BuildPackedAmbientAccess(
    VoxelInstance instance,
    uint faceIndex)
{
    // Only compactCS writes this private marker. Legacy/CPU blocks retain the
    // public 80-byte instance ABI and render with neutral local AO.
    if((instance.MaterialId & 0x80000000u) == 0u) return 0xFFu;

    // Six faces carry four two-bit accessibility levels each. compactCS uses
    // PaletteReference for faces 0..3, MaterialId[27:20] for face 4, and the
    // otherwise unused compact color alpha for face 5. RGB, face/density bits,
    // and the public VoxelInstance layout remain unchanged.
    return (faceIndex < 4u
        ? instance.PaletteReference >> (faceIndex * 8u)
        : (faceIndex == 4u
            ? instance.MaterialId >> 20u
            : instance.PackedColor >> 24u)) & 0xFFu;
}
)" R"(

float ProjectVisibilityDepth(float viewZ, float farPlane)
{
    float safeFar = max(farPlane, g_NearPlane + 0.0001);
    float safeViewZ = max(viewZ, g_NearPlane + 0.0001);
    return saturate(
        safeFar / (safeFar - g_NearPlane) -
        (g_NearPlane * safeFar) /
            ((safeFar - g_NearPlane) * safeViewZ)
    );
}

float ResolvePrimaryVisibilityDepth(float viewZ, uint metadata)
{
    float geometryDepth = ProjectVisibilityDepth(viewZ, g_FarPlane);
    const bool syntheticBackdrop =
        (metadata & 0x80700000u) == 0x80500000u;
    if(syntheticBackdrop) return 0.999999;
    uint priority = (metadata >> 16u) & 0x0Fu;
    if(g_VisibilityMode == 0u) return geometryDepth;
	if(g_VisibilityMode == 3u) return geometryDepth;
    if(g_VisibilityMode == 2u) {
        // Sixteen disjoint bands reproduce PPU-first visibility. Geometric
        // camera depth remains available to order surfaces inside one rank.
        float band = float(15u - priority);
        return (band + min(geometryDepth, 0.999999) * 0.9999) / 16.0;
    }
    float advantage = max(g_PriorityAdvantageVoxelsPerLevel, 0.0);
    if(advantage <= 0.000001) return geometryDepth;
    // The common +15*advantage offset keeps the projected distance positive
    // without changing comparisons: lower viewZ-priority*advantage wins.
    float extendedFar = g_FarPlane + 15.0 * advantage;
    float effectiveViewZ = viewZ + float(15u - priority) * advantage;
    float hybridDepth = ProjectVisibilityDepth(effectiveViewZ, extendedFar);
    // Resolve the exact crossover deterministically in favor of higher PPU
    // priority without changing the authored threshold perceptibly.
    return saturate(hybridDepth - float(priority) * 1e-7);
}
)" R"(

VertexOutput BuildVoxelVertex(uint vertexId, VoxelInstance instance)
{
    float3 world = instance.Position;
    uint triangleBase = (vertexId / 3) * 3;
    uint pointIndex = BlockPointIndex(vertexId);
    float3 point0 = BlockPoint(instance, BlockPointIndex(triangleBase));
    float3 point1 = BlockPoint(instance, BlockPointIndex(triangleBase + 1));
    float3 point2 = BlockPoint(instance, BlockPointIndex(triangleBase + 2));
    world = BlockPoint(instance, pointIndex);
	float3 hardNormal = normalize(
		cross(point1 - point0, point2 - point0)
	);
    bool visible = BlockFaceVisible(instance, vertexId);
    float3 relativeToCamera = world - g_CameraPosition;
    float viewX = dot(relativeToCamera, g_CameraRight);
    float viewY = dot(relativeToCamera, g_CameraUp);
    float viewZ = dot(relativeToCamera, g_CameraForward);
    float safeViewZ = max(viewZ, 0.0001);
    float projectionScale = rcp(g_TanHalfFieldOfView);
    float ndcX = viewX * projectionScale / (g_AspectRatio * safeViewZ);
    float ndcY = viewY * projectionScale / safeViewZ;
    float geometryDepth = ResolvePrimaryVisibilityDepth(
        safeViewZ,
        instance.Metadata
    );
    VertexOutput output;
    output.Position = float4(
        ndcX * safeViewZ,
        ndcY * safeViewZ,
        geometryDepth * safeViewZ,
        safeViewZ
    );
    float sideHeight = vertexId >= 6 && vertexId < 30
        ? (pointIndex < 4 ? 1.0 : 0.0)
        : -1.0;
    output.Color = UnpackColor(instance.PackedColor);
    output.Normal = visible ? hardNormal : float3(0.0, 0.0, 1.0);
    output.PackedMaterial = instance.PackedMaterial;
    output.WorldPosition = world;
    uint faceIndex = BlockFaceIndex(vertexId);
    output.PackedAmbientAccess = BuildPackedAmbientAccess(
        instance, faceIndex
    );
    output.SideHeight = sideHeight;
    output.Metadata = instance.Metadata;
    output.DebugId = instance.DebugId;
    uint faceMask = instance.MaterialId & 0x3Fu;
    output.FaceMask = faceMask == 0u ? 0x3Fu : faceMask;
    output.FaceIndex = faceIndex;
    output.HingeSinCos = instance.HingeTransform.zw;
    output.FaceUv = BlockFaceUv(vertexId, pointIndex);
    output.ClipDistance = visible
        ? float2(viewZ - g_NearPlane, g_FarPlane - viewZ)
        : float2(-1.0, -1.0);
    return output;
}
)" R"(

struct CompactAsset
{
    uint DepthBase;
    uint MaterialBase;
    uint ContentRevision;
    uint FlagsAndDensity;
    uint ExtensionIndex;
    uint Reserved0;
    float OffsetX;
    float OffsetY;
    float OffsetZ;
    float Displace;
    float Weight;
    float DepthMultiplier;
    float Randomness;
    float Reserved1;
    uint Reserved2;
    uint Reserved3;
};

struct CompactOccurrence
{
    uint AssetIndex;
    uint PackedOriginXY;
    uint VisibleMaskLo;
    uint VisibleMaskHi;
    uint Metadata;
    uint DebugBase;
    uint RandomSeed;
    uint PackedOrientationAndPage;
    float HingePivotY;
    float HingePivotZ;
    float HingeSin;
    float HingeCos;
    uint4 Neighbor0;
    uint4 Neighbor1;
};

StructuredBuffer<CompactAsset> g_TileAssets;
StructuredBuffer<float> g_TileDepths;
StructuredBuffer<uint> g_TileMaterials;
StructuredBuffer<CompactOccurrence> g_TileOccurrences;
StructuredBuffer<uint2> g_TileRefs;
StructuredBuffer<uint> g_ColorLut;
RWStructuredBuffer<VoxelInstance> g_CompactBlocksUav;
StructuredBuffer<VoxelInstance> g_CompactBlocks;

cbuffer CompactComputeConstants
{
    uint g_CompactDensity;
    uint g_CompactRefBase;
    uint g_CompactReferenceCount;
    uint g_CompactOutputBase;
    float2 g_CompactCellSize;
    float g_CompactGeometryScale;
    uint g_CompactAmbientOcclusionEnabled;
};

uint CompactCanonicalCell(CompactOccurrence occurrence, uint displayedCell)
{
    uint x = displayedCell & 7u;
    uint y = displayedCell >> 3;
    if((occurrence.PackedOrientationAndPage & 1u) != 0) x = 7u - x;
    if((occurrence.PackedOrientationAndPage & 2u) != 0) y = 7u - y;
    return y * 8u + x;
}

uint CompactCanonicalSourceIndex(
    CompactOccurrence occurrence,
    uint displayedCell)
{
    uint local = CompactCanonicalCell(occurrence, displayedCell);
    uint pageBase = (occurrence.PackedOrientationAndPage >> 4) & 0x0FFFu;
    uint stride = ((occurrence.PackedOrientationAndPage >> 16) & 0x3Fu) + 1u;
    return pageBase + (local >> 3) * stride + (local & 7u);
}

uint CompactPrimaryAssetIndex(CompactOccurrence occurrence)
{
    return occurrence.AssetIndex & 0x0FFFu;
}

uint CompactFallbackAssetIndex(CompactOccurrence occurrence)
{
    return (occurrence.AssetIndex >> 12) & 0x0FFFu;
}

uint CompactFallbackCell(CompactOccurrence occurrence, uint primaryCell)
{
    uint x = primaryCell & 7u;
    uint y = primaryCell >> 3;
    if((occurrence.AssetIndex & 0x01000000u) != 0) x = 7u - x;
    if((occurrence.AssetIndex & 0x02000000u) != 0) y = 7u - y;
	x = (x + ((occurrence.AssetIndex >> 26) & 7u)) & 7u;
	y = (y + ((occurrence.AssetIndex >> 29) & 7u)) & 7u;
    return y * 8u + x;
}

bool CompactMaskContains(CompactOccurrence occurrence, uint cell)
{
    return cell < 32u
        ? (occurrence.VisibleMaskLo & (1u << cell)) != 0
        : (occurrence.VisibleMaskHi & (1u << (cell - 32u))) != 0;
}

uint CompactNeighbor(CompactOccurrence occurrence, uint direction)
{
    uint packed = direction < 4u
        ? occurrence.Neighbor0[direction]
        : occurrence.Neighbor1[direction - 4u];
    uint index = packed & 0xFFFFu;
    return index == 0xFFFFu ? 0xFFFFFFFFu : index;
}

uint CompactCoSpatialNext(CompactOccurrence occurrence)
{
    uint index = occurrence.Neighbor0[0] >> 16;
    return index == 0xFFFFu ? 0xFFFFFFFFu : index;
}

float CompactRandom(
    uint seed,
    uint canonicalSourceIndex,
    uint density,
    uint subIndex)
{
    uint value = seed ^ (canonicalSourceIndex * 0x9E3779B9u) ^
        (density * 0x85EBCA6Bu) ^ (subIndex * 0xC2B2AE35u);
    value ^= value >> 16;
    value *= 0x7FEB352Du;
    value ^= value >> 15;
    value *= 0x846CA68Bu;
    value ^= value >> 16;
    return float(value & 0x00FFFFFFu) / 16777215.0;
}

void CompactResolveDepthSpan(
    CompactOccurrence occurrence,
    CompactAsset asset,
    uint displayedCell,
    uint density,
    uint subIndex,
    out float depth,
    out float top)
{
    uint canonicalCell = CompactCanonicalCell(occurrence, displayedCell);
    CompactAsset depthAsset = g_TileAssets[0];
    uint depthCell = canonicalCell;
    if((asset.FlagsAndDensity & 0x10u) != 0) {
        depthAsset = asset;
    } else {
        uint fallbackIndex = CompactFallbackAssetIndex(occurrence);
        CompactAsset fallbackAsset = g_TileAssets[fallbackIndex];
        if(fallbackIndex != 0u &&
            (fallbackAsset.FlagsAndDensity & 0x10u) != 0) {
            depthAsset = fallbackAsset;
            depthCell = CompactFallbackCell(occurrence, canonicalCell);
        }
    }
    depth = (
        g_TileDepths[depthAsset.DepthBase + depthCell] *
            asset.DepthMultiplier + asset.Weight
    ) * g_CompactGeometryScale;
    if(asset.Randomness != 0.0) {
        depth += asset.Randomness * g_CompactGeometryScale * CompactRandom(
            occurrence.RandomSeed,
            CompactCanonicalSourceIndex(occurrence, displayedCell),
            density,
            subIndex
        );
    }
    top = (asset.Displace + asset.OffsetZ) *
        g_CompactGeometryScale + depth;
}

bool CompactSameHinge(
    CompactOccurrence left,
    CompactOccurrence right)
{
    return abs(left.HingePivotY - right.HingePivotY) < 0.00001 &&
        abs(left.HingePivotZ - right.HingePivotZ) < 0.00001 &&
        abs(left.HingeSin - right.HingeSin) < 0.00001 &&
        abs(left.HingeCos - right.HingeCos) < 0.00001;
}

bool CompactResolveRelativeSpan(
    uint occurrenceIndex,
    int localX,
    int localY,
    int subX,
    int subY,
    uint density,
    out float bottom,
    out float top)
{
    bottom = 0.0;
    top = 0.0;
    int tileX = localX < 0 ? -1 : (localX >= 8 ? 1 : 0);
    int tileY = localY < 0 ? -1 : (localY >= 8 ? 1 : 0);
    uint sampleOccurrence = occurrenceIndex;
    bool valid = true;
    if(tileX != 0 || tileY != 0) {
        uint direction = 0u;
        if(tileX == 0 && tileY < 0) direction = 0u;
        else if(tileX > 0 && tileY < 0) direction = 1u;
        else if(tileX > 0 && tileY == 0) direction = 2u;
        else if(tileX > 0 && tileY > 0) direction = 3u;
        else if(tileX == 0 && tileY > 0) direction = 4u;
        else if(tileX < 0 && tileY > 0) direction = 5u;
        else if(tileX < 0 && tileY == 0) direction = 6u;
        else direction = 7u;
        sampleOccurrence = CompactNeighbor(
            g_TileOccurrences[occurrenceIndex], direction
        );
        valid = sampleOccurrence != 0xFFFFFFFFu;
    }
    localX = (localX + 8) & 7;
    localY = (localY + 8) & 7;
    if(subX < 0) subX += int(density);
    else if(subX >= int(density)) subX -= int(density);
    if(subY < 0) subY += int(density);
    else if(subY >= int(density)) subY -= int(density);
    if(!valid) return false;
    uint displayedCell = uint(localY * 8 + localX);
    uint firstOccurrence = sampleOccurrence;
    CompactOccurrence source = g_TileOccurrences[occurrenceIndex];
    [loop]
    for(uint attempt = 0u; attempt < 64u; attempt++) {
        CompactOccurrence candidate =
            g_TileOccurrences[sampleOccurrence];
        if((candidate.PackedOrientationAndPage & 4u) == 0u &&
            CompactSameHinge(source, candidate) &&
            CompactMaskContains(candidate, displayedCell)) {
            CompactAsset asset = g_TileAssets[
                CompactPrimaryAssetIndex(candidate)
            ];
            uint candidateDensity =
                (asset.FlagsAndDensity >> 16) & 0x0Fu;
            if(candidateDensity != density) {
                return false;
            }
            float depth = 0.0;
            CompactResolveDepthSpan(
                candidate, asset, displayedCell, density,
                uint(subY) * density + uint(subX),
                depth, top
            );
            bottom = top - depth;
            return true;
        }
        uint next = CompactCoSpatialNext(candidate);
        if(next == 0xFFFFFFFFu || next == firstOccurrence) break;
        sampleOccurrence = next;
    }
    return false;
}
)" R"(

int2 CompactAdjacentOffset(uint direction)
{
    if(direction == 0u) return int2( 0, -1);
    if(direction == 1u) return int2( 1, -1);
    if(direction == 2u) return int2( 1,  0);
    if(direction == 3u) return int2( 1,  1);
    if(direction == 4u) return int2( 0,  1);
    if(direction == 5u) return int2(-1,  1);
    if(direction == 6u) return int2(-1,  0);
    return int2(-1, -1);
}

bool CompactResolveAdjacentSpan(
    uint occurrenceIndex,
    uint localX,
    uint localY,
    uint subX,
    uint subY,
    uint density,
    uint direction,
    out float bottom,
    out float top)
{
    int2 offset = CompactAdjacentOffset(direction);
    int sampleLocalX = int(localX);
    int sampleLocalY = int(localY);
    int sampleSubX = int(subX) + offset.x;
    int sampleSubY = int(subY) + offset.y;
    if(sampleSubX < 0) sampleLocalX--;
    else if(sampleSubX >= int(density)) sampleLocalX++;
    if(sampleSubY < 0) sampleLocalY--;
    else if(sampleSubY >= int(density)) sampleLocalY++;
    return CompactResolveRelativeSpan(
        occurrenceIndex,
        sampleLocalX,
        sampleLocalY,
        sampleSubX,
        sampleSubY,
        density,
        bottom,
        top
    );
}

float CompactSpanHeightOcclusion(
    uint validMask,
    uint direction,
    float bottom,
    float top,
    float height,
    float radius)
{
    if((validMask & (1u << direction)) == 0u) return 0.0;
    float distanceToSpan = max(max(bottom - height, height - top), 0.0);
    return saturate(1.0 - distanceToSpan / max(radius, 0.00001));
}

float CompactSpanPlaneOcclusion(
    uint validMask,
    uint direction,
    float bottom,
    float top,
    float planeHeight,
    float radius,
    bool positiveSide)
{
    if((validMask & (1u << direction)) == 0u) return 0.0;
    float protrusion = positiveSide
        ? top - planeHeight
        : planeHeight - bottom;
    if(protrusion <= 0.0) return 0.0;
    float gap = positiveSide
        ? max(bottom - planeHeight, 0.0)
        : max(planeHeight - top, 0.0);
    float safeRadius = max(radius, 0.00001);
    return saturate(protrusion / safeRadius) *
        saturate(1.0 - gap / safeRadius);
}

uint CompactAmbientAccessLevel(
    float sideA,
    float sideB,
    float diagonal)
{
    // Preserve classic voxel-AO for binary inputs while allowing height
    // differences to fade through the four packed access levels.
    float occlusion = max(
        min(sideA, sideB),
        (sideA + sideB + diagonal) / 3.0
    );
    return (uint)floor(saturate(1.0 - occlusion) * 3.0 + 0.5);
}

void CompactPackAmbientAccess(
    inout uint2 packedAccess,
    uint faceIndex,
    uint faceCorner,
    uint accessLevel)
{
    uint bitOffset = (faceIndex * 4u + faceCorner) * 2u;
    if(bitOffset < 32u) {
        packedAccess.x |= (accessLevel & 3u) << bitOffset;
    } else {
        packedAccess.y |= (accessLevel & 3u) << (bitOffset - 32u);
    }
}

VoxelInstance ExpandCompactVoxel(uint expandedInstanceId)
{
    uint densitySquared = g_CompactDensity * g_CompactDensity;
    uint referenceIndex = expandedInstanceId / densitySquared;
    uint subIndex = expandedInstanceId - referenceIndex * densitySquared;
    uint2 reference = g_TileRefs[g_CompactRefBase + referenceIndex];
    uint displayedCell = reference.x & 0x3Fu;
    uint occurrenceIndex = (reference.x >> 6) & 0xFFFFu;
    CompactOccurrence occurrence = g_TileOccurrences[occurrenceIndex];
    CompactAsset asset = g_TileAssets[CompactPrimaryAssetIndex(occurrence)];
    uint canonicalCell = CompactCanonicalCell(occurrence, displayedCell);
    uint localX = displayedCell & 7u;
    uint localY = displayedCell >> 3;
    uint subX = subIndex % g_CompactDensity;
    uint subY = subIndex / g_CompactDensity;
    float depth = 0.0;
    float top = 0.0;
    CompactResolveDepthSpan(
        occurrence, asset, displayedCell, g_CompactDensity, subIndex,
        depth, top
    );
    int originX = (int(occurrence.PackedOriginXY << 16)) >> 16;
    int originY = int(occurrence.PackedOriginXY) >> 16;
    VoxelInstance instance = (VoxelInstance)0;
    instance.Position = float3(
        (float(originX) + float(localX) + asset.OffsetX +
            (float(subX) + 0.5) / float(g_CompactDensity)) *
                g_CompactCellSize.x,
        (float(originY) + float(localY) + asset.OffsetY +
            (float(subY) + 0.5) / float(g_CompactDensity)) *
                g_CompactCellSize.y,
        top - depth * 0.5
    );
    instance.SizeX = g_CompactCellSize.x / float(g_CompactDensity);
    instance.SizeY = g_CompactCellSize.y / float(g_CompactDensity);
    instance.SizeZ = depth;
    instance.PaletteReference = (reference.y & 0x08000000u) != 0
        ? 0xFFFFFFFFu
        : (reference.y >> 15) & 0x0FFFu;
    instance.PackedColor = g_ColorLut[reference.y & 0x7FFFu] |
        0xFF000000u;
    instance.Metadata = occurrence.Metadata & ~0x000F0000u;
    instance.Metadata |= ((reference.x >> 22) & 0x0Fu) << 16;
    if((instance.Metadata & 0x40000000u) != 0) {
        instance.Metadata = (instance.Metadata & ~3u) |
            ((reference.x >> 26) & 3u);
    }
    if((instance.Metadata & 0x00000010u) != 0) {
        if((asset.FlagsAndDensity & 2u) != 0)
            instance.Metadata |= 0x00000020u;
        else
            instance.Metadata &= ~0x00000020u;
    }
    if(g_CompactDensity > 1u) instance.Metadata |= 0x20000000u;
    // All density subvoxels of one displayed source pixel share a stable
    // identity for deterministic geometry diagnostics.
    instance.DebugId = occurrence.DebugBase ^
        (displayedCell * 0x9E3779B9u);
    CompactAsset materialAsset = g_TileAssets[0];
    uint materialCell = canonicalCell;
    if((asset.FlagsAndDensity & 0x20u) != 0) {
        materialAsset = asset;
    } else {
        uint fallbackIndex = CompactFallbackAssetIndex(occurrence);
        CompactAsset fallbackAsset = g_TileAssets[fallbackIndex];
        if(fallbackIndex != 0u &&
            (fallbackAsset.FlagsAndDensity & 0x20u) != 0) {
            materialAsset = fallbackAsset;
            materialCell = CompactFallbackCell(occurrence, canonicalCell);
        }
    }
    instance.PackedMaterial = g_TileMaterials[
        materialAsset.MaterialBase + materialCell
    ];
    float currentBottom = top - depth;
    float adjacentBottom[8];
    float adjacentTop[8];
    uint adjacentValidMask = 0u;
    [loop]
    for(uint adjacencyDirection = 0u;
        adjacencyDirection < 8u;
        adjacencyDirection++) {
        // All eight spans feed the four shared heightmap vertices. Cardinal
        // spans additionally drive face culling and every span can feed AO.
        if(CompactResolveAdjacentSpan(
            occurrenceIndex,
            localX,
            localY,
            subX,
            subY,
            g_CompactDensity,
            adjacencyDirection,
            adjacentBottom[adjacencyDirection],
            adjacentTop[adjacencyDirection]
        )) {
            adjacentValidMask |= 1u << adjacencyDirection;
        }
    }

    )" R"(
    float heightmapBottomTolerance = max(
        abs(g_CompactGeometryScale) * 0.0001,
        0.00001
    );
    [unroll]
    for(uint heightmapCorner = 0u; heightmapCorner < 4u; heightmapCorner++) {
        uint xDirection =
            (heightmapCorner == 1u || heightmapCorner == 2u) ? 2u : 6u;
        uint yDirection = heightmapCorner >= 2u ? 4u : 0u;
        uint diagonalDirection = (heightmapCorner * 2u + 7u) & 7u;
        float cornerTopSum = top;
        float cornerSampleCount = 1.0;
        [unroll]
        for(uint sample = 0u; sample < 3u; sample++) {
            uint direction = sample == 0u
                ? xDirection
                : (sample == 1u ? yDirection : diagonalDirection);
            if((adjacentValidMask & (1u << direction)) != 0u &&
                abs(adjacentBottom[direction] - currentBottom) <=
                    heightmapBottomTolerance) {
                cornerTopSum += adjacentTop[direction];
                cornerSampleCount += 1.0;
            }
        }
        instance.TopCornerOffsets[heightmapCorner] =
            cornerTopSum / cornerSampleCount - top;
    }

    uint faceMask = 0x3Fu;
    [unroll]
	for(uint faceEdge = 0u; faceEdge < 4u; faceEdge++) {
		uint faceDirection = faceEdge * 2u;
		if((adjacentValidMask & (1u << faceDirection)) != 0u &&
			abs(adjacentBottom[faceDirection] - currentBottom) <=
				heightmapBottomTolerance) {
			// A continuous heightmap shares this averaged edge. Both touching
			// side quads are internal even when the source depths differ.
			faceMask &= ~(1u << (faceEdge + 1u));
        }
    }

    uint2 packedAmbientAccess = uint2(0u, 0u);
    if(g_CompactAmbientOcclusionEnabled != 0u) {
        // Reuse the eight resolved spans for every face/corner. Top and bottom
        // only see columns that protrude beyond their planes, so a flat surface
        // remains seam-free. The one-subvoxel vertical radius removes abrupt AO
        // changes when adjacent columns have slightly different heights.
        float ambientEpsilon = max(
            abs(g_CompactGeometryScale) * 0.0001,
            0.00001
        );
        float ambientRadius = max(
            min(abs(instance.SizeX), abs(instance.SizeY)),
            ambientEpsilon
        );
        float ambientInset = min(ambientEpsilon, max(depth, 0.0) * 0.25);
        [unroll]
        for(uint corner = 0u; corner < 4u; corner++) {
            uint xDirection = (corner == 1u || corner == 2u) ? 2u : 6u;
            uint yDirection = corner >= 2u ? 4u : 0u;
            uint diagonalDirection = (corner * 2u + 7u) & 7u;
            float topX = CompactSpanPlaneOcclusion(
                adjacentValidMask, xDirection,
                adjacentBottom[xDirection], adjacentTop[xDirection],
                top, ambientRadius, true
            );
            float topY = CompactSpanPlaneOcclusion(
                adjacentValidMask, yDirection,
                adjacentBottom[yDirection], adjacentTop[yDirection],
                top, ambientRadius, true
            );
            float topDiagonal = CompactSpanPlaneOcclusion(
                adjacentValidMask, diagonalDirection,
                adjacentBottom[diagonalDirection],
                adjacentTop[diagonalDirection], top, ambientRadius, true
            );
            CompactPackAmbientAccess(
                packedAmbientAccess,
                0u, corner,
                CompactAmbientAccessLevel(topX, topY, topDiagonal)
            );

            float bottomX = CompactSpanPlaneOcclusion(
                adjacentValidMask, xDirection,
                adjacentBottom[xDirection], adjacentTop[xDirection],
                currentBottom, ambientRadius, false
            );
            float bottomY = CompactSpanPlaneOcclusion(
                adjacentValidMask, yDirection,
                adjacentBottom[yDirection], adjacentTop[yDirection],
                currentBottom, ambientRadius, false
            );
            float bottomDiagonal = CompactSpanPlaneOcclusion(
                adjacentValidMask, diagonalDirection,
                adjacentBottom[diagonalDirection],
                adjacentTop[diagonalDirection], currentBottom,
                ambientRadius, false
            );
            CompactPackAmbientAccess(
                packedAmbientAccess,
                5u, corner,
                CompactAmbientAccessLevel(bottomX, bottomY, bottomDiagonal)
            );
        }

        [unroll]
        for(uint ambientEdge = 0u; ambientEdge < 4u; ambientEdge++) {
            uint outwardDirection = ambientEdge * 2u;
            [unroll]
            for(uint faceCorner = 0u; faceCorner < 4u; faceCorner++) {
                bool endOfEdge = faceCorner == 1u || faceCorner == 2u;
                bool topCorner = faceCorner >= 2u;
                uint tangentDirection = endOfEdge
                    ? (outwardDirection + 2u) & 7u
                    : (outwardDirection + 6u) & 7u;
                uint diagonalDirection = endOfEdge
                    ? (outwardDirection + 1u) & 7u
                    : (outwardDirection + 7u) & 7u;
                float insideHeight = topCorner
                    ? top - ambientInset
                    : currentBottom + ambientInset;
                float outsideHeight = topCorner
                    ? top + ambientEpsilon
                    : currentBottom - ambientEpsilon;
                float outwardContact = CompactSpanHeightOcclusion(
                    adjacentValidMask, outwardDirection,
                    adjacentBottom[outwardDirection],
                    adjacentTop[outwardDirection], insideHeight,
                    ambientRadius
                );
                float tangentOverhang = CompactSpanHeightOcclusion(
                    adjacentValidMask, tangentDirection,
                    adjacentBottom[tangentDirection],
                    adjacentTop[tangentDirection], outsideHeight,
                    ambientRadius
                );
                float diagonalContact = CompactSpanHeightOcclusion(
                    adjacentValidMask, diagonalDirection,
                    adjacentBottom[diagonalDirection],
                    adjacentTop[diagonalDirection], insideHeight,
                    ambientRadius
                );
                CompactPackAmbientAccess(
                    packedAmbientAccess,
                    ambientEdge + 1u,
                    faceCorner,
                    CompactAmbientAccessLevel(
                        outwardContact,
                        tangentOverhang,
                        diagonalContact
                    )
                );
            }
        }
    }

    // Low bits remain the raster face mask. The tracer uses the compact-only
    // high bits to collapse density subvoxels back into one source-pixel span,
    // preventing a density-4 tile from overflowing a column with 16 duplicates.
    instance.MaterialId = faceMask |
        ((subIndex & 0xFFu) << 8) |
        ((g_CompactDensity & 0x0Fu) << 16);
    // These words are private after compact expansion: no raster or Enhanced
    // shader consumes PaletteReference, and compact color alpha is ignored.
    // Together they transport faces 0..3 and face 5 without growing the
    // public instance ABI or adding bindings to every Enhanced raster pipeline.
    if(g_CompactAmbientOcclusionEnabled != 0u) {
        instance.MaterialId |=
            ((packedAmbientAccess.y & 0xFFu) << 20) |
            0x80000000u;
        instance.PaletteReference = packedAmbientAccess.x;
        instance.PackedColor = (instance.PackedColor & 0x00FFFFFFu) |
            (((packedAmbientAccess.y >> 8u) & 0xFFu) << 24u);
    }
    instance.HingeTransform = float4(
        occurrence.HingePivotY,
        occurrence.HingePivotZ,
        occurrence.HingeSin,
        occurrence.HingeCos
    );

    return instance;
}

[numthreads(64, 1, 1)]
void compactCS(uint3 dispatchId : SV_DispatchThreadID)
{
    uint expandedPerReference =
        g_CompactDensity * g_CompactDensity;
    uint expandedCount =
        g_CompactReferenceCount * expandedPerReference;
    if(dispatchId.x >= expandedCount) return;
    g_CompactBlocksUav[g_CompactOutputBase + dispatchId.x] =
        ExpandCompactVoxel(dispatchId.x);
}

VertexOutput compactVS(
    uint vertexId : SV_VertexID,
    uint instanceId : SV_InstanceID)
{
    return BuildVoxelVertex(vertexId, g_CompactBlocks[instanceId]);
}

VertexOutput mainVS(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    return BuildVoxelVertex(vertexId, g_Instances[instanceId]);
}

VertexOutput enhancedBlockVS(
    uint vertexId : SV_VertexID,
    uint instanceId : SV_InstanceID)
{
    return BuildVoxelVertex(vertexId, g_EnhancedBlocksRaster[instanceId]);
}

float4 directionalShadowBlockVS(
    uint vertexId : SV_VertexID,
    uint instanceId : SV_InstanceID
) : SV_Position
{
    VoxelInstance instance = g_DirectionalShadowBlocks[instanceId];
    if(!BlockFaceVisible(instance, vertexId)) {
        return float4(2.0, 2.0, 1.0, 1.0);
    }
    float3 world = BlockPoint(instance, BlockPointIndex(vertexId));
    float3 shadowPosition = float3(
        dot(world, g_ShadowRight) - g_ShadowMinimumU,
        dot(world, g_ShadowUp) - g_ShadowMinimumV,
        dot(world, g_ShadowForward) - g_ShadowMinimumDepth
    ) * g_ShadowInverseExtent;
    return float4(
        shadowPosition.x * 2.0 - 1.0,
        1.0 - shadowPosition.y * 2.0,
        saturate(shadowPosition.z),
        1.0
    );
}
)" R"(

// Experimental deterministic visible-face stream.  Face records keep the
// source block in bits 0..19 and the canonical face in bits 20..22.  The
// block stream remains authoritative for attributes and Enhanced shading,
// and the procedural fallback.
StructuredBuffer<VoxelInstance> g_FaceBlocksBuild;
StructuredBuffer<uint> g_FaceScratchInput;
RWStructuredBuffer<uint> g_FaceScratchOutputUav;
RWStructuredBuffer<uint> g_FaceRecordsUav;
RWByteAddressBuffer g_FaceIndirectArgsUav;
StructuredBuffer<VoxelInstance> g_FaceBlocksRaster;
StructuredBuffer<uint> g_FaceRecordsRaster;

cbuffer FaceStreamConstants
{
    uint g_FaceElementCount;
    uint g_FaceInputOffset;
    uint g_FaceOutputOffset;
    uint g_FaceAuxOffset;
    uint g_FaceCapacity;
    uint3 g_FacePadding;
};

uint FaceStreamVisibleMask(VoxelInstance block)
{
    uint mask = block.MaterialId & 0x3Fu;
    return mask == 0u ? 0x3Fu : mask;
}

[numthreads(128, 1, 1)]
void faceCountCS(uint3 dispatchId : SV_DispatchThreadID)
{
    if(dispatchId.x >= g_FaceElementCount) return;
    g_FaceScratchOutputUav[g_FaceOutputOffset + dispatchId.x] =
        countbits(FaceStreamVisibleMask(g_FaceBlocksBuild[dispatchId.x]));
}

[numthreads(64, 1, 1)]
void faceScanCS(uint3 dispatchId : SV_DispatchThreadID)
{
    // One GPU thread scans one deterministic 128-element range.  This avoids
    // wave/group-size assumptions that Shader Model 5 cannot express while
    // still processing all ranges in parallel.
    uint rangeIndex = dispatchId.x;
    uint first = rangeIndex * 128u;
    if(first >= g_FaceElementCount) return;
    uint running = 0u;
    [loop]
    for(uint localIndex = 0u; localIndex < 128u; localIndex++) {
        uint index = first + localIndex;
        if(index >= g_FaceElementCount) break;
        uint value = g_FaceScratchInput[g_FaceInputOffset + index];
        g_FaceScratchOutputUav[g_FaceOutputOffset + index] = running;
        running += value;
    }
    g_FaceScratchOutputUav[g_FaceAuxOffset + rangeIndex] = running;
}

[numthreads(128, 1, 1)]
void faceScanAddCS(uint3 dispatchId : SV_DispatchThreadID)
{
    if(dispatchId.x >= g_FaceElementCount) return;
    uint parent = g_FaceScratchInput[
        g_FaceInputOffset + dispatchId.x / 128u
    ];
    g_FaceScratchOutputUav[g_FaceOutputOffset + dispatchId.x] += parent;
}

[numthreads(128, 1, 1)]
void faceScatterCS(uint3 dispatchId : SV_DispatchThreadID)
{
    uint blockIndex = dispatchId.x;
    if(blockIndex >= g_FaceElementCount || blockIndex >= 0x100000u) return;
    uint destination = g_FaceScratchInput[
        g_FaceInputOffset + blockIndex
    ];
    uint mask = FaceStreamVisibleMask(g_FaceBlocksBuild[blockIndex]);
    uint localFace = 0u;
    [unroll]
    for(uint face = 0u; face < 6u; face++) {
        if((mask & (1u << face)) == 0u) continue;
        uint outputIndex = destination + localFace;
        if(outputIndex < g_FaceCapacity) {
            g_FaceRecordsUav[outputIndex] =
                blockIndex | (face << 20u);
        }
        localFace++;
    }
}

[numthreads(1, 1, 1)]
void faceArgsCS(uint3 dispatchId : SV_DispatchThreadID)
{
    uint faceCount = min(
        g_FaceScratchInput[g_FaceInputOffset],
        g_FaceCapacity
    );
    g_FaceIndirectArgsUav.Store(0u, 6u);
    g_FaceIndirectArgsUav.Store(4u, faceCount);
    g_FaceIndirectArgsUav.Store(8u, 0u);
    g_FaceIndirectArgsUav.Store(12u, 0u);
}

VertexOutput faceVS(
    uint vertexId : SV_VertexID,
    uint instanceId : SV_InstanceID)
{
    uint record = g_FaceRecordsRaster[instanceId];
    uint blockIndex = record & 0x000FFFFFu;
    uint faceIndex = min((record >> 20u) & 7u, 5u);
    return BuildVoxelVertex(
        faceIndex * 6u + min(vertexId, 5u),
        g_FaceBlocksRaster[blockIndex]
    );
}

)" R"(

float3 RotateVoxelNormal(float3 normal, float2 hingeSinCos)
{
    return float3(
        normal.x,
        normal.y * hingeSinCos.y - normal.z * hingeSinCos.x,
        normal.y * hingeSinCos.x + normal.z * hingeSinCos.y
    );
}

float3 VoxelFaceLocalNormal(uint faceIndex)
{
    if(faceIndex == 0u) return float3(0.0, 0.0, 1.0);
    if(faceIndex == 1u) return float3(0.0, -1.0, 0.0);
    if(faceIndex == 2u) return float3(1.0, 0.0, 0.0);
    if(faceIndex == 3u) return float3(0.0, 1.0, 0.0);
    if(faceIndex == 4u) return float3(-1.0, 0.0, 0.0);
    return float3(0.0, 0.0, -1.0);
}

uint VoxelAdjacentFace(uint faceIndex, uint edge)
{
    if(faceIndex == 0u || faceIndex == 5u) {
        const uint adjacent[4] = { 4u, 2u, 1u, 3u };
        return adjacent[edge];
    }
    if(faceIndex == 1u) {
        const uint adjacent[4] = { 4u, 2u, 5u, 0u };
        return adjacent[edge];
    }
    if(faceIndex == 2u) {
        const uint adjacent[4] = { 1u, 3u, 5u, 0u };
        return adjacent[edge];
    }
    if(faceIndex == 3u) {
        const uint adjacent[4] = { 2u, 4u, 5u, 0u };
        return adjacent[edge];
    }
    const uint adjacent[4] = { 3u, 1u, 5u, 0u };
    return adjacent[edge];
}

float3 ResolveVoxelNormal(VertexOutput input)
{
    float3 normal = normalize(input.Normal);
    if(g_MicroBevelEnabled == 0u || g_MicroBevelWidth <= 0.0001 ||
        g_MicroBevelStrength <= 0.0001) return normal;
    float width = min(g_MicroBevelWidth, 0.49);
    float4 edgeWeights = float4(
        1.0 - smoothstep(0.0, width, input.FaceUv.x),
        1.0 - smoothstep(0.0, width, 1.0 - input.FaceUv.x),
        1.0 - smoothstep(0.0, width, input.FaceUv.y),
        1.0 - smoothstep(0.0, width, 1.0 - input.FaceUv.y)
    );
    float3 shaped = normal;
    [unroll]
    for(uint edge = 0u; edge < 4u; edge++) {
        uint adjacentFace = VoxelAdjacentFace(input.FaceIndex, edge);
        if((input.FaceMask & (1u << adjacentFace)) == 0u) continue;
        float3 adjacentNormal = RotateVoxelNormal(
            VoxelFaceLocalNormal(adjacentFace),
            input.HingeSinCos
        );
        shaped += adjacentNormal *
            (edgeWeights[edge] * g_MicroBevelStrength);
    }
    return normalize(shaped);
}
)" R"(

float CompactAmbientLevel01(uint packedAccess, uint corner)
{
    return float((packedAccess >> (corner * 2u)) & 3u) / 3.0;
}

float3 VoxelFaceAmbientTangentU(uint faceIndex)
{
    if(faceIndex == 2u) return float3(0.0, 1.0, 0.0);
    if(faceIndex == 3u) return float3(-1.0, 0.0, 0.0);
    if(faceIndex == 4u) return float3(0.0, -1.0, 0.0);
    return float3(1.0, 0.0, 0.0);
}

float3 VoxelFaceAmbientTangentV(uint faceIndex)
{
    return faceIndex == 0u || faceIndex == 5u
        ? float3(0.0, 1.0, 0.0)
        : float3(0.0, 0.0, 1.0);
}

float4 ResolveAmbientGeometry(
    VertexOutput input,
    float3 surfaceNormal)
{
    if(g_GtaoEnabled == 0u || g_GtaoIntensity <= 0.0001) {
        return float4(surfaceNormal, 1.0);
    }

    // Corner order follows FaceUv: (0,0), (1,0), (1,1), (0,1).
    // Keeping all four levels flat across the primitive makes the result
    // independent of the cuboid's fixed triangle diagonal.
    float access00 = CompactAmbientLevel01(input.PackedAmbientAccess, 0u);
    float access10 = CompactAmbientLevel01(input.PackedAmbientAccess, 1u);
    float access11 = CompactAmbientLevel01(input.PackedAmbientAccess, 2u);
    float access01 = CompactAmbientLevel01(input.PackedAmbientAccess, 3u);
    float2 faceUv = saturate(input.FaceUv);
    float bottomAccess = lerp(access00, access10, faceUv.x);
    float topAccess = lerp(access01, access11, faceUv.x);
    float rawAccess = lerp(bottomAccess, topAccess, faceUv.y);
    float accessGradientU = lerp(
        access10 - access00,
        access11 - access01,
        faceUv.y
    );
    float accessGradientV = lerp(
        access01 - access00,
        access11 - access10,
        faceUv.x
    );
    // The four quantized access levels need a wider presentation range than
    // screen-space GTAO: they occupy only the corners immediately touching
    // compact BG geometry. At the recommended 2.0 intensity a fully enclosed
    // corner now reaches 37% access instead of stopping near 55%, while the cap
    // still preserves color and avoids pitch-black seams.
    float contactStrength = min(0.63, 0.36 * g_GtaoIntensity);
    float ambientAccess = 1.0 - contactStrength * (1.0 - rawAccess);

    float3 tangentU = RotateVoxelNormal(
        VoxelFaceAmbientTangentU(input.FaceIndex),
        input.HingeSinCos
    );
    float3 tangentV = RotateVoxelNormal(
        VoxelFaceAmbientTangentV(input.FaceIndex),
        input.HingeSinCos
    );
    float3 accessGradient = contactStrength * (
        accessGradientU * tangentU + accessGradientV * tangentV
    );
    accessGradient -= surfaceNormal * dot(surfaceNormal, accessGradient);
    float3 bentNormal = normalize(surfaceNormal + accessGradient * 1.50);
    return float4(bentNormal, ambientAccess);
}

float4 ResolveAmbientGeometry(VertexOutput input)
{
    return ResolveAmbientGeometry(input, ResolveVoxelNormal(input));
}

float ApplyVoxelSpecularAa(float3 normal, float roughness)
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

uint HashEmissionFlickerSeed(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

float2 EmissionFlickerSeedOffset()
{
    uint first = HashEmissionFlickerSeed(g_EmissionFlickerSeed);
    uint second = HashEmissionFlickerSeed(first ^ 0x9e3779b9u);
    return float2(first & 65535u, second & 65535u) / 65535.0;
}

float AuthoredEmissionFlicker(float3 worldPosition)
{
    if(g_EmissionFlickerEnabled == 0u ||
        g_EmissionFlickerTextureReady == 0u ||
        g_EmissionFlickerStrength <= 0.0001) {
        return 1.0;
    }
    float scale = max(g_EmissionFlickerSpatialScale * 0.50, 32.0);
    float2 uv = worldPosition.xy / scale + EmissionFlickerSeedOffset() +
        g_EmissionFlickerSpatialOffset * 0.37;
    float phaseOffset = g_EmissionFlickerNoise.Sample(
        g_EmissionFlickerSampler,
        uv
    );
    float phase = 6.28318531 * frac(g_EmissionFlickerPhase + phaseOffset);
    float wave = sin(phase) * 0.68 +
        sin(phase * 1.73 + phaseOffset * 3.11) * 0.32;
    return max(0.0, 1.0 + g_EmissionFlickerStrength * wave);
}

float3 EvaluateVoxelLighting(
    VertexOutput input,
    float3 baseColor,
    bool applyLocalAmbientAccess,
    out float3 directionalLight,
    out float3 unoccludedLight,
    out float3 cheapGiLight,
    out float3 environmentReflectionLight)
{
    float authoredReflectivity =
        float(input.PackedMaterial & 255) / 255.0;
    float emission = pow(
        float((input.PackedMaterial >> 8) & 255) / 255.0,
        2.0
    );
    float perceptualRoughness = clamp(
        float((input.PackedMaterial >> 16) & 255) / 255.0,
        0.08,
        1.0
    );
    // The authored reflection channel controls normal-incidence reflectance;
    // roughness remains independent so the two editor tools have predictable
    // and physically meaningful roles.
    float3 f0 = VoxelReflectiveF0(baseColor, authoredReflectivity);
    float3 reflectionFilter = VoxelReflectionFilter(baseColor);
    float diffuseEnergyShare = VoxelDiffuseEnergyShare(
        authoredReflectivity
    );
    float3 normal = ResolveVoxelNormal(input);
    perceptualRoughness = ApplyVoxelSpecularAa(
        normal,
        perceptualRoughness
    );
    float3 viewDirection = normalize(g_CameraPosition - input.WorldPosition);
    float3 lightToSurface = -normalize(g_LightDirection);
    float directionalIntensityAtPoint = g_DirectionalIntensity;
    float diffuse = saturate(dot(normal, lightToSurface));
    float4 ambientGeometry = ResolveAmbientGeometry(input, normal);
    float localAmbientAccess = saturate(ambientGeometry.w);
    float ambientAccess = applyLocalAmbientAccess
        ? localAmbientAccess
        : 1.0;
    float3 ambientNormal = normalize(ambientGeometry.xyz);
    float noV = max(abs(dot(normal, viewDirection)), 0.0001);

    float3 cameraDelta = g_CameraPosition - input.WorldPosition;
    float cameraDistance = length(cameraDelta);
    float3 cameraLightDirection = cameraDelta / max(cameraDistance, 0.0001);
    float cameraAttenuation = pow(saturate(
        1.0 - cameraDistance / max(g_CameraLightRange, 0.0001)
    ), 2.0);

    // Cheap colored transmission. This is deliberately not another ray or a
    // shadow-map sample: light striking the opposite face is allowed to leak
    // through a little, tinted by the voxel as if some of it were absorbed.
    // The silhouette term keeps the illusion localized instead of flattening
    // the regular diffuse lighting over the entire model.
    float directionalBackLight = saturate(dot(-normal, lightToSurface));
    float cameraBackLight = saturate(dot(-normal, cameraLightDirection));
    float transmissionSilhouette = pow(
        1.0 - saturate(abs(dot(normal, viewDirection))),
        2.0
    );
    float transmissionShape = lerp(0.40, 0.85, transmissionSilhouette);
    float3 absorbedLightColor = BoostChroma(baseColor, 1.12);
    float3 transmittedLight = lerp(
        g_DirectionalColor,
        absorbedLightColor,
        0.55
    ) * (directionalIntensityAtPoint * directionalBackLight);
    transmittedLight += lerp(
        g_CameraLightColor,
        absorbedLightColor,
        0.48
    ) * (
        g_CameraLightIntensity *
        cameraAttenuation *
        cameraBackLight
    );
    transmittedLight *=
        transmissionShape *
        g_TransmissionIntensity *
        lerp(1.0, 0.68, authoredReflectivity);

    // Ambient accessibility only attenuates indirect light. Direct lights are
    // evaluated by the GGX BRDF and remain crisp, avoiding dirty/dotted AO.
    float hemisphere = 0.65 + 0.35 * saturate(ambientNormal.z);
    float3 indirectIrradiance =
        g_AmbientColor *
        (g_AmbientIntensity * hemisphere * ambientAccess);
    indirectIrradiance += ProceduralEnvironment(ambientNormal) *
        (EnvironmentDiffuseWeight() * hemisphere * ambientAccess);
    indirectIrradiance += BoostChroma(g_AmbientColor, 1.10) * (
        g_DirectionalIntensity *
        (1.0 - diffuse) *
        0.055 *
        ambientAccess
    );
    float3 diffuseBaseColor = baseColor * diffuseEnergyShare;
    float3 cheapGiIrradiance = g_GiEnabled != 0
        ? g_AmbientColor *
            (g_GiIntensity * 0.12 * hemisphere * ambientAccess)
        : 0.0;
    indirectIrradiance += cheapGiIrradiance;
    cheapGiLight = diffuseBaseColor * cheapGiIrradiance * g_Exposure;
    float3 indirectLight = diffuseBaseColor * indirectIrradiance;
    float3 directionalRadiance = EvaluateDirectLight(
        normal,
        viewDirection,
        lightToSurface,
        g_DirectionalColor * directionalIntensityAtPoint,
        diffuseBaseColor,
        f0,
        reflectionFilter,
        perceptualRoughness
    );
    directionalLight = max(directionalRadiance * g_Exposure, 0.0);
    float3 cameraRadiance = EvaluateDirectLight(
        normal,
        viewDirection,
        cameraLightDirection,
        g_CameraLightColor *
            (g_CameraLightIntensity * cameraAttenuation),
        diffuseBaseColor,
        f0,
        reflectionFilter,
        perceptualRoughness
    );
    float3 transmissionRadiance =
        transmittedLight * sqrt(saturate(baseColor));
    if(g_FresnelEnabled != 0u && g_FresnelStrength > 0.0001) {
        float artisticFresnel = pow(
            1.0 - saturate(dot(normal, viewDirection)),
            clamp(g_FresnelPower, 0.25, 16.0)
        );
        float3 fresnelColor = BoostChroma(
            lerp(baseColor, g_HighlightTint, 0.65),
            g_HighlightSaturation
        );
        indirectLight += fresnelColor *
            (artisticFresnel * g_FresnelStrength * ambientAccess);
    }
    float3 viewFresnel = FresnelSchlick(noV, f0) * reflectionFilter;
    float specularAmbientAccess = ComputeSpecularAmbientAccess(
        noV,
        ambientAccess,
        perceptualRoughness
    );
    float3 reflectionDirection = reflect(-viewDirection, normal);
    float3 environmentReflection = BoostChroma(
        ProceduralEnvironment(reflectionDirection),
        1.08
    );
    float environmentStrength =
        lerp(0.08, 0.48, sqrt(authoredReflectivity)) *
        lerp(1.0, 0.65, perceptualRoughness);
    float3 environmentReflectionContribution = environmentReflection *
        viewFresnel *
        (environmentStrength * specularAmbientAccess);
    environmentReflectionLight =
        environmentReflectionContribution * g_Exposure;
    indirectLight += environmentReflectionContribution;
    float3 emissionRadiance = 0.0;
    if(emission > 0.0001) {
        emissionRadiance = baseColor * emission * g_EmissionIntensity *
            AuthoredEmissionFlicker(input.WorldPosition);
    }
    unoccludedLight = max(
        (cameraRadiance + transmissionRadiance + emissionRadiance) *
            g_Exposure,
        0.0
    );
    return max(indirectLight * g_Exposure, 0.0);
}

)" R"(
float VoxelPresentationFactor(VertexOutput input)
{
    // Apply the artistic side gradient after every physical and fake-lighting
    // contribution. Transmission, reflections, and tone mapping must not wash
    // out the height cue the user authored into the cuboid silhouette.
    return VoxelSideGradient(input.SideHeight);
}

float3 ApplyVoxelAerialPerspective(
    float3 linearColor,
    float3 worldPosition,
    uint metadata)
{
    const bool syntheticBackdrop =
        (metadata & 0x80700000u) == 0x80500000u;
    if(g_AerialPerspectiveEnabled == 0u || syntheticBackdrop ||
        g_AerialPerspectiveStrength <= 0.0001) return linearColor;
    float viewDepth = dot(
        worldPosition - g_CameraPosition,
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
    return lerp(linearColor, aerialRadiance, aerialWeight);
}

float4 mainPS(VertexOutput input) : SV_Target
{
	if(!SourceVisibilityAllows(
		input.Metadata, input.Position.xy, g_RenderTargetSize
	)) discard;
    float3 directionalLight = 0.0;
    float3 unoccludedLight = 0.0;
    float3 cheapGiLight = 0.0;
    float3 environmentReflectionLight = 0.0;
    float3 indirectLight = EvaluateVoxelLighting(
        input,
        SrgbToLinear(input.Color.rgb),
        true,
        directionalLight,
        unoccludedLight,
        cheapGiLight,
        environmentReflectionLight
    );
    float3 linearColor =
        indirectLight + directionalLight + unoccludedLight;
    linearColor = ApplyVoxelAerialPerspective(
        linearColor,
        input.WorldPosition,
        input.Metadata
    );
    float3 presentedColor = LinearToSrgb(
        ToneMapAndGrade(linearColor)
    );
    presentedColor *= VoxelPresentationFactor(input);
    return float4(presentedColor, 1.0);
}

struct EnhancedLightingOutput
{
    float4 Indirect : SV_Target0;
    float4 Direct : SV_Target1;
    float4 Unoccluded : SV_Target2;
};

EnhancedLightingOutput enhancedLinearPS(VertexOutput input)
{
	if(!SourceVisibilityAllows(
		input.Metadata, input.Position.xy, g_RenderTargetSize
	)) discard;
    float3 directionalLight = 0.0;
    float3 unoccludedLight = 0.0;
    float3 rasterGi = 0.0;
    float3 environmentReflection = 0.0;
    float3 linearBaseColor = SrgbToLinear(input.Color.rgb);
    float3 indirectLight = EvaluateVoxelLighting(
        input,
        linearBaseColor,
        false,
        directionalLight,
        unoccludedLight,
        rasterGi,
        environmentReflection
    );
    float factor = VoxelPresentationFactor(input);
    bool replaceCheapGi = g_EffectiveDiffuseBounce != 0u;
    bool replaceEnvironmentReflection =
        g_EffectiveReflectionBounce != 0u &&
        (input.PackedMaterial & 255u) != 0u;
    float3 replacedIndirect =
        (replaceCheapGi ? rasterGi : 0.0) +
        (replaceEnvironmentReflection ? environmentReflection : 0.0);
    EnhancedLightingOutput output;
    output.Indirect = float4(
        max(indirectLight - replacedIndirect, 0.0) *
            factor,
        1.0
    );
    output.Direct = float4(
        directionalLight * factor,
        1.0
    );
    output.Unoccluded = float4(
        unoccludedLight * factor,
        1.0
    );
    return output;
}

uint HashEnhancedSurface(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

struct EnhancedGBufferOutput
{
    float4 PositionDepth : SV_Target0;
    float4 NormalRoughness : SV_Target1;
    uint SurfaceData : SV_Target2;
    float2 PresentationData : SV_Target3;
};

EnhancedGBufferOutput enhancedGBufferPS(VertexOutput input)
{
	if(!SourceVisibilityAllows(
		input.Metadata, input.Position.xy, g_VisibilityTraceSize
	)) discard;
    float3 normal = ResolveVoxelNormal(input);
    float roughness = clamp(
        float((input.PackedMaterial >> 16) & 255u) / 255.0,
        0.08,
        1.0
    );
    roughness = ApplyVoxelSpecularAa(normal, roughness);
    float viewZ = dot(
        input.WorldPosition - g_CameraPosition,
        g_CameraForward
    );
    uint surfaceId = (HashEnhancedSurface(input.DebugId) & 0x7ffffffeu) | 1u;
    if((input.Metadata & 0x40000000u) != 0u) {
        surfaceId |= 0x80000000u;
    }
    const bool syntheticBackdrop =
        (input.Metadata & 0x80700000u) == 0x80500000u;
    EnhancedGBufferOutput output;
    output.PositionDepth = float4(input.WorldPosition, viewZ);
    output.NormalRoughness = float4(normal, roughness);
    output.SurfaceData = syntheticBackdrop
        ? 0u
        : surfaceId;
    output.PresentationData = float2(
        VoxelPresentationFactor(input),
        ResolveAmbientGeometry(input, normal).w
    );
    return output;
}
)";
