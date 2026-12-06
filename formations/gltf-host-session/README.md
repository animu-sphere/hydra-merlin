# glTF host session

This OpenStrata Formation opens glTF 2.0 `.gltf` and `.glb` files directly in
usdview with Merlin and the [usdGltfFileFormat v0.18.0 plugin](https://github.com/animu-sphere/usd-gltf-plugins/releases/tag/v0.18.0).

The preview targets Windows x86_64 with Python 3.13, OpenUSD 26.08 Lookdev, and
a Vulkan 1.4 device. Use OpenStrata 0.23.21.

## Run the locked preview

Run these commands from this directory. Pull the runtime, the glTF plugin and
hdMerlin 0.16.6 by their immutable OCI digests. The Formation takes care of
the plugin and DLL search paths for usdview.

```powershell
ost artifact pull oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev@sha256:b840ed4690aa39d4582bc03c0a09fa7bab717216635b55a4eb718482dbfb196b --expect-artifact sha256:b982656c07dd9147973e3c7197d9b050ee48dd1ac291988f7e6025c76c4a785b --require-kind runtime
ost artifact pull oci://ghcr.io/animu-sphere/usd-gltf-plugins@sha256:28a6834b23bb4eb3a94cf42f70389ac5889df74364e086487b61968d61125889 --expect-artifact sha256:9d0137166983f1ced5fd129862ab9b58a344c51cbc0fa2b75e526e430e95324e --require-kind plugin --require-sbom
ost artifact pull oci://ghcr.io/animu-sphere/hydra-merlin@sha256:0d04082d4de69684e2ea6011129b44580f68d7d6685e089e532f4455c97ecca9 --expect-artifact sha256:f80faafc45a6dd0b608815edaa3056479c03c3b578029f2430093ae4d2ca8527 --require-kind package --require-sbom
ost formation doctor formation.toml
ost formation run formation.toml
```

The smoke test verifies the imported mesh and Merlin's viewport output. It
writes `gltf-triangle.png` next to the manifest. To open a model interactively:

```powershell
ost formation run formation.toml -- usdview "C:/path/to/model.gltf" --renderer Merlin
ost formation run formation.toml -- usdview "C:/path/to/model.glb" --renderer Merlin
```

## Use a locally built glTF plugin

Build the plugin against the exact Lookdev runtime used by the Formation.
After pulling that runtime artifact, run these commands from a short path to
the `usd-gltf-plugins` checkout, using PowerShell 7, CMake, Ninja, and MSVC.

```powershell
$PSNativeCommandUseErrorActionPreference = $true
ost runtime pull cy2026 --profile lookdev --from-artifact sha256:b982656c07dd9147973e3c7197d9b050ee48dd1ac291988f7e6025c76c4a785b
ost plugin build plugins/usdGltfFileFormat --profile lookdev
$package = ost plugin package plugins/usdGltfFileFormat --profile lookdev --json | ConvertFrom-Json
$gltfArtifact = (ost artifact import (Split-Path $package.data.archive) --json | ConvertFrom-Json).data.artifact.digest
```

Copy `formation.toml.in`, `triangle.gltf`, and `gltf_check.py` into a separate
directory. In that directory, generate and run a Formation for your package:

```powershell
(Get-Content -Raw formation.toml.in).Replace('@GLTF_ARTIFACT@', $gltfArtifact) |
    Set-Content -Encoding utf8NoBOM formation.toml
ost formation lock formation.toml
ost formation doctor formation.toml
ost formation run formation.toml
```
