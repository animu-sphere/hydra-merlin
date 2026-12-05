#include <merlin/materialx/compiler.hpp>
#include <merlin/materialx/diagnostic_bridge.hpp>

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

class CollectingSink final : public merlin::DiagnosticSink {
public:
  void Report(const merlin::Diagnostic& diagnostic) override {
    reported.push_back(diagnostic);
  }

  std::vector<merlin::Diagnostic> reported;
};

} // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    return 1;
  }
  const auto result = merlin::materialx::CompileMaterialFunction(
      "<materialx version=\"1.39\" />");
  if (result || result.diagnostics.empty() ||
      result.diagnostics.front().code !=
          merlin::materialx::DiagnosticCode::MissingStandardLibrary) {
    return 1;
  }

  // The diagnostic bridge is part of the installed public boundary, so an
  // install-tree consumer must reach the Core contract through it and receive
  // the same classification and named recovery a build-tree consumer does.
  CollectingSink sink;
  const auto evidence =
      merlin::materialx::ReportCompileDiagnostics(result, sink);
  if (sink.reported.size() != result.diagnostics.size() ||
      sink.reported.front().code != "material.dependency.library-missing" ||
      sink.reported.front().recovery != "basic-material" ||
      evidence.effective_fallback != merlin::MaterialFallback::BasicMaterial) {
    return 1;
  }

  merlin::materialx::CompileOptions options;
  options.library_search_paths.emplace_back(argv[1]);
  for (int argument = 2; argument < argc; ++argument) {
    std::ifstream input(argv[argument], std::ios::binary);
    if (!input) {
      return 1;
    }
    const std::string document{std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()};
    const auto surface = merlin::materialx::CompileMaterialFunction(document, options);
    if (!surface || surface.module->output_type != "material_result") {
      for (const auto& diagnostic : surface.diagnostics) {
        std::cerr << diagnostic.message << '\n';
      }
      return 1;
    }
  }
  return 0;
}
