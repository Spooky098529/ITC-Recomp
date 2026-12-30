#include "src/files.h"

#include <unistd.h>

#include <cstdio>

namespace server {

namespace {

int Digit(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

}  // namespace

std::string KeyText(const net::Key& key) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string text;
  for (const uint8_t byte : key) {
    text += kDigits[byte >> 4];
    text += kDigits[byte & 15];
  }
  return text;
}

std::optional<net::Key> ReadKey(std::string_view digits) {
  net::Key key{};
  if (digits.size() != kKeyDigits) {
    return std::nullopt;
  }
  for (size_t i = 0; i < key.size(); i++) {
    const int high = Digit(digits[2 * i]);
    const int low = Digit(digits[2 * i + 1]);
    if (high < 0 || low < 0) {
      return std::nullopt;
    }
    key[i] = uint8_t(high << 4 | low);
  }
  return key;
}

std::string Lower(std::string text) {
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') {
      c = char(c - 'A' + 'a');
    }
  }
  return text;
}

bool ReplaceFile(const std::filesystem::path& file, const std::string& text) {
  std::filesystem::path fresh = file;
  fresh += ".new";
  std::FILE* const out = std::fopen(fresh.c_str(), "wb");
  if (out == nullptr) {
    return false;
  }
  bool ok = std::fwrite(text.data(), 1, text.size(), out) == text.size() && std::fflush(out) == 0 &&
            fsync(fileno(out)) == 0;
  ok = std::fclose(out) == 0 && ok;
  std::error_code error;
  if (ok) {
    std::filesystem::rename(fresh, file, error);
    ok = !error;
  }
  if (!ok) {
    std::filesystem::remove(fresh, error);
  }
  return ok;
}

}  // namespace server
