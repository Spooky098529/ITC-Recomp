// The scene's test draw (--scene_test_draw, docs/archived_docs/shader-rework.md): a
// quad in clip space, moved by block 0 (updated once a tick), colored by
// block 3 (set once). Checks our draws' path: the packet, the marker, blocks
// kept on the GPU, our pipelines.
#version 450

layout(set = 1, binding = 0) uniform Frame {
  vec4 offset;  // xy: added to the quad's position
} frame;

layout(location = 0) in vec4 position;

void main() {
  gl_Position = vec4(position.xy + frame.offset.xy, 0.0, 1.0);
}
