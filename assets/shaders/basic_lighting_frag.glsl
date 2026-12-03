#version 430

// NOTE: Because this is trying to replicate raylib's default shader
// so it can plug and play with the vertex shader these names 
// have to be specific.

in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;

uniform sampler2D texture0;
uniform vec4 colDiffuse;

out vec4 finalColor;

uniform vec3 sunPos;
uniform vec4 sunColor;

void main() {

  float lightDot = max(dot(sunPos, fragNormal), 0.0);

  vec4 texelColor = texture(texture0, fragTexCoord);
  vec4 baseColor = texelColor*colDiffuse*fragColor;
  finalColor = baseColor * (sunColor * (lightDot + 0.2));
  finalColor.a = 1.0f;
}
