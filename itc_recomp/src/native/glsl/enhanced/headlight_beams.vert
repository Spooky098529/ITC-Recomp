#version 460
// The whole view, once a headlight.
layout(location = 0) flat out uint lamp;
void main() {
  lamp = gl_InstanceIndex;
  gl_Position = vec4(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0, 0.0, 1.0);
}
