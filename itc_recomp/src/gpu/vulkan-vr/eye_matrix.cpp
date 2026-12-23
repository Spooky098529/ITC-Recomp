#include "gpu/vulkan-vr/eye_matrix.h"

#include <map>
#include <utility>

namespace gpu::vulkan_vr {

namespace {
enum Op : uint32_t {
  kEntryPoint = 15, kTypeInt = 21, kTypeFloat = 22, kTypeVector = 23, kTypeMatrix = 24,
  kTypeStruct = 30, kTypePointer = 32, kConstant = 43, kFunction = 54, kFunctionEnd = 56,
  kVariable = 59, kLoad = 61, kStore = 62, kAccessChain = 65, kDecorate = 71, kMemberDecorate = 72,
  kMatrixTimesVector = 145, kReturn = 253,
};
constexpr uint32_t kOutput = 3, kPushConstant = 9;            // storage classes
constexpr uint32_t kBlock = 2, kColMajor = 5, kMatrixStride = 7, kBuiltIn = 11, kOffset = 35;
}  // namespace

std::vector<uint32_t> AddEyeMatrix(const uint32_t* words, size_t count) {
  if (count < 5 || words[0] != 0x07230203) {
    return {};
  }
  struct Instruction {
    uint32_t op, size;
    const uint32_t* at;
  };
  std::vector<Instruction> all;
  for (size_t i = 5; i < count;) {
    const uint32_t size = words[i] >> 16;
    if (!size || i + size > count) {
      return {};
    }
    all.push_back({words[i] & 0xFFFF, size, words + i});
    i += size;
  }
  // What's there already: a type may be declared only once.
  uint32_t entry = 0, block_type = 0, member = 0, real = 0, integer = 0, vec4 = 0, mat4 = 0, block = 0,
           to_vec4 = 0, index = 0;
  std::map<uint32_t, uint32_t> output_pointers;  // pointer type -> what to
  std::vector<std::pair<uint32_t, uint32_t>> outputs;  // variable, its pointer type
  for (const Instruction& i : all) {
    const uint32_t* w = i.at;
    switch (i.op) {
      case kEntryPoint: entry = w[2]; break;
      case kMemberDecorate:
        if (i.size >= 5 && w[3] == kBuiltIn && w[4] == 0) block_type = w[1], member = w[2];
        break;
      case kTypeFloat: if (w[2] == 32) real = w[1]; break;
      case kTypeInt: if (w[2] == 32 && w[3] == 1) integer = w[1]; break;
      case kTypeVector: if (w[2] == real && w[3] == 4) vec4 = w[1]; break;
      case kTypeMatrix: if (w[2] == vec4 && w[3] == 4) mat4 = w[1]; break;
      case kTypePointer:
        if (w[2] == kOutput) {
          output_pointers[w[1]] = w[3];
          if (w[3] == vec4) to_vec4 = w[1];
        }
        break;
      case kConstant: if (w[1] == integer && w[3] == member) index = w[2]; break;
      case kVariable: if (w[3] == kOutput) outputs.push_back({w[2], w[1]}); break;
      default: break;
    }
  }
  for (const auto& [variable, type] : outputs) {
    if (block_type && output_pointers[type] == block_type) block = variable;
  }
  if (!entry || !real || !vec4 || !block) {
    return {};
  }
  uint32_t next = words[3];
  std::vector<uint32_t> out(words, words + 5), decorations, types;
  auto put = [](std::vector<uint32_t>& to, uint32_t op, std::initializer_list<uint32_t> operands) {
    to.push_back(uint32_t(operands.size() + 1) << 16 | op);
    to.insert(to.end(), operands);
  };
  if (!integer) put(types, kTypeInt, {integer = next++, 32, 1});
  if (!index) put(types, kConstant, {integer, index = next++, member});
  uint32_t zero = index;
  if (member) put(types, kConstant, {integer, zero = next++, 0});
  if (!mat4) put(types, kTypeMatrix, {mat4 = next++, vec4, 4});
  if (!to_vec4) put(types, kTypePointer, {to_vec4 = next++, kOutput, vec4});
  const uint32_t push = next++, to_push = next++, constants = next++, to_mat4 = next++;
  put(types, kTypeStruct, {push, mat4});
  put(types, kTypePointer, {to_push, kPushConstant, push});
  put(types, kVariable, {to_push, constants, kPushConstant});
  put(types, kTypePointer, {to_mat4, kPushConstant, mat4});
  put(decorations, kDecorate, {push, kBlock});
  put(decorations, kMemberDecorate, {push, 0, kColMajor});
  put(decorations, kMemberDecorate, {push, 0, kOffset, 0});
  put(decorations, kMemberDecorate, {push, 0, kMatrixStride, 16});

  bool decorated = false, typed = false, inside = false;
  for (const Instruction& i : all) {
    // The decorations before the first type, the types before the first function.
    if (!decorated && i.op >= 19 && i.op <= 39) {
      out.insert(out.end(), decorations.begin(), decorations.end());
      decorated = true;
    }
    if (i.op == kFunction) {
      if (!typed) {
        out.insert(out.end(), types.begin(), types.end());
        typed = true;
      }
      inside = i.at[2] == entry;
    }
    if (i.op == kReturn && inside) {
      const uint32_t place = next++, position = next++, from = next++, matrix = next++, moved = next++;
      put(out, kAccessChain, {to_vec4, place, block, index});
      put(out, kLoad, {vec4, position, place});
      put(out, kAccessChain, {to_mat4, from, constants, zero});
      put(out, kLoad, {mat4, matrix, from});
      put(out, kMatrixTimesVector, {vec4, moved, matrix, position});
      put(out, kStore, {place, moved});
    }
    const size_t at = out.size();
    out.insert(out.end(), i.at, i.at + i.size);
    if (i.op == kEntryPoint && words[1] >= 0x00010400) {
      out.push_back(constants);  // (from 1.4 on it names every variable it uses)
      out[at] += 1u << 16;
    }
  }
  out[3] = next;
  return out;
}

}  // namespace gpu::vulkan_vr
