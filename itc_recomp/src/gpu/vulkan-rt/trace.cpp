// The rays' scene on the GPU (docs/ray-tracing.md, step C): a bottom level
// structure (BLAS) a mesh, placed in a few large buffers; the top level (TLAS)
// built every frame from the frame's instances; and --rt_debug's view of it.

#include <algorithm>
#include <cstring>
#include <format>
#include <map>
#include <tuple>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-rt/backend.h"
#include "gpu/vulkan-rt/types.h"
#include "native/generated_rt_debug_frag.h"
#include "native/generated_rt_garage_floor_frag.h"
#include "native/generated_rt_lamp_shadows_frag.h"
#include "native/gpu_memory.h"

namespace gpu {
// A mesh for rays (behind gpu::TraceMesh).
struct TraceMesh {
  std::vector<TraceTriangles> geometries;
  VkAccelerationStructureKHR structure = VK_NULL_HANDLE;
  VkDeviceAddress address = 0;
  uint32_t chunk = 0;
  uint64_t offset = 0, size = 0;
  bool built = false;
};
}  // namespace gpu

namespace gpu::vulkan_rt {

namespace {

constexpr uint64_t kChunkBytes = 32ull << 20;  // the structures' buffers
constexpr uint64_t kScratchBytes = 16ull << 20;
// Triangles whose structures are built a frame, at most (one mesh always is),
// so an area streaming in is spread over a few frames.
constexpr uint64_t kTrianglesPerFrame = 150'000;

struct RawBuffer {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkDeviceAddress address = 0;
  uint64_t size = 0;
  uint8_t* mapped = nullptr;
};

}  // namespace

struct Backend::Trace {
  struct Chunk {
    RawBuffer buffer;
    std::map<uint64_t, uint64_t> free;  // offset -> bytes
  };
  std::vector<Chunk> chunks;
  RawBuffer scratch;
  struct Slot {  // a frame in flight's
    RawBuffer instances, top_buffer;
    RawBuffer tables[2];  // the geometries, the lights
    bool tables_ready = false;
    VkAccelerationStructureKHR top = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    bool ready = false;
  };
  std::vector<Slot> slots;
  std::vector<TraceMesh*> pending;
  struct Retired {
    uint64_t frame;
    TraceMesh* mesh = nullptr;
    RawBuffer buffer;
    VkAccelerationStructureKHR structure = VK_NULL_HANDLE;
  };
  std::vector<Retired> retired;
  uint64_t frame = 0;
  std::vector<VkDescriptorImageInfo> images;  // kept for its memory
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkShaderModule debug_pixel = VK_NULL_HANDLE, shadows_pixel = VK_NULL_HANDLE,
                 floor_pixel = VK_NULL_HANDLE;
  // DrawLampShadows', by the color format, whether there's depth, the samples.
  // (The last: the garage's floor.)
  std::map<std::tuple<VkFormat, bool, VkSampleCountFlagBits, bool>, VkPipeline> shadows_pipelines;
  std::map<std::pair<VkFormat, VkSampleCountFlagBits>, VkPipeline> debug_pipelines;
  uint32_t scratch_alignment = 256;
  uint32_t built = 0, instances = 0;
  uint64_t structure_bytes = 0;
  bool failed = false;
};

namespace {

bool MakeRaw(VkDevice device, const VkPhysicalDeviceMemoryProperties& properties, uint64_t size,
             VkBufferUsageFlags usage, bool host, RawBuffer& out) {
  out = {};
  VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  info.size = size;
  info.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
  if (vk::vkCreateBuffer(device, &info, nullptr, &out.buffer) != VK_SUCCESS) {
    return false;
  }
  VkMemoryRequirements requirements;
  vk::vkGetBufferMemoryRequirements(device, out.buffer, &requirements);
  const VkMemoryPropertyFlags wanted =
      host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
           : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
  VkMemoryAllocateFlagsInfo flags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
  flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.pNext = &flags;
  alloc.allocationSize = requirements.size;
  alloc.memoryTypeIndex = UINT32_MAX;
  for (uint32_t i = 0; i < properties.memoryTypeCount; i++) {
    if ((requirements.memoryTypeBits & (1u << i)) &&
        (properties.memoryTypes[i].propertyFlags & wanted) == wanted) {
      alloc.memoryTypeIndex = i;
      break;
    }
  }
  if (alloc.memoryTypeIndex == UINT32_MAX ||
      vk::vkAllocateMemory(device, &alloc, nullptr, &out.memory) != VK_SUCCESS ||
      vk::vkBindBufferMemory(device, out.buffer, out.memory, 0) != VK_SUCCESS ||
      (host && vk::vkMapMemory(device, out.memory, 0, VK_WHOLE_SIZE, 0,
                               reinterpret_cast<void**>(&out.mapped)) != VK_SUCCESS)) {
    vk::vkDestroyBuffer(device, out.buffer, nullptr);
    if (out.memory) {
      vk::vkFreeMemory(device, out.memory, nullptr);
    }
    out = {};
    return false;
  }
  VkBufferDeviceAddressInfo address{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
  address.buffer = out.buffer;
  out.address = vk::vkGetBufferDeviceAddress(device, &address);
  out.size = size;
  if (!host) {
    native::gpu_memory::Allocated(native::gpu_memory::Kind::kOther, size);
  }
  return true;
}

void FreeRaw(VkDevice device, RawBuffer& b) {
  if (b.buffer) {
    if (!b.mapped) {
      native::gpu_memory::Freed(native::gpu_memory::Kind::kOther, b.size);
    }
    vk::vkDestroyBuffer(device, b.buffer, nullptr);
    vk::vkFreeMemory(device, b.memory, nullptr);
  }
  b = {};
}

VkDeviceAddress AddressOf(VkDevice device, VkBuffer buffer) {
  VkBufferDeviceAddressInfo info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
  info.buffer = buffer;
  return vk::vkGetBufferDeviceAddress(device, &info);
}

uint64_t Aligned(uint64_t value, uint64_t alignment) {
  return (value + alignment - 1) / alignment * alignment;
}

// A geometry without its buffers' addresses (sizes are asked without them).
VkAccelerationStructureGeometryKHR DescribeTriangles(const TraceTriangles& from) {
  VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
  g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
  g.flags = from.opaque ? VK_GEOMETRY_OPAQUE_BIT_KHR : 0;
  VkAccelerationStructureGeometryTrianglesDataKHR& t = g.geometry.triangles;
  t = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR};
  t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
  t.vertexStride = from.vertex_stride;
  t.maxVertex = from.vertices ? from.vertices - 1 : 0;
  t.indexType = from.index_32bit ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16;
  return g;
}

void StructureBarrier(VkCommandBuffer commands, VkPipelineStageFlags to, VkAccessFlags access) {
  VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  barrier.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
  barrier.dstAccessMask = access;
  vk::vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, to, 0,
                           1, &barrier, 0, nullptr, 0, nullptr);
}

constexpr VkAccessFlags kStructureReadWrite = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR |
                                              VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;

}  // namespace

TraceSizes Backend::SizeTriangles(const TraceTriangles* geometries, uint32_t count) const {
  std::vector<VkAccelerationStructureGeometryKHR> list;
  std::vector<uint32_t> triangles;
  for (uint32_t i = 0; i < count; i++) {
    list.push_back(DescribeTriangles(geometries[i]));
    triangles.push_back(geometries[i].triangles);
  }
  VkAccelerationStructureBuildGeometryInfoKHR info{
      VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
  info.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
  info.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
  info.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
  info.geometryCount = count;
  info.pGeometries = list.data();
  VkAccelerationStructureBuildSizesInfoKHR sizes{
      VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
  vk::vkGetAccelerationStructureBuildSizesKHR(
      device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &info, triangles.data(), &sizes);
  return {sizes.accelerationStructureSize, sizes.buildScratchSize};
}

bool Backend::CreateTrace(uint32_t scratch_alignment) {
  trace_ = new Trace;  // for the backend's life, as its other objects
  Trace& t = *trace_;
  t.scratch_alignment = std::max(scratch_alignment, 1u);
  t.slots.resize(frames_.size());
  // The scene, the geometries, the lights, the textures (glsl/rt/scene.glsl).
  constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
  const VkDescriptorSetLayoutBinding bindings[4] = {
      {0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, kStages, nullptr},
      {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kStages, nullptr},
      {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kStages, nullptr},
      {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MaxTraceTextures(),
       kStages, nullptr}};
  // (Update after bind for its higher limits on the number of textures.)
  const VkDescriptorBindingFlags binding_flags[4] = {
      0, 0, 0,
      VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT};
  VkDescriptorSetLayoutBindingFlagsCreateInfo flags_info{
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
  flags_info.bindingCount = 4;
  flags_info.pBindingFlags = binding_flags;
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.pNext = &flags_info;
  set_info.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
  set_info.bindingCount = 4;
  set_info.pBindings = bindings;
  const uint32_t sets = uint32_t(t.slots.size());
  const VkDescriptorPoolSize sizes[3] = {
      {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, sets},
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * sets},
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MaxTraceTextures() * sets}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
  pool_info.maxSets = sets;
  pool_info.poolSizeCount = 3;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &t.set_layout) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &t.pool) != VK_SUCCESS) {
    return false;
  }
  for (Trace::Slot& slot : t.slots) {
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = t.pool;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &t.set_layout;
    if (vk::vkAllocateDescriptorSets(device_, &alloc, &slot.set) != VK_SUCCESS) {
      return false;
    }
  }
  return true;
}

void Backend::ForgetTraceFrame() {
  trace_->slots[frame_index_].ready = false;
  trace_->slots[frame_index_].tables_ready = false;
}

uint64_t Backend::BufferAddress(Buffer* buffer) const {
  return buffer ? AddressOf(device_, Handle(buffer)) : 0;
}

void Backend::SetTraceTables(const TraceTables& tables) {
  Trace& t = *trace_;
  if (t.failed) {
    return;
  }
  // The slot's last frame is done: its set and buffers are free to change.
  Trace::Slot& slot = t.slots[frame_index_];
  const void* from[2] = {tables.geometries, tables.lights};
  const uint64_t bytes[2] = {tables.geometry_bytes, tables.light_bytes};
  for (uint32_t i = 0; i < 2; i++) {
    if (!slot.tables[i].buffer || bytes[i] > slot.tables[i].size) {
      FreeRaw(device_, slot.tables[i]);
      if (!MakeRaw(device_, memory_properties_, std::max<uint64_t>(2 * bytes[i], 64 << 10),
                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true, slot.tables[i])) {
        t.failed = true;
        ITC_LOG_ERROR("native renderer: ray tracing: a table's buffer couldn't be made: no rays "
                      "from now on");
        return;
      }
      VkDescriptorBufferInfo info{slot.tables[i].buffer, 0, VK_WHOLE_SIZE};
      VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      write.dstSet = slot.set;
      write.dstBinding = 1 + i;
      write.descriptorCount = 1;
      write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      write.pBufferInfo = &info;
      vk::vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }
    if (bytes[i]) {
      std::memcpy(slot.tables[i].mapped, from[i], bytes[i]);
    }
  }
  std::vector<VkDescriptorImageInfo>& images = t.images;
  images.clear();
  for (uint32_t i = 0; i < std::min(tables.texture_count, DenoisedTexture()); i++) {
    images.push_back({Handle(tables.textures[i].sampler), Handle(tables.textures[i].view),
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
  }
  if (!images.empty()) {
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = slot.set;
    write.dstBinding = 3;
    write.descriptorCount = uint32_t(images.size());
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = images.data();
    vk::vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
  }
  slot.tables_ready = true;
}

TraceMesh* Backend::CreateTraceMesh(const TraceTriangles* geometries, uint32_t count) {
  auto* mesh = new TraceMesh;
  mesh->geometries.assign(geometries, geometries + count);
  trace_->pending.push_back(mesh);
  return mesh;
}

void Backend::DestroyTraceMesh(TraceMesh* mesh) {
  if (!mesh) {
    return;
  }
  std::erase(trace_->pending, mesh);
  Trace::Retired r;
  r.frame = trace_->frame;
  r.mesh = mesh;
  trace_->retired.push_back(r);
}

bool Backend::TraceMeshReady(const TraceMesh* mesh) const { return mesh && mesh->built; }

void Backend::SetTraceInstances(const TraceInstance* instances, uint32_t count) {
  Trace& t = *trace_;
  Trace::Slot& slot = t.slots[frame_index_];
  slot.ready = false;
  t.frame++;
  // What no frame in flight reads any more.
  for (size_t i = 0; i < t.retired.size();) {
    Trace::Retired& r = t.retired[i];
    if (r.frame + frames_.size() >= t.frame) {
      i++;
      continue;
    }
    if (r.structure) {
      vk::vkDestroyAccelerationStructureKHR(device_, r.structure, nullptr);
    }
    FreeRaw(device_, r.buffer);
    if (r.mesh) {
      if (r.mesh->structure) {
        vk::vkDestroyAccelerationStructureKHR(device_, r.mesh->structure, nullptr);
        t.structure_bytes -= r.mesh->size;
        // Its room back, joined to the free ranges it touches.
        auto& free = t.chunks[r.mesh->chunk].free;
        auto [at, added] = free.emplace(r.mesh->offset, r.mesh->size);
        if (auto next = std::next(at); next != free.end() && at->first + at->second == next->first) {
          at->second += next->second;
          free.erase(next);
        }
        if (at != free.begin()) {
          auto before = std::prev(at);
          if (before->first + before->second == at->first) {
            before->second += at->second;
            free.erase(at);
          }
        }
      }
      delete r.mesh;
    }
    t.retired[i] = t.retired.back();
    t.retired.pop_back();
  }
  if (t.failed) {
    return;
  }
  auto fail = [&t](const char* what) {
    t.failed = true;
    ITC_LOG_ERROR("native renderer: ray tracing: {} couldn't be made: no rays from now on", what);
  };
  auto retire = [&t](RawBuffer& buffer, VkAccelerationStructureKHR structure) {
    Trace::Retired r;
    r.frame = t.frame;
    r.buffer = buffer;
    r.structure = structure;
    t.retired.push_back(r);
    buffer = {};
  };
  const VkCommandBuffer commands = this->commands();

  // The new meshes' structures, up to the frame's share.
  uint64_t triangles = 0, scratch_at = 0;
  size_t taken = 0;
  bool building = false;
  for (; taken < t.pending.size() && triangles < kTrianglesPerFrame; taken++) {
    TraceMesh& mesh = *t.pending[taken];
    const uint32_t geometry_count = uint32_t(mesh.geometries.size());
    const TraceSizes sizes = SizeTriangles(mesh.geometries.data(), geometry_count);
    // Its place: the first free range large enough, else a new buffer.
    const uint64_t bytes = Aligned(std::max<uint64_t>(sizes.structure, 1), 256);
    auto place = [&]() {
      for (uint32_t c = 0; c < t.chunks.size(); c++) {
        for (auto it = t.chunks[c].free.begin(); it != t.chunks[c].free.end(); ++it) {
          if (it->second >= bytes) {
            mesh.chunk = c;
            mesh.offset = it->first;
            const uint64_t left = it->second - bytes;
            t.chunks[c].free.erase(it);
            if (left) {
              t.chunks[c].free.emplace(mesh.offset + bytes, left);
            }
            return true;
          }
        }
      }
      return false;
    };
    if (!place()) {
      Trace::Chunk chunk;
      if (!MakeRaw(device_, memory_properties_, std::max(bytes, kChunkBytes),
                   VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, false, chunk.buffer)) {
        return fail("a buffer for structures");
      }
      chunk.free.emplace(0, chunk.buffer.size);
      t.chunks.push_back(std::move(chunk));
      place();
    }
    mesh.size = bytes;
    VkAccelerationStructureCreateInfoKHR create{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    create.buffer = t.chunks[mesh.chunk].buffer.buffer;
    create.offset = mesh.offset;
    create.size = sizes.structure;
    create.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    if (vk::vkCreateAccelerationStructureKHR(device_, &create, nullptr, &mesh.structure) !=
        VK_SUCCESS) {
      mesh.structure = VK_NULL_HANDLE;
      return fail("a mesh's structure");
    }
    t.structure_bytes += bytes;
    // Its scratch: after the last one's, or from the start once those builds
    // are done.
    const uint64_t scratch = sizes.scratch + t.scratch_alignment;
    if (scratch > t.scratch.size) {
      if (building) {
        StructureBarrier(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                         kStructureReadWrite);
      }
      retire(t.scratch, VK_NULL_HANDLE);
      if (!MakeRaw(device_, memory_properties_, std::max(scratch, kScratchBytes),
                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false, t.scratch)) {
        return fail("the scratch buffer");
      }
      scratch_at = 0;
    }
    if (!building) {
      // The last frame's builds used the same scratch.
      StructureBarrier(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                       kStructureReadWrite);
      building = true;
    }
    if (scratch_at + scratch > t.scratch.size) {
      StructureBarrier(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                       kStructureReadWrite);
      scratch_at = 0;
    }
    std::vector<VkAccelerationStructureGeometryKHR> list;
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
    for (const TraceTriangles& from : mesh.geometries) {
      VkAccelerationStructureGeometryKHR g = DescribeTriangles(from);
      g.geometry.triangles.vertexData.deviceAddress = AddressOf(device_, Handle(from.vertex_buffer));
      g.geometry.triangles.indexData.deviceAddress = AddressOf(device_, Handle(from.index_buffer));
      list.push_back(g);
      VkAccelerationStructureBuildRangeInfoKHR range{};
      range.primitiveCount = from.triangles;
      range.primitiveOffset = from.first_index * (from.index_32bit ? 4 : 2);
      range.firstVertex = from.first_vertex;
      ranges.push_back(range);
      triangles += from.triangles;
    }
    VkAccelerationStructureBuildGeometryInfoKHR build{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    build.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.dstAccelerationStructure = mesh.structure;
    build.geometryCount = geometry_count;
    build.pGeometries = list.data();
    build.scratchData.deviceAddress = Aligned(t.scratch.address + scratch_at, t.scratch_alignment);
    const VkAccelerationStructureBuildRangeInfoKHR* range_list = ranges.data();
    vk::vkCmdBuildAccelerationStructuresKHR(commands, 1, &build, &range_list);
    scratch_at += scratch;
    VkAccelerationStructureDeviceAddressInfoKHR address{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
    address.accelerationStructure = mesh.structure;
    mesh.address = vk::vkGetAccelerationStructureDeviceAddressKHR(device_, &address);
    mesh.built = true;
    t.built++;
  }
  t.pending.erase(t.pending.begin(), t.pending.begin() + ptrdiff_t(taken));

  // The frame's instances, of the meshes built so far.
  const uint64_t instance_bytes = std::max<uint64_t>(count, 1) * sizeof(VkAccelerationStructureInstanceKHR);
  if (instance_bytes > slot.instances.size) {
    FreeRaw(device_, slot.instances);  // the slot's last frame is done
    if (!MakeRaw(device_, memory_properties_, std::max<uint64_t>(2 * instance_bytes, 64 << 10),
                 VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, true,
                 slot.instances)) {
      return fail("the instances' buffer");
    }
  }
  uint32_t used = 0;
  for (uint32_t i = 0; i < count; i++) {
    const TraceInstance& from = instances[i];
    if (!from.mesh || !from.mesh->built) {
      continue;
    }
    VkAccelerationStructureInstanceKHR to{};
    std::memcpy(&to.transform, from.transform, sizeof(to.transform));
    to.instanceCustomIndex = from.custom & 0xFFFFFF;
    to.mask = from.mask;
    to.flags = from.both_sides ? VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR : 0;
    to.accelerationStructureReference = from.mesh->address;
    std::memcpy(slot.instances.mapped + sizeof(to) * used++, &to, sizeof(to));
  }
  t.instances = used;

  // The top level, built anew.
  VkAccelerationStructureGeometryKHR geometry{
      VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
  geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
  geometry.geometry.instances = {
      VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR};
  geometry.geometry.instances.data.deviceAddress = slot.instances.address;
  VkAccelerationStructureBuildGeometryInfoKHR build{
      VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
  build.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
  build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
  build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
  build.geometryCount = 1;
  build.pGeometries = &geometry;
  VkAccelerationStructureBuildSizesInfoKHR sizes{
      VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
  vk::vkGetAccelerationStructureBuildSizesKHR(
      device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, &used, &sizes);
  if (!slot.top || sizes.accelerationStructureSize > slot.top_buffer.size) {
    if (slot.top) {
      vk::vkDestroyAccelerationStructureKHR(device_, slot.top, nullptr);
      slot.top = VK_NULL_HANDLE;
    }
    FreeRaw(device_, slot.top_buffer);
    if (!MakeRaw(device_, memory_properties_,
                 std::max<uint64_t>(2 * sizes.accelerationStructureSize, 256 << 10),
                 VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, false, slot.top_buffer)) {
      return fail("the top level's buffer");
    }
    VkAccelerationStructureCreateInfoKHR create{
        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    create.buffer = slot.top_buffer.buffer;
    create.size = slot.top_buffer.size;
    create.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    if (vk::vkCreateAccelerationStructureKHR(device_, &create, nullptr, &slot.top) != VK_SUCCESS) {
      slot.top = VK_NULL_HANDLE;
      return fail("the top level");
    }
    VkWriteDescriptorSetAccelerationStructureKHR structure{
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
    structure.accelerationStructureCount = 1;
    structure.pAccelerationStructures = &slot.top;
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.pNext = &structure;
    write.dstSet = slot.set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    vk::vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
  }
  const uint64_t scratch = sizes.buildScratchSize + t.scratch_alignment;
  StructureBarrier(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                   kStructureReadWrite);
  if (scratch > t.scratch.size) {
    retire(t.scratch, VK_NULL_HANDLE);
    if (!MakeRaw(device_, memory_properties_, std::max(scratch, kScratchBytes),
                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false, t.scratch)) {
      return fail("the scratch buffer");
    }
  }
  build.dstAccelerationStructure = slot.top;
  build.scratchData.deviceAddress = Aligned(t.scratch.address, t.scratch_alignment);
  VkAccelerationStructureBuildRangeInfoKHR range{};
  range.primitiveCount = used;
  const VkAccelerationStructureBuildRangeInfoKHR* ranges = &range;
  vk::vkCmdBuildAccelerationStructuresKHR(commands, 1, &build, &ranges);
  StructureBarrier(commands,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
  slot.ready = slot.tables_ready;
}

VkDescriptorSetLayout Backend::TraceSetLayout() const { return trace_->set_layout; }

VkDescriptorSet Backend::TraceSet() const { return trace_->slots[frame_index_].set; }

bool Backend::RaysReady() const { return trace_->slots[frame_index_].ready; }

void Backend::SetRayConstants(const void* data, uint32_t bytes) {
  vk::vkCmdPushConstants(commands(), bound_pipeline_->layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         std::min(bytes, 16u), data);
}

std::string Backend::DescribeTrace() const {
  const Trace& t = *trace_;
  return std::format("{} instances in the last frame, {} structures built so far ({} waiting), "
                     "{:.1f} MB of them in {} buffers",
                     t.instances, t.built, t.pending.size(), double(t.structure_bytes) / 1e6,
                     t.chunks.size());
}

// The camera views' (the debug view, the lamps' shadows) layout and shaders.
bool Backend::MakeViewLayout() {
  Trace& t = *trace_;
  if (t.layout) {
    return true;
  }
  VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 112};
  VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  info.setLayoutCount = 1;
  info.pSetLayouts = &t.set_layout;
  info.pushConstantRangeCount = 1;
  info.pPushConstantRanges = &push;
  auto shader = [&](const uint32_t* code, size_t bytes, VkShaderModule& to) {
    VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module.codeSize = bytes;
    module.pCode = code;
    return to || vk::vkCreateShaderModule(device_, &module, nullptr, &to) == VK_SUCCESS;
  };
  if (!shader(k_rt_debug_frag, sizeof(k_rt_debug_frag), t.debug_pixel) ||
      !shader(k_rt_lamp_shadows_frag, sizeof(k_rt_lamp_shadows_frag), t.shadows_pixel) ||
      !shader(k_rt_garage_floor_frag, sizeof(k_rt_garage_floor_frag), t.floor_pixel) ||
      vk::vkCreatePipelineLayout(device_, &info, nullptr, &t.layout) != VK_SUCCESS) {
    t.layout = VK_NULL_HANDLE;
    return false;
  }
  return true;
}

// The full-screen triangle, its pipeline and set bound: a camera's constants
// and three numbers of the shader's.
void Backend::DrawView(const Rect& area, const TraceView& view, int32_t first, int32_t second,
                       int32_t third) {
  struct {
    float to_world[16], eye[4], area[4];
    int32_t numbers[4];
  } constants{};
  static_assert(sizeof(constants) == 112);
  std::memcpy(constants.to_world, view.to_world, sizeof(constants.to_world));
  std::memcpy(constants.eye, view.eye, sizeof(view.eye));
  constants.area[0] = float(area.x);
  constants.area[1] = float(area.y);
  constants.area[2] = float(area.width);
  constants.area[3] = float(area.height);
  constants.numbers[0] = first;
  constants.numbers[1] = second;
  constants.numbers[2] = third;
  const VkCommandBuffer commands = this->commands();
  vk::vkCmdPushConstants(commands, trace_->layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof(constants), &constants);
  vk::vkCmdDraw(commands, 3, 1, 0, 0);
}

bool Backend::DrawLampShadows(const TraceView& view, Format color, bool depth, uint32_t samples,
                              const Rect& area) {
  Trace& t = *trace_;
  const Trace::Slot& slot = t.slots[frame_index_];
  if (!slot.ready || !MakeViewLayout()) {
    return false;
  }
  const VkFormat format = vk_types::Format(color);
  const auto count = VkSampleCountFlagBits(samples);
  auto [it, added] = t.shadows_pipelines.try_emplace({format, depth, count, view.garage_floor}, VK_NULL_HANDLE);
  if (added) {
    compiles_.Add(
        [this, pixel = view.garage_floor ? t.floor_pixel : t.shadows_pixel, layout = t.layout, format,
         count, depth, floor = view.garage_floor] {
          return MakeFullscreenPipeline(
              pixel, layout, format, count,
              depth ? vk_types::Format(Format::kD32Float) : VK_FORMAT_UNDEFINED, true, floor);
        },
        [&pipeline = it->second](VkPipeline made) {
          pipeline = made;
          if (!made) {
            ITC_LOG_ERROR("native renderer: ray tracing: the lamps' shadows' pipeline couldn't be made");
          }
        });
  }
  if (!it->second) {
    return false;
  }
  const VkCommandBuffer commands = this->commands();
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, it->second);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, t.layout, 0, 1, &slot.set,
                              0, nullptr);
  DrawView(area, view, view.cars_first, view.cars, view.shadows ? 1 : 0);
  ForgetOwnPass();
  return true;
}

bool Backend::DrawTraceView(Image* target_image, const Rect& area, const TraceView& view) {
  Trace& t = *trace_;
  const Trace::Slot& slot = t.slots[frame_index_];
  if (!slot.ready) {
    return false;
  }
  if (!MakeViewLayout()) {
    return false;
  }
  ImageObject& target = Object(target_image);
  const VkSampleCountFlagBits samples = VkSampleCountFlagBits(target.desc.samples);
  auto [it, added] = t.debug_pipelines.try_emplace({target.format, samples}, VK_NULL_HANDLE);
  if (added) {
    it->second = MakeFullscreenPipeline(t.debug_pixel, t.layout, target.format, samples);
    if (!it->second) {
      ITC_LOG_ERROR("native renderer: --rt_debug: its pipeline couldn't be made");
    }
  }
  if (!it->second) {
    return false;
  }
  PassTarget pass_target;
  pass_target.image = target_image;
  BeginPass(pass_target, {}, area);
  const VkCommandBuffer commands = this->commands();
  SetViewport({float(area.x), float(area.y), float(area.width), float(area.height), 0.0f, 1.0f});
  SetScissor(area);
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, it->second);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, t.layout, 0, 1, &slot.set,
                              0, nullptr);
  DrawView(area, view, view.mode, view.shaded ? 1 : 0, 0);
  EndPass();
  ForgetOwnPass();
  return true;
}

}  // namespace gpu::vulkan_rt
