const char FxaaShader[] = R"(
Texture2D<float4> g_FxaaSource;
SamplerState g_FxaaSampler;
cbuffer FxaaConstants
{
    uint g_InternalResolutionScale;
    uint g_DownsampleFilter;
    uint g_FxaaEnabled;
    uint g_FxaaPadding;
};

struct FxaaVertexOutput
{
    float4 Position : SV_Position;
};

FxaaVertexOutput fxaaVS(uint vertexId : SV_VertexID)
{
    float2 position = vertexId == 0u
        ? float2(-1.0, -1.0)
        : (vertexId == 1u
            ? float2(-1.0, 3.0)
            : float2(3.0, -1.0));
    FxaaVertexOutput output;
    output.Position = float4(position, 0.0, 1.0);
    return output;
}

float FxaaLuma(float3 color)
{
    return dot(color, float3(0.299, 0.587, 0.114));
}

float4 SamplePostprocessed(float2 sourcePixel, uint width, uint height)
{
    float2 inverseSize = rcp(float2(max(width, 1u), max(height, 1u)));
    float2 uv = (sourcePixel + 0.5) * inverseSize;
    float4 centerSample = g_FxaaSource.SampleLevel(
        g_FxaaSampler, uv, 0.0
    );
    if(g_FxaaEnabled == 0u) return centerSample;
    float3 northWest = g_FxaaSource.SampleLevel(
        g_FxaaSampler, uv + float2(-1.0, -1.0) * inverseSize, 0.0
    ).rgb;
    float3 northEast = g_FxaaSource.SampleLevel(
        g_FxaaSampler, uv + float2(1.0, -1.0) * inverseSize, 0.0
    ).rgb;
    float3 southWest = g_FxaaSource.SampleLevel(
        g_FxaaSampler, uv + float2(-1.0, 1.0) * inverseSize, 0.0
    ).rgb;
    float3 southEast = g_FxaaSource.SampleLevel(
        g_FxaaSampler, uv + float2(1.0, 1.0) * inverseSize, 0.0
    ).rgb;
    float lumaCenter = FxaaLuma(centerSample.rgb);
    float lumaNorthWest = FxaaLuma(northWest);
    float lumaNorthEast = FxaaLuma(northEast);
    float lumaSouthWest = FxaaLuma(southWest);
    float lumaSouthEast = FxaaLuma(southEast);
    float lumaMinimum = min(
        lumaCenter,
        min(min(lumaNorthWest, lumaNorthEast),
            min(lumaSouthWest, lumaSouthEast))
    );
    float lumaMaximum = max(
        lumaCenter,
        max(max(lumaNorthWest, lumaNorthEast),
            max(lumaSouthWest, lumaSouthEast))
    );
    if(lumaMaximum - lumaMinimum < max(0.0312, lumaMaximum * 0.125)) {
        return centerSample;
    }
    float2 direction = float2(
        -((lumaNorthWest + lumaNorthEast) -
            (lumaSouthWest + lumaSouthEast)),
        (lumaNorthWest + lumaSouthWest) -
            (lumaNorthEast + lumaSouthEast)
    );
    float directionReduce = max(
        (lumaNorthWest + lumaNorthEast +
            lumaSouthWest + lumaSouthEast) * 0.03125,
        0.0078125
    );
    float reciprocalMinimum = rcp(
        min(abs(direction.x), abs(direction.y)) + directionReduce
    );
    direction = clamp(
        direction * reciprocalMinimum,
        float2(-8.0, -8.0),
        float2(8.0, 8.0)
    ) * inverseSize;
    float3 colorA = 0.5 * (
        g_FxaaSource.SampleLevel(
            g_FxaaSampler, uv + direction * (-1.0 / 6.0), 0.0
        ).rgb +
        g_FxaaSource.SampleLevel(
            g_FxaaSampler, uv + direction * (1.0 / 6.0), 0.0
        ).rgb
    );
    float3 colorB = colorA * 0.5 + 0.25 * (
        g_FxaaSource.SampleLevel(
            g_FxaaSampler, uv + direction * -0.5, 0.0
        ).rgb +
        g_FxaaSource.SampleLevel(
            g_FxaaSampler, uv + direction * 0.5, 0.0
        ).rgb
    );
    float lumaB = FxaaLuma(colorB);
    float3 result = lumaB < lumaMinimum || lumaB > lumaMaximum
        ? colorA
        : colorB;
    return float4(result, centerSample.a);
}

float4 fxaaPS(FxaaVertexOutput input) : SV_Target
{
    uint width = 0u;
    uint height = 0u;
    g_FxaaSource.GetDimensions(width, height);
    uint scale = clamp(g_InternalResolutionScale, 1u, 4u);
    uint2 outputPixel = uint2(input.Position.xy);
    uint2 sourceBase = outputPixel * scale;
    if(g_DownsampleFilter != 0u || scale == 1u) {
        uint2 sourcePixel = min(
            sourceBase + uint2(scale / 2u, scale / 2u),
            uint2(max(width, 1u) - 1u, max(height, 1u) - 1u)
        );
        return SamplePostprocessed(float2(sourcePixel), width, height);
    }
    float4 sum = 0.0;
    [unroll]
    for(uint y = 0u; y < 4u; y++) {
        [unroll]
        for(uint x = 0u; x < 4u; x++) {
            if(x < scale && y < scale) {
                uint2 sourcePixel = min(
                    sourceBase + uint2(x, y),
                    uint2(max(width, 1u) - 1u, max(height, 1u) - 1u)
                );
                sum += SamplePostprocessed(
                    float2(sourcePixel), width, height
                );
            }
        }
    }
    return sum / float(scale * scale);
}
)";
