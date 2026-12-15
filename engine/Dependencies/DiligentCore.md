# DiligentCore dependency

The voxel renderer uses the DiligentCore graphics abstraction under the
Apache-2.0 license. The exact source tag, commit, runtime package, and SHA-256
hashes are recorded in `DiligentCore.json`.

The headers under `External/DiligentCore` and the Windows x64 D3D11 runtime
under `External/DiligentCoreRuntime` are included for clean builds. Compare
the DLL against `d3d11RuntimeSha256` in the manifest when updating it.

The initial integration attaches Diligent to MesenCE's existing D3D11 device
and immediate context. It does not replace the existing swap chain, 2D frame
upload, HUD rendering, or `Present()` path. A missing or incompatible Diligent
runtime must disable voxel rendering without affecting original 2D output.

The NuGet runtime is used because building the Windows backend from source
requires the optional Visual C++ ATL Support component.

Upstream license:
https://github.com/DiligentGraphics/DiligentCore/blob/API256008/License.txt
