// Copies the finished offscreen frame onto the default framebuffer. The
// offscreen frame is stored with Vulkan's orientation (row 0 = the scene's
// top), while the panel's default framebuffer has GL's (row 0 = bottom), so
// the texture coordinate flips vertically here.

struct VSOutput {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv : TEXCOORD0;
};

VSOutput vs_main(uint id : SV_VertexID) {
    const float2 p = float2((id << 1) & 2, id & 2); // (0, 0), (2, 0), (0, 2).
    VSOutput output;
    output.position = float4(p * 2.0 - 1.0, 0.0, 1.0);
    output.uv = float2(p.x, 1.0 - p.y);
    return output;
}

[[vk::binding(0, 0)]] SamplerState frame_sampler;
[[vk::binding(1, 0)]] Texture2D frame;

float4 ps_main(VSOutput input) : SV_Target {
    return frame.SampleLevel(frame_sampler, input.uv, 0);
}
