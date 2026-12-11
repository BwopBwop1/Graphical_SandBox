#version 430

#define maxFloat 3.402823466e+38
#define PI 3.141592
#define PRIMARY_STEP_COUNT 16
#define LIGHT_STEP_COUNT 8

in vec3 viewDir;
in vec2 LocalUV;

out vec4 finalColor;

const vec3 top_sky = vec3(0.3, 0.7, 1.0);
const vec3 bottom_sky = vec3(0.4, 0.2, 0.3);

layout(location=2) uniform sampler2D depthTexture;
layout(location=3) uniform vec3 cameraPos;
layout(location=4) uniform vec3 sunDir;

layout(location=5) uniform vec3 planetCenter;
layout(location=6) uniform float atmosphereRadius;
layout(location=7) uniform float planetRadius;

layout(location=8) uniform int numInScatteringPoints;
layout(location=9) uniform int numOpticalDepthPoints;
layout(location=10) uniform float intensity;
layout(location=11) uniform vec3 scatteringCoefficients;
layout(location=12) uniform float ditherStrength;
layout(location=13) uniform float ditherScale;
layout(location=14) uniform float densityFalloff;

// Returns vector (dstToSphere, dstThroughSphere)
// If ray origin is inside sphere, dstToSphere = 0
// If ray misses sphere, dstToSphere = maxValue; dstThroughSphere = 0
vec2 raySphere(vec3 sphereCentre, float sphereRadius, vec3 rayOrigin, vec3 rayDir) {
  vec3 offset = rayOrigin - sphereCentre;
  float a = 1; // Set to dot(rayDir, rayDir) if rayDir might not be normalized
  float b = 2 * dot(offset, rayDir);
  float c = dot (offset, offset) - sphereRadius * sphereRadius;
  float d = b * b - 4 * a * c; // Discriminant from quadratic formula

  // Number of intersections: 0 when d < 0; 1 when d = 0; 2 when d > 0
  if (d > 0) {
    float s = sqrt(d);
    float dstToSphereNear = max(0, (-b - s) / (2 * a));
    float dstToSphereFar = (-b + s) / (2 * a);

    // Ignore intersections that occur behind the ray
    if (dstToSphereFar >= 0) {
      return vec2(dstToSphereNear, dstToSphereFar - dstToSphereNear);
    }
  }
  // Ray did not intersect sphere
  return vec2(maxFloat, 0);
}

float densityAtPoint(vec3 densitySamplePoint) {
  float heightAboveSurface = length(densitySamplePoint - planetCenter) - planetRadius;
  float height01 = heightAboveSurface / (atmosphereRadius - planetRadius);
  return (exp(-height01 * densityFalloff) * (1 - height01));
}

float opticalDepth(vec3 rayOrigin, vec3 rayDir, float rayLength) {
  vec3 densitySamplePoint = rayOrigin;
  float stepSize = rayLength / (numOpticalDepthPoints - 1);
  float opticalDepth = 0.0;

  for (int i = 0; i < numOpticalDepthPoints; i++) {
    float localDensity = densityAtPoint(densitySamplePoint);
    opticalDepth += localDensity * stepSize;
    densitySamplePoint += rayDir * stepSize;
  }

  return opticalDepth;
} 

vec3 calculateLight(vec3 rayOrigin, vec3 rayDir, float rayLength, vec3 orgCol) {
  vec3 inScatterPoint = rayOrigin;
  float stepSize = rayLength / (numInScatteringPoints - 1);
  vec3 inScatterLight = vec3(0.0);
  float viewRayOpticalDepth = 0.0;
  
  for (int i = 0; i < numInScatteringPoints; i++) {
    float sunRayLength = raySphere(planetCenter, atmosphereRadius, inScatterPoint, sunDir).y;
    float sunRayOpticalDepth = opticalDepth(inScatterPoint, sunDir, sunRayLength);
    float viewRayOpticalDepth = opticalDepth(inScatterPoint, -rayDir, stepSize * i);
    vec3 transmittance = exp(-(sunRayOpticalDepth + viewRayOpticalDepth) * scatteringCoefficients);
    float localDensity = densityAtPoint(inScatterPoint);

    inScatterLight += localDensity * transmittance * scatteringCoefficients * stepSize;
    inScatterPoint += rayDir * stepSize;
  }

  float orgColorTransmittance = exp(-viewRayOpticalDepth);

  return orgCol * orgColorTransmittance + inScatterLight;
}

void main() {
  vec3 orgColor = vec3(0.4, 0.4, 1.0);
  
  vec3 rayOrigin = cameraPos;
  vec3 rayDir = normalize(viewDir);

  vec2 hitSphere = raySphere(planetCenter, atmosphereRadius, rayOrigin, rayDir);

  float dstToAtmosphere = hitSphere.x;
  float dstThroughAtmosphere = hitSphere.y;

  vec3 nowColor = vec3(dstThroughAtmosphere / (atmosphereRadius * 2));
  vec3 light = vec3(0.0);
  if (dstThroughAtmosphere > 0) {
    vec3 pointInAtmosphere = rayOrigin + rayDir * dstToAtmosphere;
    light = calculateLight(pointInAtmosphere, rayDir, dstThroughAtmosphere, nowColor);
  }

  finalColor = vec4(vec3(light), 1.0);
  
}
