# FBX host session

This OpenStrata Formation opens `.fbx` files directly in usdview with Merlin
and the [usdFbxFileFormat v0.8.1 plugin](https://github.com/animu-sphere/usd-fbx-plugins/releases/tag/v0.8.1).
It uses the same Windows x86_64 OpenUSD 26.08 Lookdev runtime and hdMerlin
0.16.6 package as the [glTF host session](../gltf-host-session/README.md).
Use OpenStrata 0.23.21, Python 3.13, and a Vulkan 1.4 device.

## Run the locked preview

Run these commands from this directory in PowerShell 7. The Formation sets
the USD plugin discovery and DLL search paths for usdview.

```powershell
ost artifact pull oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev@sha256:b840ed4690aa39d4582bc03c0a09fa7bab717216635b55a4eb718482dbfb196b --expect-artifact sha256:b982656c07dd9147973e3c7197d9b050ee48dd1ac291988f7e6025c76c4a785b --require-kind runtime
ost artifact pull oci://ghcr.io/animu-sphere/usd-fbx-plugins@sha256:9de91c4cf29103e627140c18d7127e08be856374023e2d40a755097c3693f74c --expect-artifact sha256:082f01b50d42a5fc24ce9fe353f4b4b7fd4f900dae336e381e47f842d1351555 --require-kind plugin --require-sbom --require-provenance
ost artifact pull oci://ghcr.io/animu-sphere/hydra-merlin@sha256:0d04082d4de69684e2ea6011129b44580f68d7d6685e089e532f4455c97ecca9 --expect-artifact sha256:f80faafc45a6dd0b608815edaa3056479c03c3b578029f2430093ae4d2ca8527 --require-kind package --require-sbom
ost formation doctor formation.toml
ost formation run formation.toml
```

The smoke test checks that the FBX file-format plugin imports the triangle
and that usdview selects Merlin and captures `fbx-triangle.png`.

## Open your own model

```powershell
ost formation run formation.toml -- usdview "C:/path/to/model.fbx" --renderer Merlin
```
