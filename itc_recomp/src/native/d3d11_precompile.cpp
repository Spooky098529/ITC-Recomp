#include "d3d11_precompile.h"

#if defined(_WIN32)

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "base/flags.h"
#include "base/log.h"
#include "d3d11_shader_list.h"
#include "disk_cache.h"
#include "shader_ports.h"  // before windows.h (its `interface` macro)
#include "gpu/d3d11/backend.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3dcompiler.h>

ITC_FLAG_DECLARE(std::string, renderer);

namespace native {

namespace {

using Defines = gpu::d3d11::Backend::Defines;

struct Entry {
  std::string name;
  std::string profile;
  Defines defines;
};

// A list line: the HLSL's name, the profile, then each define as name=value.
std::string Line(const std::string& name, const char* profile, const Defines& defines) {
  std::string line = name + " " + profile;
  for (const auto& [define, value] : defines) {
    line += " " + define + "=" + value;
  }
  return line;
}

bool Parse(const std::string& line, Entry& entry) {
  std::istringstream in(line);
  if (!(in >> entry.name >> entry.profile)) {
    return false;
  }
  entry.defines.clear();
  std::string word;
  while (in >> word) {
    size_t equals = word.find('=');
    if (equals == std::string::npos) {
      return false;
    }
    entry.defines.emplace_back(word.substr(0, equals), word.substr(equals + 1));
  }
  return true;
}

std::filesystem::path ShaderFolder() {
  std::filesystem::path cache = DiskCacheDirectory();
  return cache.empty() ? cache : cache / "d3d11_shaders";
}

std::filesystem::path ListFile() {
  std::filesystem::path folder = ShaderFolder();
  return folder.empty() ? folder : folder / "list.txt";
}

// The starter list's lines and the cache's.
std::vector<std::string> ListedLines() {
  std::vector<std::string> lines;
  std::istringstream starter(kD3d11StarterList);
  std::string line;
  while (std::getline(starter, line)) {
    if (!line.empty() && line[0] != '#') {
      lines.push_back(line);
    }
  }
  std::ifstream in(ListFile());
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (!line.empty()) {
      lines.push_back(line);
    }
  }
  return lines;
}

// The console window: made only when there's something to compile.
struct Console {
  HANDLE out = nullptr;
  Console() {
    if (AllocConsole()) {
      out = GetStdHandle(STD_OUTPUT_HANDLE);
      SetConsoleTitleA("Import Tuner Challenge: compiling shaders");
    }
  }
  ~Console() {
    if (out) {
      FreeConsole();
    }
  }
  void Write(const std::string& text) {
    if (out) {
      DWORD written = 0;
      WriteConsoleA(out, text.data(), DWORD(text.size()), &written, nullptr);
    }
  }
};

}  // namespace

void PrecompileD3d11Shaders() {
  if (ITC_FLAG(renderer) != "d3d11") {
    return;
  }
  const std::filesystem::path folder = ShaderFolder();
  if (folder.empty()) {
    return;
  }
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  std::unordered_map<std::string, const char*> sources;
  for (const HlslSource& source : HlslSources()) {
    sources.emplace(source.name, source.hlsl);
  }
  // What the cache lacks, each once.
  struct Job {
    const char* hlsl;
    Entry entry;
    std::filesystem::path file;
  };
  std::vector<Job> jobs;
  std::unordered_set<uint64_t> seen;
  size_t listed = 0, unknown = 0;
  for (const std::string& line : ListedLines()) {
    Entry entry;
    if (!Parse(line, entry)) {
      continue;
    }
    auto source = sources.find(entry.name);
    if (source == sources.end() || !source->second) {
      unknown++;  // a shader this build no longer has
      continue;
    }
    const uint64_t key =
        gpu::d3d11::Backend::ShaderKey(source->second, entry.profile.c_str(), entry.defines);
    if (!seen.insert(key).second) {
      continue;
    }
    listed++;
    std::filesystem::path file = folder / std::format("{:016X}.dxbc", key);
    if (!std::filesystem::exists(file, error)) {
      jobs.push_back({source->second, std::move(entry), std::move(file)});
    }
  }
  ITC_LOG_INFO("D3D11 precompile: {} shaders listed, {} not in the cache, {} names this build "
               "doesn't have",
               listed, jobs.size(), unknown);
  if (jobs.empty()) {
    return;
  }
  using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*,
                                     ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**,
                                     ID3DBlob**);
  HMODULE compiler = LoadLibraryA("d3dcompiler_47.dll");
  auto compile =
      compiler ? reinterpret_cast<CompileFn>(GetProcAddress(compiler, "D3DCompile")) : nullptr;
  if (!compile) {
    ITC_LOG_WARN("D3D11 precompile: d3dcompiler_47.dll (D3DCompile) not found");
    return;
  }
  Console console;
  console.Write(std::format(
      "Compiling {} shaders for Direct3D 11 (only after an update or on the first "
      "launch)...\r\n",
      jobs.size()));
  const auto start = std::chrono::steady_clock::now();
  std::atomic<size_t> next{0}, done{0}, failed{0};
  auto work = [&] {
    for (size_t i = next++; i < jobs.size(); i = next++) {
      const Job& job = jobs[i];
      std::vector<D3D_SHADER_MACRO> macros;
      for (const auto& [name, value] : job.entry.defines) {
        macros.push_back({name.c_str(), value.c_str()});
      }
      macros.push_back({nullptr, nullptr});
      ID3DBlob* code = nullptr;
      ID3DBlob* errors = nullptr;
      HRESULT hr = compile(job.hlsl, std::strlen(job.hlsl), nullptr, macros.data(), nullptr,
                           "main", job.entry.profile.c_str(), 0, 0, &code, &errors);
      if (SUCCEEDED(hr) && code) {
        // Written beside, then renamed: a cache file is never half written.
        std::filesystem::path temporary = job.file;
        temporary += std::format(".{}.tmp", GetCurrentThreadId());
        {
          std::ofstream out(temporary, std::ios::binary);
          out.write(static_cast<const char*>(code->GetBufferPointer()),
                    std::streamsize(code->GetBufferSize()));
        }
        std::error_code rename_error;
        std::filesystem::rename(temporary, job.file, rename_error);
        if (rename_error) {
          std::filesystem::remove(temporary, rename_error);
        }
      } else {
        failed++;
        ITC_LOG_WARN("D3D11 precompile: {} didn't compile: {}", job.entry.name,
                     errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
      }
      if (code) {
        code->Release();
      }
      if (errors) {
        errors->Release();
      }
      done++;
    }
  };
  const unsigned threads =
      std::max(1u, std::min(std::thread::hardware_concurrency(), unsigned(jobs.size())));
  std::vector<std::thread> workers;
  for (unsigned t = 0; t < threads; t++) {
    workers.emplace_back(work);
  }
  size_t shown = SIZE_MAX;
  while (done < jobs.size()) {
    if (done != shown) {
      shown = done;
      console.Write(std::format("\r  {} of {}", shown, jobs.size()));
    }
    Sleep(100);
  }
  for (std::thread& worker : workers) {
    worker.join();
  }
  console.Write(std::format("\r  {} of {}\r\n", jobs.size(), jobs.size()));
  const double seconds =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  ITC_LOG_INFO("D3D11 precompile: {} shaders compiled on {} threads in {:.1f} s, {} failed",
               jobs.size(), threads, seconds, failed.load());
}

void ListD3d11Shaders(gpu::d3d11::Backend& backend) {
  const std::filesystem::path file = ListFile();
  if (file.empty()) {
    return;
  }
  struct List {
    std::mutex mutex;
    std::unordered_set<std::string> lines;
    std::unordered_map<const char*, std::string> names;
    std::filesystem::path file;
  };
  static List list;
  list.file = file;
  for (const std::string& line : ListedLines()) {
    list.lines.insert(line);
  }
  for (const HlslSource& source : HlslSources()) {
    if (source.hlsl) {
      list.names.emplace(source.hlsl, source.name);
    }
  }
  backend.SetShaderListener([](const char* hlsl, const char* profile, const Defines& defines) {
    auto name = list.names.find(hlsl);
    if (name == list.names.end()) {
      return;  // the backend's own passes'
    }
    std::string line = Line(name->second, profile, defines);
    std::lock_guard lock(list.mutex);
    if (list.lines.insert(line).second) {
      std::ofstream out(list.file, std::ios::app);
      out << line << "\n";
    }
  });
}

}  // namespace native

#endif
