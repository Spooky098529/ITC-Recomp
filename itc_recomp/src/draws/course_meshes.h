// The course's vertex data as our meshes (docs/shader-rework.md, step 3):
// each merged shape copy (scenery_lists/batches.h, ShapeCopy) made a mesh in
// course.h's vertex layout, host order, at the model's load; its indices
// every material's triangles, then a region a segment for its groups'
// indices (written when the groups are made). The layer words and texture
// offsets each vertex carries are written when a group is made or its
// offsets move (batches.cpp, WriteLayerWords and FinishGroups).
//
// Threads: models load on the archive's loader thread, while MakeMesh
// writes the main thread's packet, so Queue and Release only queue, and
// Flush (main thread) makes and destroys the meshes.

#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace draws::course_meshes {

// Whether the course's meshes are made (off: nothing is queued or sent).
bool Enabled();

// A shape copy's mesh. Main thread after Flush.
struct ShapeMesh {
  uint32_t mesh = 0;           // MakeMesh's number (0: not made yet, or dropped)
  uint32_t vertex_count = 0;
  bool released = false;
  bool keep_vertices = true;  // false once DropVertices ran
  // The vertices as sent, for rewriting a material's range with its layer
  // words (UpdateMesh replaces whole bytes); dropped when the plan's copies
  // freeze (no layer words are written after).
  std::vector<uint8_t> vertices;
  ~ShapeMesh();  // keeps --log_memory_use's count of the CPU copies
};

// A draw's range in a mesh.
struct Range {
  uint32_t mesh = 0;
  uint32_t first_index = 0, index_count = 0;
  int32_t base_vertex = 0;
};

// One of the merged copy's streams as Build copied it: `count` vertices of
// `stride` bytes (stream 0's with the layer words after its 360 elements),
// in the 360's byte order with its fetch constant's endian mode.
struct Stream {
  const uint8_t* bytes = nullptr;
  uint32_t stride = 0;
  uint32_t endian = 0;
};

// The copy's vertices in course.h's layout (vertex::kStride each), read by
// the shape's vertex declaration (a guest D3D declaration object); false if
// an element it needs has a format it doesn't take (the shape gets no
// mesh). Layers and offsets are left zero.
bool ConvertVertices(uint32_t declaration, const Stream streams[3], uint32_t stream_count,
                     uint32_t count, std::vector<uint8_t>& out);

// Any thread: the mesh to be made at the next Flush.
void Queue(const std::shared_ptr<ShapeMesh>& mesh, std::vector<uint8_t> vertices,
           std::vector<uint32_t> indices);
// Any thread: the mesh dropped at the next Flush (destroyed if made).
void Release(const std::shared_ptr<ShapeMesh>& mesh);
// Main thread: the queued meshes made and the released ones destroyed
// (cheap when nothing is queued).
void Flush();

// Main thread: vertices [first, first + count) given their layers (stages 0
// and 1's) and their c9-c12 x and y (float words), in the CPU copy and the
// mesh; nothing once the copy is dropped.
void WriteLayers(ShapeMesh& mesh, uint32_t first, uint32_t count, const uint32_t layers[2],
                 const uint32_t offsets[8]);
// Main thread: indices written from index `first` on (a segment's region).
void WriteIndices(ShapeMesh& mesh, uint32_t first, std::span<const uint32_t> indices);
// Main thread, --log_memory_use: a rewrite of `vertices` vertices' words
// for scrolling offsets (counted apart), and once a frame, the counts logged
// every 5 s.
void CountScrollRewrite(uint32_t vertices);
void FrameStats();
// Main thread: the CPU copy dropped (the plan's copies frozen).
void DropVertices(ShapeMesh& mesh);

}  // namespace draws::course_meshes
