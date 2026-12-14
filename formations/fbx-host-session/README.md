# FBX host session

This OpenStrata Formation opens `.fbx` files directly in usdview with Merlin
and `usdFbxFileFormat`.
It uses the same Windows x86_64 OpenUSD 26.08 Lookdev runtime and hdMerlin
0.16.6 package as the [glTF host session](../gltf-host-session/README.md).
Use OpenStrata 0.23.21, Python 3.13, and a Vulkan 1.4 device.

## Pull the artifacts

Run the commands from this directory in PowerShell 7. Copy the immutable OCI
reference and artifact digest for `usdFbxFileFormat-<version>-cy2026-windows-x86_64-py313-lookdev`
from the OpenStrata package pins table. The Formation template can be locked
once a release publishes that package. The v0.8.0 release ships the `usd`
profile. [usd-fbx-plugins releases](https://github.com/animu-sphere/usd-fbx-plugins/releases)

```powershell
$PSNativeCommandUseErrorActionPreference = $true
$fbxOci = '<Windows Lookdev OCI reference>'
$fbxArtifact = '<Windows Lookdev artifact digest>'
ost artifact pull oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev@sha256:b840ed4690aa39d4582bc03c0a09fa7bab717216635b55a4eb718482dbfb196b --expect-artifact sha256:b982656c07dd9147973e3c7197d9b050ee48dd1ac291988f7e6025c76c4a785b --require-kind runtime
ost artifact pull $fbxOci --expect-artifact $fbxArtifact --require-kind plugin --require-sbom --require-provenance
ost artifact pull oci://ghcr.io/animu-sphere/hydra-merlin@sha256:0d04082d4de69684e2ea6011129b44580f68d7d6685e089e532f4455c97ecca9 --expect-artifact sha256:f80faafc45a6dd0b608815edaa3056479c03c3b578029f2430093ae4d2ca8527 --require-kind package --require-sbom
```

## Lock and run the Formation

The lock records the three artifact digests and the Formation supplies the
plugin discovery and DLL search paths.

```powershell
(Get-Content -Raw formation.toml.in).Replace('@FBX_ARTIFACT@', $fbxArtifact) |
    Set-Content -Encoding utf8NoBOM formation.toml
ost formation lock formation.toml
ost formation doctor formation.toml
ost formation run formation.toml
```

The smoke test checks that the FBX file-format plugin imports the triangle
and that usdview selects Merlin and captures `fbx-triangle.png`. Open another
FBX file interactively with:

```powershell
ost formation run formation.toml -- usdview "C:/path/to/model.fbx" --renderer Merlin
```
