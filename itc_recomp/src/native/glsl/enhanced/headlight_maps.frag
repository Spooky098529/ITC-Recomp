#version 460
// The course in a headlight's map: not the road, nor what lies flat on it. The light only grazes
// them, so they'd shadow themselves, and the markings are sheets over the road.
layout(location = 0) in vec3 v_from;
void main() {
  vec3 normal = cross(dFdx(v_from), dFdy(v_from));
  if (normal.y * normal.y > 0.5 * dot(normal, normal)) discard;
}
