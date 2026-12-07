#include <merlin/materialx/compiler.hpp>
#include <merlin/materialx/diagnostic_bridge.hpp>
#include <merlin/core/identity.hpp>
#include <merlin/core/material_diagnostic.hpp>
#include <merlin/core/render_world.hpp>
#include <merlin/core/shader_artifact.hpp>

// No document can make the generator emit a pass declaration, so the step that
// turns the Core rule into this integration's diagnostics is reached through
// its internal header rather than through a compile.
#include "pass_neutrality.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

std::string ReadFile(const char* path) {
  std::ifstream stream(path, std::ios::binary);
  assert(stream);
  return {std::istreambuf_iterator<char>(stream),
      std::istreambuf_iterator<char>()};
}

bool HasDiagnostic(const merlin::materialx::CompileResult& result,
    merlin::materialx::DiagnosticCode code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code) {
      return true;
    }
  }
  return false;
}

class CollectingDiagnosticSink final : public merlin::DiagnosticSink {
public:
  void Report(const merlin::Diagnostic& diagnostic) override {
    reported.push_back(diagnostic);
  }

  std::vector<merlin::Diagnostic> reported;
};

const merlin::materialx::Diagnostic& FindDiagnostic(
    const merlin::materialx::CompileResult& result,
    merlin::materialx::DiagnosticCode code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code) {
      return diagnostic;
    }
  }
  assert(false && "expected diagnostic code was not reported");
  return result.diagnostics.front();
}

bool HasDependency(
    const std::vector<merlin::materialx::MaterialDependencyFingerprint>&
        dependencies,
    const std::string& suffix) {
  for (const auto& dependency : dependencies) {
    if (dependency.path.ends_with(suffix) &&
        dependency.content_sha256.size() == 64U) {
      return true;
    }
  }
  return false;
}

void VerifyOpaqueSurfaceDefaults(const char* data_root) {
  using merlin::materialx::DiagnosticCode;
  merlin::materialx::CompileOptions options;
  options.library_search_paths.emplace_back(data_root);
  const auto compile = [&](std::string_view category, std::string_view surface_inputs,
                           std::string_view material_inputs = {},
                           std::string_view upstream = {}) {
    std::string document = R"(<materialx version="1.39" colorspace="lin_rec709">)";
    document += upstream;
    document += '<';
    document += category;
    document += R"( name="surface" type="surfaceshader">)";
    document += surface_inputs;
    document += "</";
    document += category;
    document += R"(><surfacematerial name="material" type="material">
        <input name="surfaceshader" type="surfaceshader" nodename="surface" />)";
    document += material_inputs;
    document += "</surfacematerial></materialx>";
    return merlin::materialx::CompileMaterialFunction(document, options);
  };

  struct SurfaceCase {
    std::string_view category;
    std::string_view explicit_defaults;
  };
  for (const auto& [category, explicit_defaults] : {
           SurfaceCase{"standard_surface", R"(
             <input name="base" type="float" value="1" />
             <input name="base_color" type="color3" value="0.8, 0.8, 0.8" />
             <input name="specular" type="float" value="1.0" />
             <input name="coat" type="float" value="0.0" />
             <input name="opacity" type="color3" value="1, 1, 1" />)"},
           SurfaceCase{"gltf_pbr", R"(
             <input name="metallic" type="float" value="1.0" />
             <input name="alpha_mode" type="integer" value="0" />
             <input name="occlusion" type="float" value="1.0" />)"},
           SurfaceCase{"open_pbr_surface", R"(
             <input name="base_weight" type="float" value="1" />
             <input name="coat_weight" type="float" value="0" />
             <input name="geometry_opacity" type="float" value="1" />)"}}) {
    const auto implicit = compile(category, {});
    const auto authored = compile(category, explicit_defaults);
    const auto empty_displacement = compile(category, explicit_defaults,
        R"(<input name="displacementshader" type="displacementshader" value="" />)");
    assert(implicit && implicit.diagnostics.empty());
    for (const auto* candidate : {&authored, &empty_displacement}) {
      assert(*candidate && candidate->diagnostics.empty());
      assert(candidate->module->source == implicit.module->source);
      assert(candidate->module->module_key == implicit.module->module_key);
      assert(candidate->module->instance_key == implicit.module->instance_key);
      assert(candidate->module->resource_key == implicit.module->resource_key);
    }
  }

  const auto connected_displacement = compile("open_pbr_surface", {},
      R"(<input name="displacementshader" type="displacementshader" nodename="height" />)",
      R"(<displacement name="height" type="displacementshader">
           <input name="displacement" type="float" value="0.1" />
         </displacement>)");
  assert(!connected_displacement);
  const auto& displacement = FindDiagnostic(connected_displacement, DiagnosticCode::UnsupportedInput);
  assert(displacement.element_path == "material" && displacement.node_category == "surfacematerial" &&
      displacement.input_name == "displacementshader");

  const auto connected_specular = compile("standard_surface",
      R"(<input name="specular" type="float" nodename="weight" />)", {},
      R"(<constant name="weight" type="float"><input name="value" type="float" value="1" /></constant>)");
  assert(!connected_specular);
  assert(FindDiagnostic(connected_specular, DiagnosticCode::UnsupportedInput).input_name == "specular");

  constexpr auto scatter_control = R"(<input name="subsurface_color" type="color3" nodename="scatter" />)";
  constexpr auto scatter_graph = R"(<constant name="scatter" type="color3">
      <input name="value" type="color3" value="0.1, 0.8, 0.2" />
    </constant>)";
  const auto with_inactive_scatter = compile("standard_surface",
      std::string(scatter_control) + R"(<input name="subsurface" type="float" value="0" />)", {}, scatter_graph);
  assert(with_inactive_scatter && with_inactive_scatter.diagnostics.empty());
  assert(with_inactive_scatter.module->module_key == compile("standard_surface", {}).module->module_key);
  const auto with_active_scatter = compile("standard_surface",
      std::string(scatter_control) + R"(<input name="subsurface" type="float" value="0.5" />)", {}, scatter_graph);
  assert(!with_active_scatter);
  assert(FindDiagnostic(with_active_scatter, DiagnosticCode::UnsupportedInput).input_name == "subsurface_color");

  // MaterialX's Default example spells out settings for disabled lobes.
  const auto non_default_occlusion = compile("gltf_pbr", R"(
      <input name="occlusion" type="float" value="0" />
      <input name="iridescence_thickness" type="float" value="300" />
      <input name="attenuation_distance" type="float" value="100000" />
      <input name="attenuation_color" type="color3" value="0, 0, 0" />)");
  assert(non_default_occlusion);
  const auto& occlusion = non_default_occlusion.module->parameter_defaults.entries;
  assert(std::ranges::any_of(occlusion, [](const auto& parameter) {
    return parameter.name == "occlusion" && std::get<float>(parameter.values.front()) == 0.0F;
  }));

  constexpr auto alpha_node =
      R"(<constant name="coverage" type="float"><input name="value" type="float" value="0" /></constant>)";
  constexpr auto alpha_connection = R"(<input name="alpha" type="float" nodename="coverage" />)";
  const auto opaque = compile("gltf_pbr",
      std::string(alpha_connection) + R"(<input name="alpha_cutoff" type="float" value="0.25" />)",
      {}, alpha_node);
  assert(opaque && opaque.module->module_key == compile("gltf_pbr", {}).module->module_key);
  const auto mask = compile("gltf_pbr",
      std::string(alpha_connection) + R"(<input name="alpha_mode" type="integer" value="1" />)",
      {}, alpha_node);
  assert(!mask);
  assert(FindDiagnostic(mask, DiagnosticCode::UnsupportedInput).input_name == "alpha_mode");
}

void VerifyBoomBoxProfile(const char* document_path, const char* output_path,
    const char* data_root) {
  merlin::materialx::CompileOptions options;
  options.library_search_paths.emplace_back(data_root);
  const auto result = merlin::materialx::CompileMaterialFunction(ReadFile(document_path), options);
  for (const auto& diagnostic : result.diagnostics) {
    std::cerr << diagnostic.element_path << ": " << diagnostic.message << '\n';
  }
  assert(result && result.diagnostics.empty());
  const auto& module = *result.module;
  assert(module.logical_module.requirements.results == merlin::kAllMaterialResultFields);
  assert(module.logical_module.requirements.inputs ==
      (merlin::MaterialInputRequirement::NormalWorld |
          merlin::MaterialInputRequirement::Texcoord0 |
          merlin::MaterialInputRequirement::TangentFrame));
  const auto& resources = module.resource_defaults.entries;
  assert(resources.size() == 4U);
  for (const auto file : {"example/base.png", "example/packed.png",
           "example/normal.png", "example/glow.png"}) {
    assert(std::ranges::any_of(resources, [file](const auto& resource) {
      return resource.values.front() == file;
    }));
  }
  for (const auto assignment : {"result.base_color = merlin_base_outcolor",
           "result.occlusion = orm_outx", "result.specular_roughness = orm_outy",
           "result.metalness = orm_outz", "result.emissive = glow_out"}) {
    assert(module.source.find(assignment) != std::string::npos);
  }
  std::ofstream output(output_path, std::ios::binary);
  output << module.source;
  assert(output);
}

void VerifyStandardSurfaceGraphs(const std::filesystem::path& fixture_dir,
    const std::filesystem::path& output_dir, const std::filesystem::path& data_root) {
  using merlin::materialx::DiagnosticCode;
  merlin::materialx::CompileOptions options;
  options.library_search_paths.push_back(data_root);
  const auto compile = [&](const std::filesystem::path& path, std::string_view renderable = {}) {
    options.document_directory = path.parent_path();
    options.source_document = path.filename().string();
    options.renderable_path = renderable;
    const auto xml = ReadFile(path.string().c_str());
    const auto start = std::chrono::steady_clock::now();
    auto result = merlin::materialx::CompileMaterialFunction(xml, options);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << options.source_document << ' ' << renderable << " generation_ms="
              << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return result;
  };
  const auto has_file = [](const auto& result, std::string_view filename) {
    assert(result && result.diagnostics.empty());
    return std::ranges::any_of(result.module->resource_defaults.entries, [&](const auto& resource) {
      return resource.values.front() == filename;
    });
  };
  const auto look = fixture_dir / "standard-surface-look.mtlx";
  assert(HasDiagnostic(compile(look), DiagnosticCode::AmbiguousRenderable));
  assert(HasDiagnostic(compile(look, "Wood_Look"), DiagnosticCode::UnsupportedRenderable));
  assert(HasDiagnostic(compile(look, "Absent"), DiagnosticCode::RenderableNotFound));
  const auto missing_include = merlin::materialx::CompileMaterialFunction(
      R"(<materialx version="1.39" xmlns:xi="http://www.w3.org/2001/XInclude">
           <xi:include href="merlin-missing-standard-surface.mtlx" />
         </materialx>)", options);
  assert(HasDiagnostic(missing_include, DiagnosticCode::MissingInclude));

  struct GraphCase {
    std::string_view document;
    std::string_view material;
    std::string_view image_file;
    std::string_view uv_parameter;
    float uv_scale;
  };
  for (const auto& graph : {
      GraphCase{"standard-surface-calibration", "Calibration", "calibration/patch.png", "placement_scale", 0.21F},
      GraphCase{"standard-surface-wood", "Wood", "wood/albedo.png", "albedo_uvtiling", 4.0F}}) {
    const auto stem = std::string(graph.document);
    const auto direct = compile(fixture_dir / (stem + ".mtlx"));
    const auto selected = compile(look, graph.material);
    assert(has_file(direct, graph.image_file) && has_file(selected, graph.image_file));
    assert(direct.module->module_key == selected.module->module_key);
    assert(direct.module->instance_key == selected.module->instance_key);
    assert(direct.module->resource_key == selected.module->resource_key);
    const auto& defaults = selected.module->parameter_defaults.entries;
    const auto scale = std::ranges::find(defaults, graph.uv_parameter, &merlin::MaterialParameterValueEntry::name);
    assert(scale != defaults.end());
    const auto xy = std::get<merlin::Vec2>(scale->values.front());
    assert(xy.x == graph.uv_scale && xy.y == graph.uv_scale);
    if (graph.material == "Calibration") {
      for (const auto* name : {"albedo_uaddressmode", "albedo_vaddressmode"}) {
        const auto mode = std::ranges::find(defaults, name, &merlin::MaterialParameterValueEntry::name);
        assert(mode != defaults.end() && std::get<std::int32_t>(mode->values.front()) == 1);
      }
    } else {
      assert(has_file(selected, "wood/roughness.png"));
      assert(selected.module->source.find("result.specular_roughness = roughness_out") != std::string::npos);
    }
    std::ofstream output(output_dir / ("materialx-" + stem + ".slang"), std::ios::binary);
    output << selected.module->source;
    assert(output);
  }

  const auto samples = data_root / "resources/Materials/Examples/StandardSurface";
  if (!std::filesystem::is_directory(samples)) {
    return;
  }
  const auto calibration = compile(samples / "standard_surface_greysphere_calibration.mtlx");
  assert(has_file(calibration, "../../../Images/greysphere_calibration.png"));
  for (const std::string material : {"wood", "brass"}) {
    const auto stem = material + "_tiled.mtlx";
    const auto sample_look = samples / ("standard_surface_look_" + stem);
    assert(HasDiagnostic(compile(sample_look), DiagnosticCode::AmbiguousRenderable));
    const auto included = compile(sample_look, "Greysphere_Calibration");
    assert(has_file(included, "../../../Images/greysphere_calibration.png"));
    const auto name = material == "wood" ? "Tiled_Wood" : "Tiled_Brass";
    for (const auto& result : {compile(sample_look, name), compile(samples / ("standard_surface_" + stem), name)}) {
      assert(FindDiagnostic(result, DiagnosticCode::UnsupportedInput).input_name == "specular");
    }
  }
  const auto chess = samples / "standard_surface_chess_set.mtlx";
  assert(HasDiagnostic(compile(chess), DiagnosticCode::AmbiguousRenderable));
  const auto board = compile(chess, "M_Chessboard");
  const auto bishop = compile(chess, "M_Bishop_B");
  assert(has_file(board, "chess_set/chessboard_base_color.jpg"));
  assert(has_file(bishop, "chess_set/bishop_black_base_color.jpg"));
  assert(board.module->resource_key != bishop.module->resource_key);
  assert(FindDiagnostic(compile(chess, "M_King_W"), DiagnosticCode::UnsupportedInput).input_name == "subsurface");
}

void VerifyPbrSurface(const char* document_path, const char* output_path,
    const char* data_root, std::string_view category,
    std::string_view unsupported_default, std::string_view unsupported_edit,
    std::string_view unsupported_input, std::size_t resource_count) {
  auto document = ReadFile(document_path);
  merlin::materialx::CompileOptions options;
  options.library_search_paths.emplace_back(data_root);
  const auto material = merlin::materialx::CompileMaterialFunction(document, options);
  for (const auto& diagnostic : material.diagnostics) {
    std::cerr << diagnostic.element_path << ": " << diagnostic.message << '\n';
  }
  assert(material && material.diagnostics.empty());
  assert(material.module->output_type == "material_result");
  assert(material.module->logical_module.resources.entries.size() == resource_count);
  assert(material.module->logical_module.requirements.inputs ==
        (merlin::MaterialInputRequirement::Texcoord0 |
         merlin::MaterialInputRequirement::NormalWorld));
  assert(material.module->logical_module.requirements.results ==
        (merlin::MaterialResultField::BaseColor | merlin::MaterialResultField::Metalness |
         merlin::MaterialResultField::SpecularRoughness | merlin::MaterialResultField::ShadingNormal));
  assert(material.module->source.find("tangentWorld") == std::string::npos);

  options.renderable_path = "surface";
  const auto direct = merlin::materialx::CompileMaterialFunction(document, options);
  assert(direct && direct.module->module_key == material.module->module_key);
  options.renderable_path = "material";
  auto parameter_edit = document;
  const auto weight = parameter_edit.find("0.8");
  assert(weight != std::string::npos);
  parameter_edit.replace(weight, 3, "0.5");
  const auto edited = merlin::materialx::CompileMaterialFunction(parameter_edit, options);
  assert(edited && edited.module->module_key == material.module->module_key);
  assert(edited.module->instance_key != material.module->instance_key);
  assert(edited.module->resource_key == material.module->resource_key);

  const auto input = document.find(unsupported_default);
  assert(input != std::string::npos);
  document.replace(input, unsupported_default.size(), unsupported_edit);
  const auto rejected = merlin::materialx::CompileMaterialFunction(document, options);
  assert(!rejected);
  const auto& diagnostic = FindDiagnostic(rejected,
      merlin::materialx::DiagnosticCode::UnsupportedInput);
  assert(diagnostic.element_path == "surface");
  assert(diagnostic.node_category == category && diagnostic.input_name == unsupported_input);

  std::ofstream output(output_path, std::ios::binary);
  output << material.module->source;
  assert(output);
}

void VerifyNormalMap(const char* document_path, const char* output_path,
    const char* data_root) {
  using merlin::MaterialInputRequirement;
  const auto document = ReadFile(document_path);
  merlin::materialx::CompileOptions options;
  options.library_search_paths.emplace_back(data_root);
  const auto compile = [&](std::string_view xml) {
    return merlin::materialx::CompileMaterialFunction(xml, options);
  };
  const auto material = compile(document);
  for (const auto& diagnostic : material.diagnostics) {
    std::cerr << diagnostic.element_path << ": " << diagnostic.message << '\n';
  }
  assert(material && material.diagnostics.empty());
  assert(material.module->logical_module.requirements.inputs ==
      (MaterialInputRequirement::NormalWorld | MaterialInputRequirement::Texcoord0 |
       MaterialInputRequirement::TangentFrame));
  assert(material.module->source.find("vd.tangentWorld") != std::string::npos);
  assert(material.module->source.find("vd.bitangentWorld") != std::string::npos);
  const auto surface_begin = document.find("<standard_surface ");
  const auto material_begin = document.find("<surfacematerial ");
  const auto with_surface = [&](std::string_view surface) {
    return document.substr(0, surface_begin) + std::string(surface) +
        document.substr(material_begin);
  };
  for (const auto* surface : {
           R"(<gltf_pbr name="surface" type="surfaceshader">
                <input name="normal" type="vector3" nodename="mapped_normal" />
              </gltf_pbr>)",
           R"(<open_pbr_surface name="surface" type="surfaceshader">
                <input name="geometry_normal" type="vector3" nodename="mapped_normal" />
              </open_pbr_surface>)"}) {
    const auto compiled = compile(with_surface(surface));
    assert(compiled && compiled.module->logical_module.requirements.inputs ==
        material.module->logical_module.requirements.inputs);
  }
  constexpr std::string_view scale = R"(name="scale" type="vector2" value="1.0, 1.0")";
  const auto scale_input = document.find(scale);
  assert(scale_input != std::string::npos);
  auto edited_document = document;
  edited_document.replace(scale_input, scale.size(),
      R"(name="scale" type="vector2" value="0.25, 1.0")");
  const auto edited = compile(edited_document);
  assert(edited && edited.module->module_key == material.module->module_key);
  assert(edited.module->instance_key != material.module->instance_key);
  assert(edited.module->resource_key == material.module->resource_key);

  edited_document = document;
  edited_document.replace(scale_input, scale.size(),
      R"(name="scale" type="float" value="1.0")");
  const auto scalar_scale = compile(edited_document);
  assert(scalar_scale && scalar_scale.module->module_key != material.module->module_key);

  edited_document = document;
  edited_document.insert(edited_document.find("</normalmap>"),
      R"(<input name="tangent" type="vector3" value="1.0, 0.0, 0.0" />)");
  const auto custom_frame = compile(edited_document);
  assert(!custom_frame);
  const auto& tangent_diagnostic =
      FindDiagnostic(custom_frame, merlin::materialx::DiagnosticCode::UnsupportedInput);
  assert(tangent_diagnostic.node_category == "normalmap" &&
      tangent_diagnostic.input_name == "tangent");

  edited_document = document;
  const auto node_begin = edited_document.find("<normalmap ");
  const auto node_end = edited_document.find("</normalmap>") +
      std::string_view("</normalmap>").size();
  edited_document.replace(node_begin, node_end - node_begin,
      R"(<bump name="mapped_normal" type="vector3" />)");
  const auto bump = compile(edited_document);
  assert(!bump);
  assert(FindDiagnostic(bump, merlin::materialx::DiagnosticCode::UnsupportedNode)
             .node_category == "bump");

  std::ofstream output(output_path, std::ios::binary);
  output << material.module->source;
  assert(output);
}

} // namespace

int main(int argc, char** argv) {
  assert(argc == 16);
  VerifyOpaqueSurfaceDefaults(argv[2]);
  VerifyBoomBoxProfile(argv[12], argv[13], argv[2]);
  VerifyStandardSurfaceGraphs(argv[14], argv[15], argv[2]);
  VerifyPbrSurface(argv[6], argv[7], argv[2], "gltf_pbr",
      "value=\"0\"", "value=\"1\"", "alpha_mode", 2);
  VerifyPbrSurface(argv[8], argv[9], argv[2], "open_pbr_surface",
      "value=\"0.0\"", "value=\"0.5\"", "coat_weight", 1);
  VerifyNormalMap(argv[10], argv[11], argv[2]);
  const auto document = ReadFile(argv[1]);
  merlin::materialx::CompileOptions options;
  options.renderable_path = "NG_prototype/out";
  options.library_search_paths.emplace_back(argv[2]);

  const auto first =
      merlin::materialx::CompileMaterialFunction(document, options);
  const auto second =
      merlin::materialx::CompileMaterialFunction(document, options);
  assert(first);
  assert(second);
  assert(first.diagnostics.empty());
  assert(first.module->entry_point == "evaluateMaterial");
  assert(first.module->output_type == "color3");
  assert(first.module->source.find(
             "float3 evaluateMaterial(MaterialInputs inputs)") !=
         std::string::npos);
  assert(first.module->source.find("fragmentMain") == std::string::npos);
  assert(first.module->source.find("shader(\"fragment\")") ==
         std::string::npos);
  assert(first.module->source.find("SV_Target") == std::string::npos);
  assert(first.module->module_key == second.module->module_key);
  assert(first.module->instance_key == second.module->instance_key);
  assert(first.module->resource_key == second.module->resource_key);
  assert(first.module->source == second.module->source);
  assert(merlin::IsIdentity(first.module->module_key));
  assert(merlin::IsIdentity(first.module->instance_key));
  assert(merlin::IsIdentity(first.module->resource_key));
  assert(!first.module->materialx_version.empty());
  assert(!first.module->generator_version.empty());
  assert(first.module->generator_revision ==
         "38368ee04da84ce1f8837ecba7322dd6d81291f8");
  assert(first.module->standard_library_fingerprint.starts_with("sha256:"));
  assert(first.module->source_dependency_fingerprint.starts_with("sha256:"));
  assert(first.module->standard_library_fingerprint ==
         second.module->standard_library_fingerprint);
  assert(first.module->source_dependency_fingerprint ==
         second.module->source_dependency_fingerprint);
  assert(HasDependency(first.module->standard_library_dependencies,
      "libraries/stdlib/stdlib_defs.mtlx"));
  assert(HasDependency(first.module->source_dependencies,
      "libraries/stdlib/genslang/lib/mx_math.slang"));
  assert(first.module->logical_module.key == first.module->module_key);
  assert(first.module->logical_module.entry_point == "evaluateMaterial");
  assert(first.module->logical_module.abi_version ==
         merlin::kMaterialAbiVersion);
  assert(first.module->logical_module.reflection_schema_version ==
         merlin::kMaterialReflectionSchemaVersion);
  assert(first.module->logical_module.requirements.results ==
         merlin::MaterialResultField::BaseColor);
  assert(first.module->parameter_defaults.key == first.module->instance_key);
  assert(first.module->parameter_defaults.entries.size() == 2U);
  assert(first.module->resource_defaults.key == first.module->resource_key);
  assert(first.module->resource_defaults.entries.empty());
  const auto& first_tint = std::get<merlin::Vec3>(
      first.module->parameter_defaults.entries[0].values[0]);
  assert(first_tint.y == 0.25F);
  if (!first.module->inputs.empty() || first.module->uniforms.size() != 2U ||
      first.module->uniforms[0].block != "PublicUniforms" ||
      first.module->uniforms[0].variable != "tint_in1" ||
      first.module->uniforms[1].block != "PublicUniforms" ||
      first.module->uniforms[1].variable != "tint_in2") {
    std::cerr << "Unexpected MaterialX logical reflection: "
              << first.module->inputs.size() << " inputs, "
              << first.module->uniforms.size() << " uniforms\n";
    for (const auto& uniform : first.module->uniforms) {
      std::cerr << "  " << uniform.block << ':' << uniform.variable << '\n';
    }
    return 1;
  }
  {
    std::ofstream generated(argv[3], std::ios::binary);
    assert(generated);
    generated << first.module->source;
  }

  auto changed_document = document;
  const auto value = changed_document.find("0.25");
  assert(value != std::string::npos);
  changed_document.replace(value, 4U, "0.35");
  const auto changed =
      merlin::materialx::CompileMaterialFunction(changed_document, options);
  assert(changed);
  assert(changed.module->module_key == first.module->module_key);
  assert(changed.module->source == first.module->source);
  assert(changed.module->instance_key != first.module->instance_key);
  assert(changed.module->resource_key == first.module->resource_key);
  assert(changed.module->logical_module.parameters.entries.size() == 2U);
  assert(changed.module->logical_module.resources.entries.empty());
  const auto& changed_tint = std::get<merlin::Vec3>(
      changed.module->parameter_defaults.entries[0].values[0]);
  assert(changed_tint.y == 0.35F);

  merlin::RenderWorld roundtrip_world;
  merlin::MaterialDescriptor roundtrip_material;
  roundtrip_material.module = first.module->logical_module;
  roundtrip_material.generated_parameters = first.module->parameter_defaults;
  roundtrip_material.generated_resources.key =
      first.module->resource_defaults.key;
  const auto roundtrip_handle =
      roundtrip_world.CreateMaterial(roundtrip_material);
  (void)roundtrip_world.Commit();
  roundtrip_material.generated_parameters =
      changed.module->parameter_defaults;
  roundtrip_world.UpdateMaterial(
      roundtrip_handle, roundtrip_material,
      merlin::ChangeAspect::MaterialParameters);
  const auto roundtrip_changes = roundtrip_world.Commit();
  assert(roundtrip_changes.changes.size() == 1U);
  const auto& roundtrip_tint = std::get<merlin::Vec3>(
      roundtrip_world.Get(roundtrip_handle)
          .generated_parameters.entries[0]
          .values[0]);
  assert(roundtrip_tint.y == 0.35F);

  constexpr auto texcoord1_document = R"mtlx(<?xml version="1.0"?>
<materialx version="1.39">
  <nodegraph name="NG_texcoord1">
    <texcoord name="uv" type="vector2">
      <input name="index" type="integer" value="1" />
    </texcoord>
    <output name="out" type="vector2" nodename="uv" />
  </nodegraph>
</materialx>)mtlx";
  options.renderable_path = "NG_texcoord1/out";
  const auto texcoord1 = merlin::materialx::CompileMaterialFunction(
      texcoord1_document, options);
  assert(!texcoord1);
  assert(HasDiagnostic(texcoord1,
      merlin::materialx::DiagnosticCode::UnsupportedInput));

  constexpr auto texcoord_vector3_document = R"mtlx(<materialx version="1.39">
  <nodegraph name="NG_texcoord3d">
    <texcoord name="uv" type="vector3" />
    <output name="out" type="vector3" nodename="uv" />
  </nodegraph>
</materialx>)mtlx";
  options.renderable_path = "NG_texcoord3d/out";
  const auto texcoord_vector3 = merlin::materialx::CompileMaterialFunction(
      texcoord_vector3_document, options);
  assert(!texcoord_vector3);
  const auto& uv_type_error = FindDiagnostic(texcoord_vector3,
      merlin::materialx::DiagnosticCode::UnsupportedInput);
  assert(uv_type_error.input_name == "texcoord_0");
  assert(uv_type_error.message.find("must have type vector2") != std::string::npos);

  constexpr auto image_document = R"mtlx(<?xml version="1.0"?>
<materialx version="1.39">
  <nodegraph name="NG_image">
    <texcoord name="uv" type="vector2" />
    <image name="albedo" type="color3">
      <input name="file" type="filename" value="checker.png" />
      <input name="texcoord" type="vector2" nodename="uv" />
    </image>
    <output name="out" type="color3" nodename="albedo" />
  </nodegraph>
</materialx>)mtlx";
  options.renderable_path = "NG_image/out";
  const auto image = merlin::materialx::CompileMaterialFunction(
      image_document, options);
  if (!image) {
    for (const auto& diagnostic : image.diagnostics) {
      std::cerr << "Image generation failed at " << diagnostic.element_path
                << ": " << diagnostic.message << '\n';
    }
  }
  assert(image);
  assert(image.diagnostics.empty());
  assert(image.module->logical_module.requirements.inputs ==
         merlin::MaterialInputRequirement::Texcoord0);
  assert(image.module->logical_module.requirements.results ==
         merlin::MaterialResultField::BaseColor);
  assert(image.module->logical_module.resources.entries.size() == 1U);
  assert(image.module->logical_module.resources.entries[0].type ==
         merlin::MaterialValueType::CombinedTextureSampler);
  assert(image.module->resource_defaults.entries.size() == 1U);
  assert(image.module->resource_defaults.entries[0].values.size() == 1U);
  assert(image.module->resource_defaults.entries[0].values[0] ==
         "checker.png");

  auto changed_image_document = std::string(image_document);
  const auto filename = changed_image_document.find("checker.png");
  assert(filename != std::string::npos);
  changed_image_document.replace(filename, 11U, "changed.png");
  const auto changed_image = merlin::materialx::CompileMaterialFunction(
      changed_image_document, options);
  assert(changed_image);
  assert(changed_image.module->source == image.module->source);
  assert(changed_image.module->module_key == image.module->module_key);
  assert(changed_image.module->instance_key == image.module->instance_key);
  assert(changed_image.module->resource_key != image.module->resource_key);

  constexpr auto world_normal_document = R"mtlx(<?xml version="1.0"?>
<materialx version="1.39">
  <nodegraph name="NG_world_normal">
    <normal name="normal" type="vector3">
      <input name="space" type="string" value="world" />
    </normal>
    <output name="out" type="vector3" nodename="normal" />
  </nodegraph>
</materialx>)mtlx";
  options.renderable_path = "NG_world_normal/out";
  const auto world_normal = merlin::materialx::CompileMaterialFunction(
      world_normal_document, options);
  assert(world_normal);
  assert(world_normal.module->logical_module.requirements.inputs ==
         merlin::MaterialInputRequirement::NormalWorld);

  const auto standard_surface_document = ReadFile(argv[4]);
  options.renderable_path = "NG_standard_surface/surface";
  const auto standard_surface = merlin::materialx::CompileMaterialFunction(
      standard_surface_document, options);
  if (!standard_surface) {
    for (const auto& diagnostic : standard_surface.diagnostics) {
      std::cerr << "Standard Surface generation failed at "
                << diagnostic.element_path << ": " << diagnostic.message
                << '\n';
    }
    return 1;
  }
  assert(standard_surface.diagnostics.empty());
  auto output_options = options;
  output_options.renderable_path = "NG_standard_surface/out";
  const auto from_output = merlin::materialx::CompileMaterialFunction(
      standard_surface_document, output_options);
  assert(from_output && from_output.module->module_key == standard_surface.module->module_key);
  assert(standard_surface.module->output_type == "material_result");
  assert(standard_surface.module->source.find(
             "MaterialResult evaluateMaterial(MaterialInputs inputs)") !=
         std::string::npos);
  assert(standard_surface.module->source.find("fragmentMain") ==
         std::string::npos);
  assert(standard_surface.module->source.find("LightData") ==
         std::string::npos);
  assert(standard_surface.module->source.find("SV_Position") ==
         std::string::npos);
  assert(standard_surface.module->source.find("tangentWorld") ==
         std::string::npos);
  assert(standard_surface.module->source.find("positionWorld") ==
         std::string::npos);
  assert(standard_surface.module->logical_module.requirements.inputs ==
         (merlin::MaterialInputRequirement::Texcoord0 |
             merlin::MaterialInputRequirement::NormalWorld));
  assert(standard_surface.module->logical_module.requirements.results ==
         (merlin::MaterialResultField::BaseColor |
             merlin::MaterialResultField::Metalness |
             merlin::MaterialResultField::SpecularRoughness |
             merlin::MaterialResultField::ShadingNormal));
  assert(standard_surface.module->logical_module.resources.entries.size() ==
         1U);
  assert(standard_surface.module->resource_defaults.entries.size() == 1U);
  assert(standard_surface.module->resource_defaults.entries[0].values[0] ==
         "checker.png");

  auto changed_standard_surface_document = standard_surface_document;
  const auto offset = changed_standard_surface_document.find("0.0, 0.0");
  assert(offset != std::string::npos);
  changed_standard_surface_document.replace(offset, 8U, "-0.5, 0.0");
  const auto changed_standard_surface =
      merlin::materialx::CompileMaterialFunction(
          changed_standard_surface_document, options);
  assert(changed_standard_surface);
  assert(changed_standard_surface.module->source ==
         standard_surface.module->source);
  assert(changed_standard_surface.module->module_key ==
         standard_surface.module->module_key);
  assert(changed_standard_surface.module->instance_key !=
         standard_surface.module->instance_key);
  assert(changed_standard_surface.module->resource_key ==
         standard_surface.module->resource_key);
  {
    std::ofstream generated(argv[5], std::ios::binary);
    assert(generated);
    generated << standard_surface.module->source;
  }

  // The generated module carries a target-neutral identity, so it enters the
  // same artifact key contract that keys handwritten Slang. Two targets, one
  // module: only the artifact key moves.
  merlin::ShaderArtifactKeyInputs artifact;
  artifact.module_identity = standard_surface.module->module_key;
  artifact.entry_point = standard_surface.module->entry_point;
  artifact.stage = "fragment";
  artifact.permutation = "materialx-standard-surface";
  artifact.abi_version = standard_surface.module->logical_module.abi_version;
  artifact.policy.compiler_version = "2026.8";
  artifact.policy.matrix_layout = "column-major";
  artifact.policy.optimization = "O2";
  artifact.policy.target = "spirv";
  artifact.policy.profile = "sm_6_6";
  artifact.policy.capabilities = "spirv_1_5";
  const auto spirv_key = merlin::MakeShaderArtifactKey(artifact);
  auto metal_artifact = artifact;
  metal_artifact.policy.target = "metal";
  metal_artifact.policy.profile = "metallib_2_4";
  metal_artifact.policy.capabilities = "none";
  const auto metal_key = merlin::MakeShaderArtifactKey(metal_artifact);
  assert(merlin::IsIdentity(spirv_key));
  assert(merlin::IsIdentity(metal_key));
  assert(spirv_key != metal_key);
  assert(merlin::IsIdentity(standard_surface.module->module_key));

  // A parameter-only edit already leaves the module key alone; it must also
  // leave every target artifact alone, or retinting would recompile.
  auto reparameterized = artifact;
  reparameterized.module_identity =
      changed_standard_surface.module->module_key;
  assert(merlin::MakeShaderArtifactKey(reparameterized) == spirv_key);

  constexpr auto unsupported_standard_surface_document =
      R"mtlx(<?xml version="1.0"?>
<materialx version="1.39">
  <standard_surface name="surface" type="surfaceshader">
    <input name="coat" type="float" value="0.5" />
  </standard_surface>
</materialx>)mtlx";
  options.renderable_path = "surface";
  const auto unsupported_standard_surface =
      merlin::materialx::CompileMaterialFunction(
          unsupported_standard_surface_document, options);
  assert(!unsupported_standard_surface);
  assert(HasDiagnostic(unsupported_standard_surface,
      merlin::materialx::DiagnosticCode::UnsupportedInput));

  constexpr auto unsupported_document = R"mtlx(<?xml version="1.0"?>
<materialx version="1.39">
  <nodegraph name="NG_unsupported">
    <noise3d name="noise" type="color3" />
    <output name="out" type="color3" nodename="noise" />
  </nodegraph>
</materialx>)mtlx";
  options.renderable_path = "NG_unsupported/out";
  const auto unsupported = merlin::materialx::CompileMaterialFunction(
      unsupported_document, options);
  assert(!unsupported);
  assert(HasDiagnostic(unsupported,
      merlin::materialx::DiagnosticCode::UnsupportedNode));

  options.renderable_path = "does/not/exist";
  const auto missing =
      merlin::materialx::CompileMaterialFunction(document, options);
  assert(!missing);
  assert(HasDiagnostic(
      missing, merlin::materialx::DiagnosticCode::RenderableNotFound));

  const auto malformed = merlin::materialx::CompileMaterialFunction(
      "<materialx>", options);
  assert(!malformed);
  assert(HasDiagnostic(malformed,
      merlin::materialx::DiagnosticCode::InvalidDocument));
  assert(!HasDiagnostic(
      malformed, merlin::materialx::DiagnosticCode::GenerationFailure));

  // An image node the document never gave a filename produces a resource no
  // host adapter could resolve, so it is diagnosed here rather than surfacing
  // later as an unexplained missing texture.
  constexpr auto missing_texture_document = R"mtlx(<?xml version="1.0"?>
<materialx version="1.39">
  <nodegraph name="NG_missing_texture">
    <image name="albedo" type="color3" />
    <output name="out" type="color3" nodename="albedo" />
  </nodegraph>
</materialx>)mtlx";
  options.renderable_path = "NG_missing_texture/out";
  const auto missing_texture = merlin::materialx::CompileMaterialFunction(
      missing_texture_document, options);
  assert(!missing_texture);
  assert(HasDiagnostic(missing_texture,
      merlin::materialx::DiagnosticCode::MissingTexture));
  const auto& texture_diagnostic = FindDiagnostic(
      missing_texture, merlin::materialx::DiagnosticCode::MissingTexture);
  // Detected against reflected interface, so the input can be named but the
  // authored node cannot. The category stays empty rather than naming the
  // renderable, which is not the node that failed.
  assert(!texture_diagnostic.input_name.empty());
  assert(texture_diagnostic.node_category.empty());

  // Integration-local records carry the context a host needs to locate the
  // failure, and the bridge classifies them against the Core contract without
  // either side learning the other's types.
  options.renderable_path = "NG_unsupported/out";
  options.source_document = "materials/unsupported.mtlx";
  const auto unsupported_with_source =
      merlin::materialx::CompileMaterialFunction(unsupported_document, options);
  assert(!unsupported_with_source);
  assert(unsupported_with_source.source_document ==
         "materials/unsupported.mtlx");
  // The MaterialX version is known before anything is generated, so even a
  // document that never reached the generator reports which library read it.
  assert(!unsupported_with_source.materialx_version.empty());
  const auto& node_diagnostic = FindDiagnostic(
      unsupported_with_source,
      merlin::materialx::DiagnosticCode::UnsupportedNode);
  assert(node_diagnostic.node_category == "noise3d");
  assert(node_diagnostic.element_path.find("noise") != std::string::npos);

  const auto bridged = merlin::materialx::ToMaterialDiagnostic(
      node_diagnostic, unsupported_with_source);
  assert(bridged.category ==
         merlin::MaterialDiagnosticCategory::UnsupportedNode);
  assert(bridged.severity == merlin::DiagnosticSeverity::Error);
  assert(bridged.context.node_category == "noise3d");
  assert(bridged.context.source_document == "materials/unsupported.mtlx");
  // This document never reached the generator, so the version reported is the
  // library that read it, and it says so rather than leaving a bare number a
  // host would have to guess the origin of.
  assert(bridged.context.generator_version ==
         "MaterialX/" + unsupported_with_source.materialx_version);
  // No module survived, so nothing was simplified. Reporting a simplification
  // here would claim MaterialX coverage that was never generated.
  assert(bridged.fallback == merlin::MaterialFallback::BasicMaterial);

  CollectingDiagnosticSink sink;
  const auto evidence = merlin::materialx::ReportCompileDiagnostics(
      unsupported_with_source, sink);
  assert(sink.reported.size() == unsupported_with_source.diagnostics.size());
  assert(!sink.reported.empty());
  assert(sink.reported.front().schema_version ==
         merlin::kDiagnosticSchemaVersion);
  assert(sink.reported.front().code == "material.node.unsupported");
  assert(sink.reported.front().recovery == "basic-material");
  assert(sink.reported.front().disposition ==
         merlin::DiagnosticDisposition::Fallback);
  assert(sink.reported.front().message.find("node=noise3d") !=
         std::string::npos);
  assert(sink.reported.front().message.find(
             "document=materials/unsupported.mtlx") != std::string::npos);
  assert(evidence.fallback_taken());
  assert(evidence.effective_fallback ==
         merlin::MaterialFallback::BasicMaterial);
  assert(evidence.basic_material_count == sink.reported.size());

  // A host that forbids substituting materials still gets a classified record,
  // and the explicit error material instead of a silent approximation.
  CollectingDiagnosticSink strict_sink;
  const merlin::MaterialFallbackPolicy strict{false, false};
  const auto strict_evidence = merlin::materialx::ReportCompileDiagnostics(
      unsupported_with_source, strict_sink, strict);
  assert(strict_evidence.effective_fallback ==
         merlin::MaterialFallback::ErrorMaterial);
  assert(strict_sink.reported.front().recovery == "error-material");

  // A warning is not a failure. Nothing was substituted, so the record claims
  // no rung of the ladder and reaches the host as an ignored record rather than
  // as a rejection or a fallback. The compiler emits only errors today; the
  // bridge must not turn the first warning it is handed into a recovery the
  // renderer never performed.
  const merlin::materialx::Diagnostic advisory{
      merlin::materialx::DiagnosticSeverity::Warning,
      merlin::materialx::DiagnosticCode::UnsupportedInput, "NG_prototype/mix",
      "authored input was ignored"};
  const auto bridged_advisory =
      merlin::materialx::ToMaterialDiagnostic(advisory, standard_surface);
  assert(bridged_advisory.severity == merlin::DiagnosticSeverity::Warning);
  assert(bridged_advisory.fallback == merlin::MaterialFallback::None);
  assert(merlin::ToDiagnostic(bridged_advisory).disposition ==
         merlin::DiagnosticDisposition::Ignored);
  // A module in hand reports the generator that produced it, told apart from
  // the library version a pre-generation failure reports.
  assert(bridged_advisory.context.generator_version ==
         "MaterialXGenSlang/" + standard_surface.generator_version);
  assert(bridged_advisory.context.material_identity ==
         standard_surface.module->module_key);

  // The generated source this compiler hands out is checked against the Core
  // rule, and the step that restates a Core record as one of this integration's
  // diagnostics is what a compile would run. No document can reach it, so it is
  // driven here with a generated source of its own: the clean one the compiler
  // just produced, and that same source with a pass declaration appended.
  merlin::MaterialDiagnosticContext contamination_context;
  contamination_context.source_document = "standard-surface.mtlx";
  assert(merlin::materialx::internal::DiagnosePassDeclarations(
      standard_surface.module->source, "NG_standard_surface/surface",
      contamination_context)
          .empty());
  const auto contamination_diagnostics =
      merlin::materialx::internal::DiagnosePassDeclarations(
          standard_surface.module->source +
              "\n[shader(\"fragment\")]\nfloat4 main() : SV_Target "
              "{ discard; }\n",
          "NG_standard_surface/surface", contamination_context);
  assert(contamination_diagnostics.size() == 3U);
  for (const auto& diagnostic : contamination_diagnostics) {
    assert(diagnostic.severity ==
           merlin::materialx::DiagnosticSeverity::Error);
    assert(diagnostic.code ==
           merlin::materialx::DiagnosticCode::GeneratedPassDeclaration);
    // The construct was emitted by the generator, not authored, so the
    // renderable is the most specific thing a record can name.
    assert(diagnostic.element_path == "NG_standard_surface/surface");
    assert(diagnostic.node_category.empty());
    assert(diagnostic.input_name.empty());
    assert(diagnostic.message.find("the renderer owns the pass") !=
           std::string::npos);
  }

  // A generator that emitted part of a render pass produced a module no
  // renderer may compose, so the record is a generation failure and costs the
  // whole material.
  const merlin::materialx::Diagnostic contaminated{
      merlin::materialx::DiagnosticSeverity::Error,
      merlin::materialx::DiagnosticCode::GeneratedPassDeclaration,
      "NG_prototype/out", contamination_diagnostics.front().message};
  assert(merlin::materialx::ToMaterialDiagnosticCategory(
             contaminated.code) ==
         merlin::MaterialDiagnosticCategory::GenerationFailure);
  const auto bridged_contamination =
      merlin::materialx::ToMaterialDiagnostic(contaminated,
          unsupported_with_source);
  assert(merlin::ToDiagnostic(bridged_contamination).code ==
         "material.generation.failed");
  assert(bridged_contamination.fallback ==
         merlin::MaterialFallback::BasicMaterial);

  // A clean compile reports nothing and claims no fallback, so evidence never
  // shows a recovery the renderer did not perform.
  CollectingDiagnosticSink clean_sink;
  const auto clean_evidence =
      merlin::materialx::ReportCompileDiagnostics(standard_surface, clean_sink);
  assert(clean_sink.reported.empty());
  assert(!clean_evidence.fallback_taken());
  assert(clean_evidence.effective_fallback == merlin::MaterialFallback::None);
  assert(clean_evidence.recorded_count == 0U);
}
