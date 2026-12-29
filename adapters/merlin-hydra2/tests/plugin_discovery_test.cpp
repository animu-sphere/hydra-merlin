#include <pxr/pxr.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/token.h>
#include <pxr/imaging/hd/rendererPluginRegistry.h>
#include <pxr/imaging/hd/pluginRenderDelegateUniqueHandle.h>
#include <pxr/imaging/hd/meshSchema.h>
#include <pxr/imaging/hd/retainedDataSource.h>
#include <pxr/imaging/hd/retainedSceneIndex.h>
#include <pxr/imaging/hd/sceneIndexPluginRegistry.h>
#include <pxr/imaging/hd/tokens.h>

#include <filesystem>
#include <iostream>

PXR_NAMESPACE_USING_DIRECTIVE

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "expected plugin resource directory\n";
    return 2;
  }
  const auto plugins = PlugRegistry::GetInstance().RegisterPlugins(argv[1]);
  // RegisterPlugins returns only newly discovered plugins. An ambient
  // PXR_PLUGINPATH_NAME may have registered this module before main().
  (void)plugins;
  const auto plugin = PlugRegistry::GetInstance().GetPluginWithName("hdMerlin");
  if (!plugin || !std::filesystem::equivalent(plugin->GetResourcePath(), argv[1])) {
    std::cerr << "hdMerlin was not discovered from the requested resource directory\n";
    return 1;
  }
  // Exercise loadWithRenderer before explicitly loading the delegate.
  const auto input = HdRetainedSceneIndex::New();
  const auto scene = HdSceneIndexPluginRegistry::GetInstance()
                         .AppendSceneIndicesForRenderer("Merlin", input);
  for (const auto& type : {HdPrimTypeTokens->sphere, HdPrimTypeTokens->cube,
           HdPrimTypeTokens->cone, HdPrimTypeTokens->cylinder,
           HdPrimTypeTokens->capsule, HdPrimTypeTokens->plane}) {
    const auto path = SdfPath::AbsoluteRootPath().AppendChild(type);
    input->AddPrims({{path, type, HdRetainedContainerDataSource::New()}});
    const auto prim = scene->GetPrim(path);
    if (prim.primType != HdPrimTypeTokens->mesh ||
        !HdMeshSchema::GetFromParent(prim.dataSource).GetTopology()) {
      std::cerr << "Merlin failed to mesh " << type << '\n';
      return 1;
    }
  }
  const TfToken plugin_id("HdMerlinRendererPlugin");
  if (!HdRendererPluginRegistry::GetInstance().IsRegisteredPlugin(plugin_id)) {
    std::cerr << "HdMerlinRendererPlugin was not discovered\n";
    return 1;
  }
  auto delegate =
      HdRendererPluginRegistry::GetInstance().CreateRenderDelegate(plugin_id);
  if (!delegate) {
    std::cerr << "HdMerlinRendererPlugin could not create a delegate\n";
    return 1;
  }
  return 0;
}
