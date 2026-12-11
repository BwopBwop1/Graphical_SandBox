#version 430

layout(location=0) in vec3 vertexPosition;

out vec3 viewDir;
out vec2 LocalUV;

layout (location=0) uniform mat4 invProj;
layout (location=1) uniform mat4 invView;

void main() {

  LocalUV = vertexPosition.xy;

  vec4 viewPos = invProj * vec4(vertexPosition.xy, 1.0, 1.0);
  viewPos /= viewPos.w;

  vec3 worldPos = (invView * vec4(viewPos.xyz, 0.0)).xyz;
  viewDir = normalize(worldPos);

  gl_Position = vec4(vertexPosition, 1.0);
}
