// Shared Forward ABI. Keep resource bindings and ordinary-data layout stable;
// tests compare Slang reflection with the C++ upload structures.

#include "specular-environment.slang"

#ifndef MERLIN_FORWARD_OPAQUE_CAPTURE
#define MERLIN_FORWARD_OPAQUE_CAPTURE false
#endif

static const uint kDisplayColorFlag = 1u;
static const uint kBaseColorTextureFlag = 2u;
static const uint kDirectionalLightFlag = 4u;
static const uint kNormalTextureFlag = 8u;
static const uint kForwardSpecularFlag = 16u;
static const uint kMetallicTextureFlag = 32u;
static const uint kRoughnessTextureFlag = 64u;
static const uint kEmissiveTextureFlag = 128u;
static const uint kOpacityTextureFlag = 256u;
static const uint kMaskedAlphaFlag = 0x10000000u;
static const uint kGeometryColorFlag = 0x20000000u;
static const uint kSamplerIndexShift = 9u;
static const uint kSamplerIndexMask = 0xffffu;

struct DrawConstants
{
    float4x4 model_view_projection;
    float4 normal_matrix_column0;
    float4 normal_matrix_column1;
    float4 normal_matrix_column2;
    uint feature_mask;
    uint prim_id;
    uint instance_id;
    uint texture_index;
#ifdef MERLIN_SEPARATE_SAMPLER_INDEX
    uint sampler_index;
    uint padding[3];
#endif
};

struct ForwardAreaLight
{
    float4 half_width;
    float4 half_height;
    float4 emission_normal;
};

struct MaterialConstants
{
    float4 base_color;
    float4 light_direction_intensity;
    float4 light_color_alpha_cutoff;
    float4 diffuse_environment[9];
    // Exposure, tone mapping, inverse exposure, Metal opaque scene available.
    float4 output_transform;
    // x: +/-1 derivative geometric-normal orientation, y: surface debug view,
    // z: flat normals, w: use display color (1) or hidden wire fill (2).
    float4 surface_policy;
    // x: normal-map xy scale, y: green-channel sign (+1 +Y up, -1 flipped),
    // zw: reserved.
    float4 normal_map;
    // x/y: normal texture and sampler indices in the bindless or argument
    // tables of paths that bind them by index; zw: reserved.
    uint4 normal_map_resource;
    // SH weight, primary weight, additional count, positional light bit mask.
    float4 light_policy;
    float4 additional_light_directions[7];
    float4 additional_light_colors[7];
    float4x4 world_to_environment;
    float4 surface_factors; // metallic, perceptual roughness, reserved, reciprocal IOR
    uint4 scalar_texture_resources; // metallic texture/sampler, roughness texture/sampler
    float4 clip_to_view_direction[3];
    float4 specular_environment_scale; // RGB dome radiance scale, w enables specular IBL
    float4 emissive_radiance; // scene-linear RGB, w is 1 for texture modulation
    uint4 emissive_opacity_texture_resources; // emissive texture/sampler, opacity texture/sampler
    float4 specular_factors; // RGB tint times weight, w dielectric F0
    float4 transmission_factors; // scene-linear RGB tint, w transmission weight
    float4x4 clip_to_world;
    float4 spot_light_cones[8]; // axis toward the source, outer radians (-1 for point)
    float4 spot_light_inner_angles[2]; // inner radians, packed four per vector
    float4x4 world_to_shadow;
    float4 shadow_parameters; // one-based light slot, texel size in world/depth units
    ForwardAreaLight area_lights[8];
};

static const float kSurfaceDebugGeometricNormal = 1.0f;
static const float kSurfaceDebugShadingNormalBase = 2.0f;
static const float kSurfaceDebugShadingNormal = 3.0f;
static const float kSurfaceDebugFrontFacing = 4.0f;
static const float kSurfaceDebugTangent = 5.0f;
static const float kSurfaceDebugBitangent = 6.0f;

#ifndef MERLIN_EXPLICIT_DRAW_CONSTANTS
[[vk::push_constant]]
ConstantBuffer<DrawConstants> draw_constants;
#endif

// draw_constants.texture_index and the encoded sampler index are only
// populated when this is set, so resource reads must stay behind it.
#ifndef MERLIN_EXPLICIT_DRAW_CONSTANTS
[ForceInline]
bool HasBaseColorTexture()
{
    return (draw_constants.feature_mask & kBaseColorTextureFlag) != 0u;
}
#endif

[ForceInline]
bool HasBaseColorTexture(DrawConstants draw)
{
    return (draw.feature_mask & kBaseColorTextureFlag) != 0u;
}

// Set only when the material has a normal texture and the geometry has
// texture coordinate set 0; normal-texture reads must stay behind it.
[ForceInline]
bool HasNormalTexture(DrawConstants draw)
{
    return (draw.feature_mask & kNormalTextureFlag) != 0u;
}

#ifndef MERLIN_EXPLICIT_DRAW_CONSTANTS
[ForceInline]
bool HasNormalTexture()
{
    return HasNormalTexture(draw_constants);
}
#endif

struct ForwardVertexInput
{
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] float4 display_color : COLOR0;
    [[vk::location(3)]] float2 texcoord : TEXCOORD0;
    // xyz tangent, w handedness; zero when the vertex has no frame.
    [[vk::location(4)]] float4 tangent : TANGENT;
};

struct ForwardVertexOutput
{
    float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
    [[vk::location(1)]] float3 shading_normal : TEXCOORD0;
    [[vk::location(2)]] float2 texture_coordinate : TEXCOORD1;
    // Object-space position; its screen derivatives give Ng without a world
    // matrix in the draw constants.
    [[vk::location(3)]] float3 object_position : TEXCOORD2;
    // World tangent and handedness; zero when the vertex has no frame.
    [[vk::location(4)]] float4 tangent : TEXCOORD3;
    [[vk::location(5)]] float4 display_color : COLOR1;
    [[vk::location(6)]] float3 clip_xyw : TEXCOORD5;
};

struct ForwardFragmentOutput
{
    [[vk::location(0)]] float4 color : SV_Target0;
    [[vk::location(1)]] uint prim_id : SV_Target1;
    [[vk::location(2)]] uint instance_id : SV_Target2;
};

// Sign of det(M); the inverse-transpose normal matrix shares it.
[ForceInline]
float ForwardTransformHandedness(DrawConstants draw)
{
    return dot(draw.normal_matrix_column0.xyz,
               cross(draw.normal_matrix_column1.xyz,
                   draw.normal_matrix_column2.xyz)) < 0.0f
        ? -1.0f
        : 1.0f;
}

// Surface directions transform with M rather than its inverse-transpose N.
// cof(N) = det(N) * M, and det(N) has the sign of det(M), so the cofactor
// times that sign maps a direction by M up to a positive scale.
[ForceInline]
float3 TransformForwardDirection(float3 direction, DrawConstants draw)
{
    float3 column0 = draw.normal_matrix_column0.xyz;
    float3 column1 = draw.normal_matrix_column1.xyz;
    float3 column2 = draw.normal_matrix_column2.xyz;
    return (cross(column1, column2) * direction.x +
               cross(column2, column0) * direction.y +
               cross(column0, column1) * direction.z) *
        ForwardTransformHandedness(draw);
}

// A mirrored transform reverses the bitangent sense of cross(N, T), so the
// handedness carries det(M) to keep the authored frame.
[ForceInline]
float4 TransformForwardTangent(float4 tangent, DrawConstants draw)
{
    return float4(TransformForwardDirection(tangent.xyz, draw),
        tangent.w * ForwardTransformHandedness(draw));
}

[ForceInline]
ForwardVertexOutput EvaluateForwardVertex(
    ForwardVertexInput input,
    MaterialConstants material,
    DrawConstants draw)
{
    ForwardVertexOutput output;
    output.position = mul(
        draw.model_view_projection,
        float4(input.position, 1.0f));
    output.clip_xyw = output.position.xyw;
    output.color = material.base_color;
    output.display_color = input.display_color;
    if ((draw.feature_mask & kDisplayColorFlag) != 0u)
    {
        output.color *= input.display_color;
    }
    output.shading_normal =
        draw.normal_matrix_column0.xyz * input.normal.x +
        draw.normal_matrix_column1.xyz * input.normal.y +
        draw.normal_matrix_column2.xyz * input.normal.z;
    output.texture_coordinate = input.texcoord;
    output.object_position = input.position;
    output.tangent = TransformForwardTangent(input.tangent, draw);
    return output;
}

#ifndef MERLIN_EXPLICIT_DRAW_CONSTANTS
[ForceInline]
ForwardVertexOutput EvaluateForwardVertex(
    ForwardVertexInput input,
    MaterialConstants material)
{
    return EvaluateForwardVertex(input, material, draw_constants);
}
#endif

// Shared surface context of the surface geometry contract. Ng and Ns_base are
// already flipped toward the visible side on double-sided back faces; Ns is
// the lighting normal after the hemisphere rule. The tangent frame is
// orthonormal to Ns_base with B = cross(Ns_base, T.xyz) * T.w; on back faces
// T and its handedness are negated with Ns_base, so a normal map yields the
// negated front-side normal. tangent and bitangent are zero without a frame.
struct SurfaceGeometry
{
    float3 geometric_normal;
    float3 shading_normal_base;
    float3 shading_normal;
    float4 tangent;
    float3 bitangent;
    float2 texture_coordinate;
    float3 world_position;
    bool front_facing;
    bool has_tangent_frame;
};

[ForceInline]
float3 SafeNormalize(float3 value, float3 fallback)
{
    float length_squared = dot(value, value);
    return length_squared > 1.0e-30f && length_squared < 1.0e30f
        ? value * rsqrt(length_squared)
        : fallback;
}

// Must run in uniform control flow: Ng uses screen-space derivatives.
[ForceInline]
SurfaceGeometry BuildSurfaceGeometry(
    ForwardVertexOutput input,
    bool front_facing,
    MaterialConstants material,
    DrawConstants draw)
{
    float3 column0 = draw.normal_matrix_column0.xyz;
    float3 column1 = draw.normal_matrix_column1.xyz;
    float3 column2 = draw.normal_matrix_column2.xyz;
    // cross(ddx(p), ddy(p)) is the oriented triangle normal over its signed
    // framebuffer area. The inverse-transpose maps it to world space up to
    // det(M), and the per-frame sign fixes the camera winding/NDC direction,
    // which orients Ng toward the visible side for front and back faces.
    float3 object_derivative_normal = cross(
        ddx(input.object_position), ddy(input.object_position));
    float3 world_derivative_normal = column0 * object_derivative_normal.x +
        column1 * object_derivative_normal.y +
        column2 * object_derivative_normal.z;
    float handedness = dot(column0, cross(column1, column2)) < 0.0f
        ? -1.0f
        : 1.0f;
    float3 interpolated = input.shading_normal;
    SurfaceGeometry surface;
    surface.front_facing = front_facing;
    surface.texture_coordinate = input.texture_coordinate;
    surface.world_position = float3(0.0f);
    if (material.light_policy.w != 0.0f || material.shadow_parameters.x != 0.0f)
    {
        float4 clip = float4(input.clip_xyw.xy, input.position.z * input.clip_xyw.z,
            input.clip_xyw.z);
        float4 world = mul(material.clip_to_world, clip);
        surface.world_position = world.xyz / world.w;
    }
    // Back faces of double-sided surfaces flip Ns_base before any later
    // perturbation; single-sided back faces are culled.
    float facing = front_facing ? 1.0f : -1.0f;
    float3 fallback = SafeNormalize(interpolated * facing,
        float3(0.0f, 0.0f, 1.0f));
    surface.geometric_normal = SafeNormalize(
        world_derivative_normal *
            (material.surface_policy.x * handedness),
        fallback);
    surface.shading_normal_base = SafeNormalize(
        interpolated * facing, surface.geometric_normal);
    if (material.surface_policy.z != 0.0f)
        surface.shading_normal_base = surface.geometric_normal;
    surface.shading_normal = surface.shading_normal_base;

    // Tangent priority: the interpolated vertex tangent (authored or
    // generated), then the screen-space derivative frame of position and
    // texture coordinate, else no frame. A vertex frame is used only when
    // every corner of the triangle carries the same handedness, which keeps
    // the interpolated |w| at 1; a corner without a frame or of opposite
    // handedness selects the derivative frame for the triangle. Derivatives
    // are taken here, in uniform control flow, whether or not a normal map is
    // bound.
    float2 uv_dx = ddx(input.texture_coordinate);
    float2 uv_dy = ddy(input.texture_coordinate);
    float uv_area = uv_dx.x * uv_dy.y - uv_dy.x * uv_dx.y;
    float uv_sign = uv_area < 0.0f ? -1.0f : 1.0f;
    float3 position_dx = ddx(input.object_position);
    float3 position_dy = ddy(input.object_position);
    float3 derivative_tangent = TransformForwardDirection(
        (position_dx * uv_dy.y - position_dy * uv_dx.y) * uv_sign, draw);
    float3 derivative_bitangent = TransformForwardDirection(
        (position_dy * uv_dx.x - position_dx * uv_dy.x) * uv_sign, draw);
    // Handedness is defined on the front side and negated below with Ns_base.
    float3 front_normal = surface.shading_normal_base * facing;
    float3 tangent = float3(0.0f, 0.0f, 0.0f);
    float tangent_handedness = 0.0f;
    if (abs(input.tangent.w) > 0.999f)
    {
        tangent = input.tangent.xyz;
        tangent_handedness = input.tangent.w < 0.0f ? -1.0f : 1.0f;
    }
    else if (abs(uv_area) > 1.0e-20f)
    {
        tangent = derivative_tangent;
        tangent_handedness = dot(cross(front_normal, derivative_tangent),
                         derivative_bitangent) < 0.0f
            ? -1.0f
            : 1.0f;
    }
    // Gram-Schmidt against Ns_base; a tangent parallel to it has no frame.
    float3 orthogonal = tangent - front_normal * dot(front_normal, tangent);
    float orthogonal_squared = dot(orthogonal, orthogonal);
    surface.has_tangent_frame = tangent_handedness != 0.0f &&
        orthogonal_squared > 1.0e-12f * max(dot(tangent, tangent), 1.0e-30f) &&
        orthogonal_squared < 1.0e30f;
    surface.tangent = float4(0.0f, 0.0f, 0.0f, 0.0f);
    surface.bitangent = float3(0.0f, 0.0f, 0.0f);
    if (surface.has_tangent_frame)
    {
        float3 unit_tangent = orthogonal * rsqrt(orthogonal_squared) * facing;
        float frame_sign = tangent_handedness * facing;
        surface.tangent = float4(unit_tangent, frame_sign);
        surface.bitangent =
            cross(surface.shading_normal_base, unit_tangent) * frame_sign;
    }
    return surface;
}

// Linear, non-color decode of a tangent-space normal texel: n = 2t - 1, the
// green channel signed by the material convention, xy scaled.
[ForceInline]
float3 DecodeForwardNormalTexel(float4 texel, MaterialConstants material)
{
    float3 normal = texel.xyz * 2.0f - 1.0f;
    normal.y *= material.normal_map.y;
    normal.xy *= material.normal_map.x;
    return SafeNormalize(normal, float3(0.0f, 0.0f, 1.0f));
}

// Applies a tangent-space normal through the surface frame. Without a frame
// normal mapping is disabled and Ns_base is kept.
[ForceInline]
float3 ApplyTangentSpaceNormal(SurfaceGeometry surface, float3 normal)
{
    if (!surface.has_tangent_frame)
        return surface.shading_normal_base;
    return SafeNormalize(normal.x * surface.tangent.xyz +
            normal.y * surface.bitangent +
            normal.z * surface.shading_normal_base,
        surface.shading_normal_base);
}

// Facing and hemisphere rules for any candidate shading normal, including a
// world-space normal returned by a material: a normal pointing behind Ng is
// bent back to the Ng hemisphere instead of lighting the surface from behind.
[ForceInline]
float3 ResolveShadingNormal(SurfaceGeometry surface, float3 candidate)
{
    float3 normal = SafeNormalize(candidate, surface.shading_normal_base);
    float alignment = dot(normal, surface.geometric_normal);
    if (alignment < 0.0f)
    {
        normal = SafeNormalize(
            normal - (alignment - 1.0e-3f) * surface.geometric_normal,
            surface.geometric_normal);
    }
    return normal;
}

[ForceInline]
SurfaceGeometry BuildForwardSurface(
    ForwardVertexOutput input,
    bool front_facing,
    MaterialConstants material,
    DrawConstants draw)
{
    SurfaceGeometry surface =
        BuildSurfaceGeometry(input, front_facing, material, draw);
    surface.shading_normal =
        ResolveShadingNormal(surface, surface.shading_normal_base);
    return surface;
}

// The base surface plus the material's tangent-space normal map, after the
// facing and hemisphere rules.
[ForceInline]
SurfaceGeometry BuildForwardSurface(
    ForwardVertexOutput input,
    bool front_facing,
    MaterialConstants material,
    float4 normal_sample,
    DrawConstants draw)
{
    SurfaceGeometry surface =
        BuildSurfaceGeometry(input, front_facing, material, draw);
    float3 candidate = surface.shading_normal_base;
    if (HasNormalTexture(draw))
    {
        candidate = ApplyTangentSpaceNormal(
            surface, DecodeForwardNormalTexel(normal_sample, material));
    }
    surface.shading_normal = ResolveShadingNormal(surface, candidate);
    return surface;
}

[ForceInline]
float3 EvaluateSurfaceDebugView(SurfaceGeometry surface, float view)
{
    if (view == kSurfaceDebugGeometricNormal)
        return surface.geometric_normal * 0.5f + 0.5f;
    if (view == kSurfaceDebugShadingNormalBase)
        return surface.shading_normal_base * 0.5f + 0.5f;
    if (view == kSurfaceDebugShadingNormal)
        return surface.shading_normal * 0.5f + 0.5f;
    if (view == kSurfaceDebugTangent)
        return surface.tangent.xyz * 0.5f + 0.5f;
    if (view == kSurfaceDebugBitangent)
        return surface.bitangent * 0.5f + 0.5f;
    return surface.front_facing ? float3(1.0f, 1.0f, 1.0f)
                                : float3(0.0f, 0.0f, 0.0f);
}

[ForceInline]
float ForwardSchlickWeight(float cosine)
{
    float edge = 1.0f - cosine;
    float squared = edge * edge;
    return squared * squared * edge;
}

// Isotropic GGX with correlated Smith visibility and Schlick Fresnel.
[ForceInline]
float3 ForwardSpecular(float3 normal, float3 view, float3 light,
    float3 f0, float3 f90, float alpha_squared)
{
    float n_dot_l = saturate(dot(normal, light));
    float n_dot_v = saturate(dot(normal, view));
    if (n_dot_l == 0.0f || n_dot_v == 0.0f)
        return float3(0.0f);
    float3 half_vector = SafeNormalize(view + light, normal);
    float n_dot_h = saturate(dot(normal, half_vector));
    float v_dot_h = saturate(dot(view, half_vector));
    float denom = (1.0f - n_dot_h * n_dot_h) +
        n_dot_h * n_dot_h * alpha_squared;
    float distribution = alpha_squared / (3.141592654f * denom * denom);
    float visibility = 0.5f /
        (n_dot_l * sqrt(n_dot_v * n_dot_v * (1.0f - alpha_squared) + alpha_squared) +
         n_dot_v * sqrt(n_dot_l * n_dot_l * (1.0f - alpha_squared) + alpha_squared));
    float3 specular = lerp(f0, f90, ForwardSchlickWeight(v_dot_h));
    return specular * (distribution * visibility * n_dot_l);
}

struct ForwardSpecularSurface
{
    float3 view;
    float3 f0;
    float3 f90;
    float metallic;
    float roughness;
};

[ForceInline]
void AccumulateForwardAreaLight(ForwardAreaLight area, float3 center,
    float3 world_position, float3 normal, float3 color, ForwardSpecularSurface glossy,
    bool has_specular, float alpha_squared, inout float3 light_scale, inout float3 specular)
{
    float3 to_center = center - world_position;
    if ((area.half_width.w == 0.0f && area.half_height.w == 0.0f) ||
        dot(to_center, area.emission_normal.xyz) >= 0.0f)
        return;

    // Rectangle: tensor-product four-point Gauss-Legendre quadrature.
    const float nodes[4] = {-0.861136312f, -0.339981044f, 0.339981044f, 0.861136312f};
    const float weights[4] = {0.173927423f, 0.326072577f, 0.326072577f, 0.173927423f};
    // Disk: two Gauss-Legendre nodes in radius squared, with eight azimuthal
    // samples per ring and a half-step offset on the outer ring.
    const float2 disk_nodes[16] = {
        float2(0.459700843f, 0.0f), float2(0.325057584f, 0.325057584f),
        float2(0.0f, 0.459700843f), float2(-0.325057584f, 0.325057584f),
        float2(-0.459700843f, 0.0f), float2(-0.325057584f, -0.325057584f),
        float2(0.0f, -0.459700843f), float2(0.325057584f, -0.325057584f),
        float2(0.820473239f, 0.339851143f), float2(0.339851143f, 0.820473239f),
        float2(-0.339851143f, 0.820473239f), float2(-0.820473239f, 0.339851143f),
        float2(-0.820473239f, -0.339851143f), float2(-0.339851143f, -0.820473239f),
        float2(0.339851143f, -0.820473239f), float2(0.820473239f, -0.339851143f)};
    // Both rules integrate a unit average. The packed energy includes world area.
    bool disk = area.emission_normal.w == 2.0f;
    float diffuse_sum = 0.0f;
    float3 specular_sum = float3(0.0f);
    for (int y = 0; y < 4; ++y)
    {
        for (int x = 0; x < 4; ++x)
        {
            float2 offset = disk ? disk_nodes[y * 4 + x] : float2(nodes[x], nodes[y]);
            float weight = disk ? 1.0f / 16.0f : weights[x] * weights[y];
            float3 to_light = to_center + offset.x * area.half_width.xyz +
                offset.y * area.half_height.xyz;
            float distance_squared = dot(to_light, to_light);
            if (distance_squared <= 0.0f || !isfinite(distance_squared))
                continue;
            float3 direction = to_light * rsqrt(distance_squared);
            float emitter_cosine = saturate(-dot(direction, area.emission_normal.xyz));
            float solid_angle_weight = emitter_cosine * weight /
                max(distance_squared, 1.0e-6f);
            diffuse_sum += saturate(dot(normal, direction)) * solid_angle_weight;
            if (has_specular && area.half_height.w > 0.0f)
                specular_sum += solid_angle_weight * ForwardSpecular(normal, glossy.view,
                    direction, glossy.f0, glossy.f90, alpha_squared);
        }
    }
    light_scale += color * (area.half_width.w * diffuse_sum);
    specular += color * (area.half_height.w * specular_sum);
}

// A texture-driven material emits zero on draws without usable UV0.
[ForceInline]
float3 DefaultEmissiveSample(MaterialConstants material)
{
    return float3(1.0f - material.emissive_radiance.w);
}

[ForceInline]
float ForwardOpacity(float3 linear_rgb)
{
    return dot(linear_rgb, float3(0.2126f, 0.7152f, 0.0722f));
}

[ForceInline]
float4 ResolveForwardPositionalLight(float4 light, float3 world_position,
    float4 cone, float inner_angle)
{
    float3 to_light = light.xyz - world_position;
    float distance_squared = dot(to_light, to_light);
    if (distance_squared <= 0.0f || !isfinite(distance_squared))
        return float4(0.0f, 0.0f, 1.0f, 0.0f);
    float3 direction = to_light * rsqrt(distance_squared);
    float intensity = light.w;
    if (cone.w >= 0.0f)
    {
        float angle = atan2(length(cross(direction, cone.xyz)), dot(direction, cone.xyz));
        float attenuation = inner_angle < cone.w
            ? 1.0f - smoothstep(inner_angle, cone.w, angle)
            : float(angle <= cone.w);
        intensity *= attenuation;
    }
    // Bound the inverse-square singularity within 0.001 scene units.
    return float4(direction, intensity / max(distance_squared, 1.0e-6f));
}

#ifdef MERLIN_FORWARD_SHADOW_MAP
[ForceInline]
float ForwardShadowVisibility(SurfaceGeometry surface, MaterialConstants material, float3 light)
{
    float3 normal = surface.geometric_normal;
    float n_dot_l = dot(normal, light);
    float3 clip = mul(material.world_to_shadow, float4(surface.world_position, 1.0f)).xyz;
    float2 projected_normal = mul(material.world_to_shadow, float4(normal, 0.0f)).xy;
#ifdef MERLIN_METAL_OPAQUE_SCENE
    clip.y = -clip.y;
    projected_normal.y = -projected_normal.y;
#endif
    float2 uv = clip.xy * 0.5f + 0.5f;
    if (any(uv < 0.0f) || any(uv >= 1.0f) || clip.z < 0.0f || clip.z > 1.0f)
        return 1.0f;
    uint width, height;
    forward_shadow_depth.GetDimensions(width, height);
    int2 size = int2(width, height);
    float2 receiver_texel = uv * float2(size);
    int2 center = int2(receiver_texel);
    // Fade the outer taps to zero as they leave the kernel. Blending from
    // the center keeps uniformly lit or shadowed regions exactly 1 or 0.
    float2 fraction = frac(receiver_texel);
    float2 previous_weight = 0.5f * (1.0f - fraction) * (1.0f - fraction);
    float2 next_weight = 0.5f * fraction * fraction;
    // Compare each tap to the receiver's tangent plane at that texel center.
    // A small bias covers depth rounding and the slope is bounded at grazing angles.
    float signed_cosine = (n_dot_l < 0.0f ? -1.0f : 1.0f) * max(abs(n_dot_l), 0.1f);
    float world_texel = material.shadow_parameters.y;
    float depth_texel = material.shadow_parameters.z;
    float2 depth_gradient = projected_normal * (float2(size) * (0.5f * world_texel)) *
        (depth_texel / signed_cosine);
    float3 rows;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        float3 taps;
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            int2 texel = clamp(center + int2(x, y), int2(0), size - 1);
            float receiver_depth = clip.z + dot(depth_gradient, float2(texel) + 0.5f - receiver_texel)
                - 0.05f * depth_texel;
            taps[x + 1] = float(receiver_depth <= forward_shadow_depth.Load(int3(texel, 0)));
        }
        rows[y + 1] = taps.y + previous_weight.x * (taps.x - taps.y) +
            next_weight.x * (taps.z - taps.y);
    }
    return rows.y + previous_weight.y * (rows.x - rows.y) +
        next_weight.y * (rows.z - rows.y);
}
#endif

[ForceInline]
float4 ShadeForwardSurface(
    SurfaceGeometry surface,
    MaterialConstants material,
    float4 base_color,
    DrawConstants draw, ForwardSpecularSurface glossy, float3 environment_specular,
    float3 environment_transmission, float3 emissive_sample, bool opaque_capture = false,
    float occlusion = 1.0f)
{
    float4 shaded = base_color;
    if (material.surface_policy.y != 0.0f)
    {
        // Unlit diagnostic RGB; alpha keeps coverage and masking unchanged.
        shaded.rgb = EvaluateSurfaceDebugView(
            surface, material.surface_policy.y);
    }
    else if ((draw.feature_mask & kDirectionalLightFlag) != 0u)
    {
        float3 normal = surface.shading_normal;
        float3 environment_normal = mul(material.world_to_environment,
            float4(normal, 0.0f)).xyz;
        float x = environment_normal.x;
        float y = environment_normal.y;
        float z = environment_normal.z;
        float3 light_scale =
            material.diffuse_environment[0].rgb * 0.2820947918f +
            material.diffuse_environment[1].rgb * (0.4886025119f * y) +
            material.diffuse_environment[2].rgb * (0.4886025119f * z) +
            material.diffuse_environment[3].rgb * (0.4886025119f * x) +
            material.diffuse_environment[4].rgb *
                (1.0925484306f * x * y) +
            material.diffuse_environment[5].rgb *
                (1.0925484306f * y * z) +
            material.diffuse_environment[6].rgb *
                (0.3153915653f * (3.0f * z * z - 1.0f)) +
            material.diffuse_environment[7].rgb *
                (1.0925484306f * x * z) +
            material.diffuse_environment[8].rgb *
                (0.5462742153f * (x * x - y * y));
        light_scale =
            (material.light_policy.x * occlusion) * max(light_scale, float3(0.0f, 0.0f, 0.0f));
        uint positional_lights = uint(material.light_policy.w);
#ifdef MERLIN_FORWARD_SHADOW_MAP
        uint shadow_slot = uint(material.shadow_parameters.x);
        float shadow_visibility = 1.0f;
        if (shadow_slot != 0u)
        {
            float3 shadow_direction = shadow_slot == 1u
                ? normalize(material.light_direction_intensity.xyz)
                : material.additional_light_directions[shadow_slot - 2u].xyz;
            shadow_visibility = ForwardShadowVisibility(surface, material, shadow_direction);
        }
#endif
        bool has_specular = (draw.feature_mask & kForwardSpecularFlag) != 0u;
        float alpha = glossy.roughness * glossy.roughness;
        float3 specular = environment_specular * occlusion;
        for (uint slot = 0; slot <= uint(material.light_policy.z); ++slot)
        {
            bool primary = slot == 0u;
            uint additional = max(slot, 1u) - 1u;
            float4 light = primary ? material.light_direction_intensity
                : material.additional_light_directions[additional];
            float3 color = primary ? material.light_color_alpha_cutoff.rgb
                : material.additional_light_colors[additional].rgb;
            if (material.area_lights[slot].emission_normal.w != 0.0f)
            {
                AccumulateForwardAreaLight(material.area_lights[slot], light.xyz,
                    surface.world_position, normal, color, glossy, has_specular,
                    alpha * alpha, light_scale, specular);
                continue;
            }
            if ((positional_lights & (1u << slot)) != 0u)
                light = ResolveForwardPositionalLight(light, surface.world_position,
                    material.spot_light_cones[slot],
                    material.spot_light_inner_angles[slot / 4u][slot % 4u]);
            else if (primary)
                light.xyz = normalize(light.xyz);
#ifdef MERLIN_FORWARD_SHADOW_MAP
            if (shadow_slot == slot + 1u)
                light.w *= shadow_visibility;
#endif
            float weight = primary ? material.light_policy.y : 1.0f;
            light_scale += color *
                (weight * max(dot(normal, light.xyz), 0.0f) * light.w);
            if (has_specular)
            {
                specular += color * (weight * light.w) *
                    ForwardSpecular(normal, glossy.view, light.xyz,
                        glossy.f0, glossy.f90, alpha * alpha);
            }
        }
        if (has_specular)
        {
            float transmission = material.transmission_factors.w;
            shaded.rgb = (1.0f - glossy.metallic) *
                (base_color.rgb * light_scale * (1.0f - transmission) +
                    environment_transmission) + specular;
        }
        else
        {
            shaded.rgb *= light_scale;
        }
        shaded.rgb += material.emissive_radiance.rgb * emissive_sample;
        // RGB remains linear. Exposure is 2^EV; Reinhard divides by inverse
        // exposure to avoid overflowing finite HDR inputs at positive EV.
        // Presentation alone applies display encoding. Alpha is unchanged.
        if (!(MERLIN_FORWARD_OPAQUE_CAPTURE || opaque_capture) && material.output_transform.y == 1.0f)
        {
            shaded.rgb = shaded.rgb / (material.output_transform.z + shaded.rgb);
        }
        else if (!(MERLIN_FORWARD_OPAQUE_CAPTURE || opaque_capture))
        {
            shaded.rgb *= material.output_transform.x;
        }
    }
    if ((draw.feature_mask & kMaskedAlphaFlag) != 0u &&
        shaded.a < material.light_color_alpha_cutoff.a)
    {
        discard;
    }
    return shaded;
}

[ForceInline]
float4 ForwardBlendColor(float4 shaded)
{
    shaded.a = saturate(shaded.a);
    if (shaded.a == 0.0f)
        discard;
    return shaded;
}

#if defined(MERLIN_FORWARD_SCENE_SET) || defined(MERLIN_METAL_OPAQUE_SCENE)
// Metal links separately compiled Forward entries into one library. Inline
// the shared ray helpers so the entries do not export duplicate symbols.
[ForceInline]
float ForwardRayExit(float plane, float slope, float limit)
{
    return slope < 0.0f ? min(limit, -plane / slope) : limit;
}

[ForceInline]
int2 ForwardOpaquePixel(float2 position, int2 last_pixel)
{
    return clamp(int2(position), int2(0), last_pixel);
}

[ForceInline]
float ForwardOpaqueDepthAt(int2 pixel)
{
    return opaque_scene_depth.Load(int3(pixel, 0));
}

// Allow for rounding when reconstructing device depth from D32F samples.
static const float kOpaqueDepthTolerance = 4.7683716e-7f;

[ForceInline]
float ForwardOpaqueDepthSlope(float depth, int2 pixel, int2 axis, int2 last_pixel)
{
    // Prefer the smaller one-sided difference to avoid fitting a surface
    // across a silhouette. Clear depth and viewport edges supply no slope.
    int2 previous = pixel - axis;
    int2 next = pixel + axis;
    float before = any(previous < 0) ? 1.0f : ForwardOpaqueDepthAt(previous);
    float after = any(next > last_pixel) ? 1.0f : ForwardOpaqueDepthAt(next);
    if (before >= 1.0f)
        return after < 1.0f ? after - depth : 0.0f;
    if (after >= 1.0f)
        return depth - before;
    float backward = depth - before;
    float forward = after - depth;
    return abs(backward) < abs(forward) ? backward : forward;
}

[ForceInline]
bool SampleForwardOpaqueHit(float3 start, float3 span, int2 pixel,
    int2 last_pixel, out float3 radiance)
{
    radiance = float3(0.0f);
    float depth = ForwardOpaqueDepthAt(pixel);
    float2 center = float2(pixel) + 0.5f;
    float2 slope = float2(
        ForwardOpaqueDepthSlope(depth, pixel, int2(1, 0), last_pixel),
        ForwardOpaqueDepthSlope(depth, pixel, int2(0, 1), last_pixel));
    // Device depth is affine over a rasterized triangle. Intersect the ray
    // with the local plane instead of the staircase of texel-center depths.
    float closing_speed = span.z - dot(slope, span.xy);
    float gap = depth - start.z + dot(slope, start.xy - center);
    if (closing_speed <= 0.0f || gap <= 0.0f || gap > closing_speed)
        return false;
    float2 hit = start.xy + span.xy * (gap / closing_speed);
    // Restrict extrapolation to the immediate neighborhood of the depth sample.
    if (any(abs(hit - center) > 1.5f) ||
        any(hit < 0.0f) || any(hit >= float2(last_pixel + 1)))
        return false;

    // Filter scene-linear radiance at subpixel coordinates. Only use depths
    // consistent with the local plane, and require the hit's own texel.
    float tolerance = kOpaqueDepthTolerance + 0.25f * (abs(slope.x) + abs(slope.y));
    int2 hit_pixel = int2(hit);
    int2 base = int2(floor(hit - 0.5f));
    float2 fraction = frac(hit - 0.5f);
    float3 sum = float3(0.0f);
    float total_weight = 0.0f;
    for (int y = 0; y < 2; ++y)
    {
        for (int x = 0; x < 2; ++x)
        {
            int2 tap = clamp(base + int2(x, y), int2(0), last_pixel);
            float tap_depth = ForwardOpaqueDepthAt(tap);
            float expected = depth + dot(slope, float2(tap - pixel));
            if (tap_depth <= start.z || tap_depth >= 1.0f || abs(tap_depth - expected) > tolerance)
            {
                if (all(tap == hit_pixel))
                    return false;
                continue;
            }
            float weight = (x == 0 ? 1.0f - fraction.x : fraction.x) *
                (y == 0 ? 1.0f - fraction.y : fraction.y);
            sum += weight * opaque_scene_color.Load(int3(tap, 0)).rgb;
            total_weight += weight;
        }
    }
    radiance = sum / total_weight;
    return true;
}

[ForceInline]
bool SampleForwardOpaqueScene(ForwardVertexOutput input, DrawConstants draw,
    float3 direction, out float3 radiance)
{
    radiance = float3(0.0f);
    uint2 extent;
    opaque_scene_depth.GetDimensions(extent.x, extent.y);
    if (any(input.position.xy >= float2(extent)))
        return false;

    // Transpose the normal matrix to map a world direction back to object
    // space, then project it with the same transform as the surface.
    float3 object_ray = float3(dot(draw.normal_matrix_column0.xyz, direction),
        dot(draw.normal_matrix_column1.xyz, direction),
        dot(draw.normal_matrix_column2.xyz, direction));
    float4 ray = mul(draw.model_view_projection, float4(object_ray, 0.0f));
    float4 start = float4(input.clip_xyw.xy, input.position.z * input.clip_xyw.z,
        input.clip_xyw.z);
    const float infinite_ray = 3.402823e38f;
    float distance = ForwardRayExit(start.z, ray.z, infinite_ray);
    distance = ForwardRayExit(start.w - start.z, ray.w - ray.z, distance);
    distance = ForwardRayExit(start.w + start.x, ray.w + ray.x, distance);
    distance = ForwardRayExit(start.w - start.x, ray.w - ray.x, distance);
    distance = ForwardRayExit(start.w + start.y, ray.w + ray.y, distance);
    distance = ForwardRayExit(start.w - start.y, ray.w - ray.y, distance);
    float4 endpoint = distance == infinite_ray ? ray : start + distance * ray;
    if (distance <= 0.0f || endpoint.w <= 0.0f)
        return false;
    float3 end = endpoint.xyz / endpoint.w;
    float depth_span = end.z - input.position.z;
    if (!all(isfinite(end)) || depth_span <= 0.0f)
        return false;

    // The projected ray is a line in framebuffer coordinates and device depth.
#ifdef MERLIN_METAL_OPAQUE_SCENE
    end.y = -end.y;
#endif
    float3 origin = input.position.xyz;
    float2 delta = (end.xy * 0.5f + 0.5f) * float2(extent) - origin.xy;
    int2 last_pixel = int2(extent) - 1;
    int steps = int(clamp(ceil(max(abs(delta.x), abs(delta.y))), 1.0f, 32.0f));
    for (int step = 1; step <= steps; ++step)
    {
        float t = float(step) / float(steps);
        int2 probe = ForwardOpaquePixel(origin.xy + delta * t, last_pixel);
        float scene_depth = ForwardOpaqueDepthAt(probe);
        float hit_t = (scene_depth - origin.z) / depth_span;
        if (scene_depth < 1.0f && hit_t > 0.0f && hit_t <= t)
        {
            int2 pixel = ForwardOpaquePixel(origin.xy + delta * hit_t, last_pixel);
            if (abs(ForwardOpaqueDepthAt(pixel) - scene_depth) > kOpaqueDepthTolerance)
            {
                // Localize a crossing before reconstructing the subpixel hit.
                float lo = float(step - 1) / float(steps);
                float hi = t;
                for (int refine = 0; refine < 6; ++refine)
                {
                    float middle = (lo + hi) * 0.5f;
                    int2 middle_pixel = ForwardOpaquePixel(origin.xy + delta * middle, last_pixel);
                    float depth = ForwardOpaqueDepthAt(middle_pixel);
                    float depth_t = (depth - origin.z) / depth_span;
                    if (depth < 1.0f && depth_t > 0.0f && depth_t <= middle)
                        hi = middle;
                    else
                        lo = middle;
                }
                pixel = ForwardOpaquePixel(origin.xy + delta * hi, last_pixel);
            }
            if (SampleForwardOpaqueHit(origin, float3(delta, depth_span), pixel, last_pixel, radiance))
                return true;
        }
    }
    return false;
}
#endif

[ForceInline]
float4 ShadeEvaluatedForward(
    ForwardVertexOutput input,
    SurfaceGeometry surface,
    MaterialConstants material,
    float4 base_color,
    float2 scalar_factors,
    float3 emissive_sample,
    DrawConstants draw,
    Texture2D<float4> specular_environment,
    bool opaque_capture = false,
    bool sample_opaque_scene = true,
    float occlusion = 1.0f)
{
    ForwardSpecularSurface glossy = (ForwardSpecularSurface)0;
    float3 environment_specular = float3(0.0f);
    float3 transmitted = float3(0.0f);
    if (material.surface_policy.y == 0.0f &&
        (draw.feature_mask & (kDirectionalLightFlag | kForwardSpecularFlag)) ==
            (kDirectionalLightFlag | kForwardSpecularFlag))
    {
        float3 normal = surface.shading_normal;
        glossy.view = SafeNormalize(
            input.clip_xyw.x * material.clip_to_view_direction[0].xyz +
            input.clip_xyw.y * material.clip_to_view_direction[1].xyz +
            input.clip_xyw.z * material.clip_to_view_direction[2].xyz, normal);
        glossy.metallic = saturate(scalar_factors.x);
        glossy.roughness = clamp(scalar_factors.y, kMinSpecularRoughness, 1.0f);
        float3 tint = material.specular_factors.rgb;
        float dielectric_f0 = material.specular_factors.w;
        glossy.f0 = lerp(tint * dielectric_f0, saturate(base_color.rgb), glossy.metallic);
        // With equal IOR on both sides, the dielectric interface has no reflection.
        float3 dielectric_f90 = dielectric_f0 > 0.0f ? tint : float3(0.0f);
        glossy.f90 = lerp(dielectric_f90, tint, glossy.metallic);
        float n_dot_v = saturate(dot(normal, glossy.view));
        if (material.specular_environment_scale.w != 0.0f && n_dot_v > 0.0f)
        {
            float3 direction = mul(material.world_to_environment,
                float4(reflect(-glossy.view, normal), 0.0f)).xyz;
            environment_specular = EvaluateSpecularEnvironment(specular_environment,
                SafeNormalize(direction, normal), n_dot_v, glossy.roughness,
                glossy.f0, glossy.f90) * material.specular_environment_scale.rgb;
        }
        if (n_dot_v > 0.0f && material.transmission_factors.w > 0.0f && glossy.metallic < 1.0f)
        {
            // Approximate the visible air-to-dielectric interface. A miss
            // uses the prefiltered dome along the same refracted direction.
            float3 refracted = refract(-glossy.view, normal, material.surface_factors.w);
            float3 incident = float3(0.0f);
            bool hit = false;
#if defined(MERLIN_FORWARD_SCENE_SET) || defined(MERLIN_METAL_OPAQUE_SCENE)
            if (!(MERLIN_FORWARD_OPAQUE_CAPTURE || opaque_capture) && sample_opaque_scene)
                hit = SampleForwardOpaqueScene(input, draw, refracted, incident);
#endif
            if (!hit && material.specular_environment_scale.w != 0.0f)
            {
                float3 environment_ray = mul(material.world_to_environment,
                    float4(refracted, 0.0f)).xyz;
                incident = SamplePrefilteredEnvironment(specular_environment,
                    SafeNormalize(environment_ray, -normal), glossy.roughness) *
                    material.specular_environment_scale.rgb;
            }
            float3 fresnel = lerp(tint * dielectric_f0, dielectric_f90,
                ForwardSchlickWeight(n_dot_v));
            transmitted = incident * (1.0f - fresnel) *
                material.transmission_factors.rgb * material.transmission_factors.w;
        }
    }
    float4 shaded = ShadeForwardSurface(surface, material, base_color, draw, glossy,
        environment_specular, transmitted, emissive_sample, opaque_capture, occlusion);
    if ((draw.feature_mask & kOpacityTextureFlag) != 0u)
        shaded.a = 1.0f;
    return shaded;
}

[ForceInline]
float4 ShadeForward(
    ForwardVertexOutput input,
    bool front_facing,
    MaterialConstants material,
    float4 texture_sample,
    float4 normal_sample,
    float2 scalar_factors,
    float3 emissive_sample,
    float opacity_sample,
    DrawConstants draw,
    Texture2D<float4> specular_environment,
    bool opaque_capture = false,
    bool sample_opaque_scene = true)
{
    if (material.surface_policy.w == 1.0f)
        return (draw.feature_mask & kGeometryColorFlag) != 0u
            ? input.display_color : float4(0.5f, 0.5f, 0.5f, 1.0f);
    if (material.surface_policy.w == 2.0f)
        return float4(0.3f, 0.3f, 0.3f, 1.0f);
    SurfaceGeometry surface = BuildForwardSurface(
        input, front_facing, material, normal_sample, draw);
    float4 base_color = input.color;
    if (HasBaseColorTexture(draw))
    {
        base_color *= texture_sample;
    }
    base_color.a *= opacity_sample;
    return ShadeEvaluatedForward(input, surface, material, base_color,
        scalar_factors, emissive_sample, draw, specular_environment,
        opaque_capture, sample_opaque_scene);
}

// Color-only modules consume the diffuse lighting profile.
[ForceInline]
float4 ShadeForwardSurface(SurfaceGeometry surface, MaterialConstants material,
    float4 base_color, DrawConstants draw)
{
    draw.feature_mask &= ~kForwardSpecularFlag;
    return ShadeForwardSurface(surface, material, base_color, draw,
        (ForwardSpecularSurface)0, float3(0.0f), float3(0.0f), DefaultEmissiveSample(material));
}

#ifndef MERLIN_EXPLICIT_DRAW_CONSTANTS
[ForceInline]
SurfaceGeometry BuildForwardSurface(
    ForwardVertexOutput input,
    bool front_facing,
    MaterialConstants material)
{
    return BuildForwardSurface(input, front_facing, material, draw_constants);
}

[ForceInline]
float4 ShadeForward(
    ForwardVertexOutput input,
    bool front_facing,
    MaterialConstants material,
    float4 texture_sample,
    float4 normal_sample, float2 scalar_factors, float3 emissive_sample,
    float opacity_sample,
    Texture2D<float4> specular_environment)
{
    return ShadeForward(input, front_facing, material, texture_sample,
        normal_sample, scalar_factors, emissive_sample, opacity_sample, draw_constants,
        specular_environment);
}
#endif

[ForceInline]
ForwardFragmentOutput MakeForwardFragmentOutput(
    float4 color,
    DrawConstants draw)
{
    ForwardFragmentOutput output;
    output.color = MERLIN_FORWARD_OPAQUE_CAPTURE ? color : saturate(color);
    output.prim_id = draw.prim_id;
    output.instance_id = draw.instance_id;
    return output;
}

#ifndef MERLIN_EXPLICIT_DRAW_CONSTANTS
[ForceInline]
ForwardFragmentOutput MakeForwardFragmentOutput(float4 color)
{
    return MakeForwardFragmentOutput(color, draw_constants);
}
#endif
