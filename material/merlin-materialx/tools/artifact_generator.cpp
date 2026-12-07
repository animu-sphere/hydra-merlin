#include <merlin/materialx/compiler.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace {

void WriteValue(std::ostream& out, const merlin::MaterialValue& value) {
  out << std::hexfloat << std::boolalpha;
  std::visit([&](const auto& typed) {
    using T = std::decay_t<decltype(typed)>;
    if constexpr (std::is_same_v<T, merlin::Vec2>) {
      out << "merlin::Vec2{" << typed.x << "f," << typed.y << "f}";
    } else if constexpr (std::is_same_v<T, merlin::Vec3>) {
      out << "merlin::Vec3{" << typed.x << "f," << typed.y << "f," << typed.z << "f}";
    } else if constexpr (std::is_same_v<T, merlin::Vec4>) {
      out << "merlin::Vec4{" << typed.x << "f," << typed.y << "f," << typed.z
          << "f," << typed.w << "f}";
    } else if constexpr (std::is_same_v<T, float>) {
      out << typed << 'f';
    } else {
      out << typed;
    }
  }, value);
}

std::string ModuleHeader(const merlin::materialx::MaterialFunctionModule& generated,
    std::string_view profile) {
  const auto& module = generated.logical_module;
  std::ostringstream out;
  out << "#pragma once\n"
      << "#include <merlin/core/types.hpp>\n"
      << "namespace merlin::materialx::" << profile << " {\n"
      << "inline constexpr char kModuleKey[] = \"" << module.key << "\";\n"
      << "inline merlin::MaterialModule Module() {\n"
      << "  merlin::MaterialModule module;\n"
      << "  module.key = kModuleKey;\n"
      << "  module.entry_point = \"" << module.entry_point << "\";\n"
      << "  module.abi_version = " << module.abi_version << ";\n"
      << "  module.reflection_schema_version = " << module.reflection_schema_version << ";\n"
      << "  module.requirements.inputs = merlin::MaterialInputRequirement("
      << static_cast<std::uint32_t>(module.requirements.inputs) << ");\n"
      << "  module.requirements.results = merlin::MaterialResultField("
      << static_cast<std::uint32_t>(module.requirements.results) << ");\n";
  const auto write_layout = [&](const auto& layout, std::string_view name) {
    for (const auto& entry : layout.entries) {
      out << "  module." << name << ".entries.push_back({\"" << entry.name
          << "\", merlin::MaterialValueType(" << static_cast<int>(entry.type)
          << "), " << entry.array_size << "});\n";
    }
  };
  write_layout(module.parameters, "parameters");
  write_layout(module.resources, "resources");
  out << "  return module;\n}\n"
      << "inline merlin::MaterialParameterState ParameterDefaults() {\n"
      << "  return {\"" << generated.instance_key << "\", {\n";
  for (const auto& entry : generated.parameter_defaults.entries) {
    out << "    {\"" << entry.name << "\", merlin::MaterialValueType("
        << static_cast<int>(entry.type) << "), {";
    for (const auto& value : entry.values) {
      WriteValue(out, value);
      out << ',';
    }
    out << "}},\n";
  }
  out << "  }};\n}\n}\n";
  return out.str();
}

std::string ReadFile(const std::filesystem::path& path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    throw std::runtime_error("could not read MaterialX document: " +
                             path.string());
  }
  return {std::istreambuf_iterator<char>(stream),
      std::istreambuf_iterator<char>()};
}

void WriteFile(const std::filesystem::path& path, std::string_view contents) {
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path());
  }
  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  if (!stream) {
    throw std::runtime_error("could not create generated material module: " +
                             path.string());
  }
  stream.write(contents.data(),
      static_cast<std::streamsize>(contents.size()));
  if (!stream) {
    throw std::runtime_error("could not write generated material module: " +
                             path.string());
  }
}

void Generate(const std::filesystem::path& document_path,
    const std::filesystem::path& data_root,
    std::string renderable_path,
    const std::filesystem::path& output_path,
    const std::filesystem::path& header_path = {},
    std::string_view profile = "packaged") {
  merlin::materialx::CompileOptions options;
  options.renderable_path = std::move(renderable_path);
  options.library_search_paths.push_back(data_root);
  options.source_document = document_path.filename().string();
  options.document_directory = std::filesystem::absolute(document_path).parent_path();
  const auto result = merlin::materialx::CompileMaterialFunction(
      ReadFile(document_path), options);
  if (!result) {
    for (const auto& diagnostic : result.diagnostics) {
      std::cerr << document_path.string() << ": " << diagnostic.message
                << '\n';
    }
    throw std::runtime_error("MaterialX module generation failed: " +
                             document_path.string());
  }
  WriteFile(output_path, result.module->source);
  if (!header_path.empty()) {
    WriteFile(header_path, ModuleHeader(*result.module, profile));
  }
}

} // namespace

int main(int argc, char** argv) {
  try {
    if ((argc == 7 || argc == 8) && std::string_view(argv[1]) == "--module") {
      const std::string_view profile = argc == 8 ? argv[7] : "packaged";
      if (profile.empty() || std::isdigit(static_cast<unsigned char>(profile.front())) ||
          !std::ranges::all_of(profile, [](unsigned char c) {
            return std::isalnum(c) || c == '_';
          })) {
        throw std::invalid_argument("material profile must be a C++ namespace identifier");
      }
      Generate(argv[3], argv[2], argv[4], argv[5], argv[6], profile);
      return 0;
    }
    if (argc == 6) {
      Generate(argv[2], argv[1], "NG_prototype/out", argv[3]);
      Generate(argv[4], argv[1], "NG_standard_surface/surface", argv[5]);
      return 0;
    }
    std::cerr << "usage: merlin-materialx-artifact-generator "
                 "DATA_ROOT PROTOTYPE_DOCUMENT PROTOTYPE_OUTPUT "
                 "STANDARD_DOCUMENT STANDARD_OUTPUT\n"
                 "       merlin-materialx-artifact-generator --module "
                 "DATA_ROOT DOCUMENT RENDERABLE OUTPUT HEADER [PROFILE]\n";
    return 1;
  } catch (const std::exception& error) {
    std::cerr << "merlin-materialx-artifact-generator: " << error.what()
              << '\n';
    return 1;
  }
}
