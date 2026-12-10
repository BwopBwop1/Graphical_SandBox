#version 430

in vec3 viewDir;

out vec4 finalColor;

const vec3 top_sky = vec3(0.3, 0.7, 1.0);
const vec3 bottom_sky = vec3(0.4, 0.2, 0.3);

layout(location=2) uniform vec3 sunPos;

float rayIntersectSphereSoft(vec3 ro, vec3 rd, float rad) {
  float b = dot(ro, rd);
  float c = dot(ro, ro) - rad * rad;

  if (c > 0.0f && b > 0.0) return 0.0;
  float discr = b * b - c;

  float softness = rad * rad;
  float hit = smoothstep(-softness, softness, discr);

  return hit;
}

float rayIntersectSphere(vec3 ro, vec3 rd, float rad) {
  float b = dot(ro, rd);
  float c = dot(ro, ro) - rad * rad;

  if (c > 0.0f && b > 0.0) return 0.0;
  float discr = b * b - c;

  float softness = fwidth(discr);
  float hit = smoothstep(-softness, softness, discr);

  return hit;
}

vec3 intersectLinePlane(vec3 linePoint, vec3 lineVec, vec3 planePoint, vec3 planeNormal) {
    float t = dot(planeNormal, (planePoint - linePoint)) / dot(planeNormal, lineVec);
    return linePoint + t * lineVec;
}

void main() {
  float height = viewDir.y;
  float skyFactor = height * 0.5 + 0.5;
  vec3 skyColor = mix(bottom_sky, top_sky, skyFactor);
  skyColor = mix(vec3(0.0, 0.0, 0.0), skyColor, skyFactor - 0.2);

  skyColor = mix(skyColor, vec3(0.9, 0.4, 0.3), rayIntersectSphereSoft(viewDir, -sunPos, 0.02));
  skyColor = mix(skyColor, vec3(1.0, 0.4, 0.3), rayIntersectSphere(viewDir, -sunPos, 0.01));
  

  finalColor = vec4(skyColor, 1.0);
}
