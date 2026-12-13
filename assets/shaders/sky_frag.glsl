#version 430

// Based on this paper 
// https://www.scribd.com/document/810641074/hoffman2002
// Tehe \o/

#define maxFloat 3.402823466e+38
#define PI 3.141592

in vec3 viewDir;
in vec2 LocalUV;

out vec4 finalColor;

layout(location=2) uniform vec3 sunDir;

const vec3 up_direction = vec3(0.0, 1.0, 0.0);
const vec3 BETA_RAYLEIGH = vec3(0.05, 0.10, 0.25);
const vec3 BETA_MIE = vec3(0.02);
const float MIE_G = 0.76;
const float ATMOSPHERE_HEIGHT = 1.0;
const vec3 SUN_COLOR = vec3(1.0);
const float SUN_INTENSITY = 15.0;
const float EXPOSURE = 1.0;
const float HORIZON_EPS = 0.05;

const float SUN_PATH_OFFSET = 0.10;
const float TWILIGHT        = 0.25;
const vec3  AMBIENT_COLOR   = vec3(0.015, 0.02, 0.04);

const float GLOW_SPREAD = 0.4;
const float GLOW_INTENSITY = 1.0;

vec2 bodyDiscToUV(vec3 l) {
    return vec2(atan(l.x, l.z) / (PI * 2) + 0.5, asin(clamp(l.y, -1.0, 1.0)) / PI + 0.5);
}

bool bodyDisc(vec3 v, vec3 bodyDir, float angRadius, out vec3 n, out float rim, out float aa) {
    float z = dot(v, bodyDir);

    vec3 ref = abs(bodyDir.y) < 0.999 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 right = normalize(cross(ref, bodyDir));
    vec3 up = cross(bodyDir, right);

    vec2  p = vec2(dot(v, right), dot(v, up)) / (max(z, 1e-4) * tan(angRadius));
    float d = length(p);
    aa = min(fwidth(d), 0.5);

    n = vec3(0);
    rim = d;
    if (z <= 0.0 || d > 1.0 + aa) return false;

    float nz = sqrt(max(1.0 - d * d, 0.0));
    n = right * p.x + up * p.y + bodyDir * nz;
    return true;
}

vec3 sunDisc(vec3 v) {
    vec3 n; float rim, aa;
    float angR = 0.02;
    if (!bodyDisc(v, sunDir, angR, n, rim, aa)) return vec3(0);

    float mu   = sqrt(max(1.0 - rim * rim, 0.0));
    float limb = 1.0 - 0.6 * (1.0 - mu);
    float edge = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, rim);
    return vec3(1.0, 0.95, 0.85) * 20.0 * limb * edge;
}

vec3 sunGlow(vec3 v) {
    float c = max(dot(normalize(v), normalize(sunDir)), 0.0);
    float tight = pow(c, 800.0 / GLOW_SPREAD);
    float wide  = pow(c, 20.0 / GLOW_SPREAD);
    return vec3(1.0, 0.9, 0.7) * (tight * 3.0 + wide * 0.2) * GLOW_INTENSITY;
}

vec3 testPlanet(vec3 v) {
  vec3 n; float rim, aa;
  float angR = 0.02;
  if (!bodyDisc(v, sunDir, angR, n, rim, aa)) return vec3(0);

  vec2 uv = bodyDiscToUV(n);
  return vec3(uv, 0.0);
}

void main() {
  vec3 rayDir = normalize(viewDir);
  vec3 sun = normalize(sunDir);

  float rayUp = dot(rayDir, up_direction);
  float sunUp = dot(sun, up_direction);

  vec3 betaTotal = BETA_RAYLEIGH + BETA_MIE;

  float s = ATMOSPHERE_HEIGHT / max(rayUp, HORIZON_EPS);

  float cosTheta = dot(rayDir, sun);
  float rayleighPhase = 1.0 + cosTheta * cosTheta;
  float g2 = MIE_G * MIE_G;
  float miePhase = (1.0 - g2) / pow(1.0 + g2 - 2.0 * MIE_G * cosTheta, 1.5);
  
  vec3 angular = (3.0 / (16.0 * PI)) * BETA_RAYLEIGH * rayleighPhase + (1.0 / (4.0 * PI)) * BETA_MIE * miePhase;
  vec3 inScatter = angular / betaTotal * (1.0 - exp(-betaTotal * s));

  float sunPath  = ATMOSPHERE_HEIGHT / max(sunUp + SUN_PATH_OFFSET, HORIZON_EPS);
  vec3  sunLight = SUN_COLOR * SUN_INTENSITY * exp(-betaTotal * sunPath);
  float daylight = smoothstep(-TWILIGHT, 0.05, sunUp);

  vec3 color = inScatter * sunLight * daylight + AMBIENT_COLOR * daylight;
  color = 1.0 - exp(-color * EXPOSURE);
  color = pow(color, vec3(1.0 / 2.2));

  float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
  color += (noise - 0.5) / 255.0;

  float mu = max(sunDir.y, 0.02);
  vec3 T = exp(-vec3(0.8, 1.4, 2.6) * 0.35 / mu);
  color += (sunGlow(rayDir)) * T;

  finalColor = vec4(color, 1.0);
}
