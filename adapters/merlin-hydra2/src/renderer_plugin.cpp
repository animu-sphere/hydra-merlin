#include "adapter.hpp"

#include <pxr/pxr.h>

#include <pxr/base/tf/registryManager.h>
#include <pxr/imaging/hd/rendererCreateArgs.h>
#include <pxr/imaging/hd/rendererPlugin.h>
#include <pxr/imaging/hd/rendererPluginRegistry.h>
#include <pxr/imaging/hd/retainedDataSource.h>
#include <pxr/imaging/hd/sceneIndexPlugin.h>
#include <pxr/imaging/hd/sceneIndexPluginRegistry.h>
#include <pxr/imaging/hd/tokens.h>
#include <pxr/imaging/hd/version.h>
#include <pxr/imaging/hdsi/implicitSurfaceSceneIndex.h>

#include <string>

PXR_NAMESPACE_OPEN_SCOPE

class HdMerlinRendererPlugin final : public HdRendererPlugin {
public:
  bool IsSupported(const HdRendererCreateArgs& args,
      std::string* reason_why_not) const override {
#if HD_API_VERSION >= 98
    const auto gpu_enabled_source = args.GetGpuEnabled();
    const bool gpu_enabled =
        !gpu_enabled_source || gpu_enabled_source->GetTypedValue(0.0F);
#else
    const bool gpu_enabled = args.gpuEnabled;
#endif
    if (!gpu_enabled) {
      if (reason_why_not != nullptr) {
        *reason_why_not = "Merlin requires a supported GPU backend";
      }
      return false;
    }
    return true;
  }

  HdRenderDelegate* CreateRenderDelegate() override {
    return new HdMerlinRenderDelegate;
  }

  HdRenderDelegate* CreateRenderDelegate(
      const HdRenderSettingsMap& settings) override {
    return new HdMerlinRenderDelegate(settings);
  }

  void DeleteRenderDelegate(HdRenderDelegate* delegate) override {
    delete delegate;
  }
};

class HdMerlinImplicitSurfaceSceneIndexPlugin final : public HdSceneIndexPlugin {
protected:
  HdSceneIndexBaseRefPtr _AppendSceneIndex(
      const HdSceneIndexBaseRefPtr& input,
      const HdContainerDataSourceHandle& args) override {
    return HdsiImplicitSurfaceSceneIndex::New(input, args);
  }
};

TF_REGISTRY_FUNCTION(TfType) {
  HdRendererPluginRegistry::Define<HdMerlinRendererPlugin>();
  HdSceneIndexPluginRegistry::Define<HdMerlinImplicitSurfaceSceneIndexPlugin>();
}

TF_REGISTRY_FUNCTION(HdSceneIndexPlugin) {
  const auto to_mesh = HdRetainedTypedSampledDataSource<TfToken>::New(
      HdsiImplicitSurfaceSceneIndexTokens->toMesh);
  const auto args = HdRetainedContainerDataSource::New(
      HdPrimTypeTokens->capsule, to_mesh,
      HdPrimTypeTokens->cone, to_mesh,
      HdPrimTypeTokens->cube, to_mesh,
      HdPrimTypeTokens->cylinder, to_mesh,
      HdPrimTypeTokens->plane, to_mesh,
      HdPrimTypeTokens->sphere, to_mesh);
  HdSceneIndexPluginRegistry::GetInstance().RegisterSceneIndexForRenderer(
      "Merlin", TfToken("HdMerlinImplicitSurfaceSceneIndexPlugin"), args,
      0, HdSceneIndexPluginRegistry::InsertionOrderAtStart);
}

PXR_NAMESPACE_CLOSE_SCOPE
