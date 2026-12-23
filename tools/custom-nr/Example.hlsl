// Copy to Look.hlsl beside CustomNR.exe and save edits there for live reload.
static const float ExposureEV = 0.0;
static const float Contrast = 1.06;
static const float Saturation = 1.08;
static const float Sharpen = 0.18;
static const float Strength = 1.0;
static const float Split = 0.0; // 0.5 = unmodified left half, processed right half

Texture2D<float4> Color : register(t0);
Texture2D<float> Depth : register(t1);
Texture2D<float2> Motion : register(t2);
RWTexture2D<float4> Output : register(u0);
SamplerState LinearClamp : register(s0);
cbuffer Controls : register(b0) {
    uint2 RenderSize;
    uint2 OutputSize;
    float Intensity; // VanaCore NR intensity and mix if enabled, otherwise 1
    float2 Jitter;
    uint Reset;
};

float4 scene(float2 position) {
    uint w, h;
    Color.GetDimensions(w, h);
    return Color.SampleLevel(LinearClamp, clamp(position, 0.5, RenderSize - 0.5) / float2(w, h), 0);
}

float3 grade(float3 rgb) {
    rgb *= exp2(ExposureEV);
    rgb = (rgb - 0.5) * Contrast + 0.5;
    float y = dot(rgb, float3(0.2126, 0.7152, 0.0722));
    return lerp(y.xxx, rgb, Saturation);
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= OutputSize)) return;
    float2 uv = (id.xy + 0.5) / OutputSize;
    // The game shifted the scene by Jitter render pixels for this frame.
    float2 p = uv * RenderSize + Jitter;
    float4 src = scene(p);
    float3 blur = (scene(p + float2(1, 0)).rgb + scene(p - float2(1, 0)).rgb +
                   scene(p + float2(0, 1)).rgb + scene(p - float2(0, 1)).rgb) * 0.25;
    float3 result = grade(src.rgb + Sharpen * (src.rgb - blur));
    float amount = uv.x < Split ? 0.0 : Strength * Intensity;
    Output[id.xy] = float4(lerp(src.rgb, result, amount), src.a);
}
