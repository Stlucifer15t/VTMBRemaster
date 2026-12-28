// Environment-map sampling helpers for the shaders that declare the global
// `envmap`, `envmap_mask` and `texture_sampler` textures. They use those
// globals directly rather than taking Texture2D/SamplerState parameters:
// glslang compiles texture parameters as separate SPIR-V function parameters,
// and SPIRV-Cross turns each into its own combined sampler uniform (named
// "param..."), which GLES counts against the 16-sampler fragment limit and
// which has no texture unit of its own (docs/ANDROID_GLES.md §5, §15).

// The cube map's encoded colour seen along the eye vector reflected about
// `normal` (both world space; `normal` need not be unit length).
float3 envmap_reflection(float3 normal, float3 to_eye) {
    const float3 n = normalize(normal);
    const float3 r = 2.0 * dot(n, to_eye) * n - to_eye;
    return envmap.Sample(texture_sampler, r).rgb;
}

// Adds the environment map to encoded colour: the eye vector reflected about
// `normal` (both world space) samples the cube map; the mask comes from
// `mask_mode` (0 none, 1 mask texture colour, 2 1 - base alpha, 3 mask
// texture alpha). `tone`: $envmaptint rgb and contrast; `saturation`.
float3 add_envmap(float3 encoded, float3 normal, float3 to_eye, float2 uv, float base_alpha, uint mask_mode,
                  float4 tone, float saturation) {
    const float3 env = envmap_reflection(normal, to_eye);
    float3 mask = float3(1, 1, 1);
    if (mask_mode == 1) {
        mask = envmap_mask.Sample(texture_sampler, uv).rgb;
    } else if (mask_mode == 2) {
        mask = (1.0 - base_alpha).xxx;
    } else if (mask_mode == 3) {
        mask = envmap_mask.Sample(texture_sampler, uv).aaa;
    }
    return saturate(encoded + envmap_term(env, tone, saturation) * mask);
}

