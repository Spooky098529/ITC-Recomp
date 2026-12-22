// Compiles HLSL as vs_1_1 and ps_1_1 with d3dx9_31.dll's D3DXCompileShader, for
// tools/ff_shaders.py (which builds and runs it under Wine).
//
//   ff_shader_compiler.exe <d3dx9_31.dll> <profile>:<file>...
//
// Writes <file>.bin beside each; prints the compiler's messages for those that
// fail and exits 1 if any did.

#include <windows.h>
#include <d3dcommon.h>

#include <cstdio>
#include <string>

using CompileFn = HRESULT(WINAPI*)(LPCSTR, UINT, const void*, void*, LPCSTR, LPCSTR, DWORD,
                                   ID3DBlob**, ID3DBlob**, void**);

int main(int argc, char** argv) {
  HMODULE library = argc > 1 ? LoadLibraryA(argv[1]) : nullptr;
  auto compile =
      library ? reinterpret_cast<CompileFn>(GetProcAddress(library, "D3DXCompileShader")) : nullptr;
  if (!compile) {
    std::printf("no D3DXCompileShader\n");
    return 2;
  }
  int failed = 0;
  for (int i = 2; i < argc; ++i) {
    const std::string job = argv[i];
    const size_t colon = job.find(':');
    const std::string profile = job.substr(0, colon), path = job.substr(colon + 1);
    std::string source;
    if (FILE* file = std::fopen(path.c_str(), "rb")) {
      char buffer[65536];
      for (size_t n; (n = std::fread(buffer, 1, sizeof(buffer), file)) > 0;) {
        source.append(buffer, n);
      }
      std::fclose(file);
    }
    ID3DBlob *code = nullptr, *errors = nullptr;
    const HRESULT hr = compile(source.data(), UINT(source.size()), nullptr, nullptr, "main",
                               profile.c_str(), 0, &code, &errors, nullptr);
    if (FAILED(hr)) {
      ++failed;
      std::printf("%s: %08lX\n%s\n", path.c_str(), static_cast<unsigned long>(hr),
                  errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
      continue;
    }
    if (FILE* out = std::fopen((path + ".bin").c_str(), "wb")) {
      std::fwrite(code->GetBufferPointer(), 1, code->GetBufferSize(), out);
      std::fclose(out);
    }
  }
  return failed ? 1 : 0;
}
