// The graphics library's reference counts (src/native/refcount.cpp).

#pragma once

#include <cstdint>
#include <optional>

namespace refcount {

// sub_822A6738 Resource::AddRef without the recompiler's global lock: adds 1
// to the count at +4 and returns it; at 1, a type 4 object with +0 bit
// 0x40000000 also AddRefs its parent (+24). The vertex shader
// SetVertexShader is binding is left as it is (its count returned).
uint32_t AddRef(uint32_t object);

// sub_822A67B0 Resource::Release's common path, as its entry runs it: the
// count at +4 less 1 when that leaves it above 0 (the new count returned),
// or the count as it is for the rebind skip's object. nullopt (nothing
// written) where the count is 1, the entry's path to 0 (the parent's
// Release, the destroy: guest calls) being the caller's to run, or with
// --refcount_global_lock (the library's own function).
std::optional<uint32_t> TryRelease(uint32_t object);

// The rebind skip's object for the recompiled SetVertexShader (its fallback
// adapter, gone with the graphics library's device on 2026-12-19): AddRef's and Release's overrides
// leave this object's count alone while it's set (0: none). Per thread.
void SetUnchangedShader(uint32_t object);
// Counts SetVertexShader's calls and those binding the shader already bound
// (on this thread), logged every 5 s; `shader` the one bound
// (--log_shader_ref_threads).
void NoteSetVertexShader(bool same, uint32_t shader);

}  // namespace refcount
