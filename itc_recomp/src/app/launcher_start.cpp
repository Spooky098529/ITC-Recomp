#include "app/launcher_start.h"

#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

namespace app {

#ifdef _WIN32

namespace {

// One argument quoted for a command line, as the C runtime's parser reads it.
std::wstring QuoteArgument(const std::wstring& argument) {
  if (!argument.empty() && argument.find_first_of(L" \t\"") == std::wstring::npos) {
    return argument;
  }
  std::wstring out = L"\"";
  size_t backslashes = 0;
  for (const wchar_t c : argument) {
    if (c == L'\\') {
      backslashes++;
      continue;
    }
    if (c == L'"') {
      out.append(backslashes * 2 + 1, L'\\');
    } else {
      out.append(backslashes, L'\\');
    }
    backslashes = 0;
    out += c;
  }
  out.append(backslashes * 2, L'\\');
  return out + L"\"";
}

}  // namespace

bool StartLauncher(const std::filesystem::path& exe_dir, int, char*[]) {
  const std::wstring launcher = (exe_dir / "itcconfig.exe").wstring();
  if (GetFileAttributesW(launcher.c_str()) == INVALID_FILE_ATTRIBUTES) {
    return false;
  }
  // Our arguments as the system has them (not argv's UTF-8 copies).
  std::wstring command = QuoteArgument(launcher) + L" --";
  int count = 0;
  if (wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count)) {
    for (int i = 1; i < count; i++) {
      command += L" " + QuoteArgument(arguments[i]);
    }
    LocalFree(arguments);
  }
  STARTUPINFOW startup = {};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process = {};
  if (!CreateProcessW(launcher.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                      exe_dir.wstring().c_str(), &startup, &process)) {
    return false;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return true;
}

#else

bool StartLauncher(const std::filesystem::path& exe_dir, int argc, char* argv[]) {
  const std::string launcher = (exe_dir / "itcconfig").string();
  if (access(launcher.c_str(), X_OK) != 0) {
    return false;
  }
  std::vector<char*> args;
  args.push_back(const_cast<char*>(launcher.c_str()));
  args.push_back(const_cast<char*>("--"));
  for (int i = 1; i < argc; i++) {
    args.push_back(argv[i]);
  }
  args.push_back(nullptr);
  execv(launcher.c_str(), args.data());
  return false;
}

#endif

}  // namespace app
