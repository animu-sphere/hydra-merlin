// Compose after the renderer's Forward policy and the generated surface module.
// Both backends construct the same MaterialInputs from their Forward geometry.
[ForceInline]
float4 ShadeGeneratedForwardSurface(ForwardVertexOutput input, bool front_facing,
    MaterialConstants constants, DrawConstants draw,
    Texture2D<float4> specular_environment, bool opaque_capture = false,
    bool sample_opaque_scene = true)
{
    SurfaceGeometry surface = BuildForwardSurface(input, front_facing, constants, draw);
    MaterialInputs material_inputs = {};
    material_inputs.normalWorld = surface.shading_normal_base;
#if defined(MERLIN_MATERIAL_INPUT_TEXCOORD_0)
    material_inputs.texcoord_0 = input.texture_coordinate;
#endif
#if defined(MERLIN_MATERIAL_INPUT_TANGENT_FRAME)
    material_inputs.tangentWorld = surface.tangent.xyz;
    material_inputs.bitangentWorld = surface.bitangent;
#endif
    MaterialResult evaluated = evaluateMaterial(material_inputs);
    surface.shading_normal = ResolveShadingNormal(surface, evaluated.shading_normal);
#if defined(MERLIN_MATERIAL_FORWARD_SPECULAR)
    draw.feature_mask |= kForwardSpecularFlag;
#endif
    float occlusion = 1.0f;
#if defined(MERLIN_MATERIAL_RESULT_OCCLUSION)
    occlusion = saturate(evaluated.occlusion);
#endif
#if defined(MERLIN_MATERIAL_RESULT_EMISSIVE)
    constants.emissive_radiance = float4(evaluated.emissive, 0.0f);
#endif
    return ShadeEvaluatedForward(input, surface, constants,
        float4(evaluated.base_color, input.color.a),
        float2(evaluated.metalness, evaluated.specular_roughness),
        DefaultEmissiveSample(constants), draw, specular_environment,
        opaque_capture, sample_opaque_scene, occlusion);
}
