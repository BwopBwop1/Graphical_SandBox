#include "common.h"

struct SceneState {
  memoryArena arena;
  Camera camera;
  Mesh terrain;

  v2 lookRotation;
  v2 mouseSens;
  
  v3 vel;

  float max_speed;
  float mov_speed;

  Shader litShading;
  int32_t sun_pos_loc;
  int32_t sun_color_loc;
};

static void Entry(common_context *ctx, void **data);
static void Exit(common_context *ctx, void *data);
static void Render(common_context *ctx, void *data);
static void Update(common_context *ctx, void *data);

struct Scene s_TerrainOnly = {
  .EntryFunction = Entry, 
  .ExitFunction = Exit, 
  .RenderFunction = Render, 
  .UpdateFunction = Update
};

v2 randomGradient(int ix, int iy);
float dotGridGradient(int32_t ix, int32_t iy, float x, float y);
float interpolate(float a0, float a1, float w);
float perlin(float x, float y);
float Perlin(int32_t X, int32_t Y, float F, float GS, float A, int32_t OCT);

void move_camera(struct SceneState *state, float dt, float hRot, v3 inDir);

static void Entry(common_context *ctx, void **data) {
  if (*data) {
    printf("Expecting an pointer to a uninitialized void pointer\n");
    return;
  }

  *data = MemAlloc(sizeof(struct SceneState));
  struct SceneState *state = (struct SceneState *)*data;

  state->arena.size = Megabytes(2);
  state->arena.used = 0;
  state->arena.memory = MemAlloc(state->arena.size);

  float chunk_count = 4;
  float chunk_size_in_meters = 8;

  float width = chunk_size_in_meters * chunk_count;
  Mesh terrain = GenMeshPlane(width, width, chunk_count, chunk_count);

  uint32_t count = 0;
  float amplitude = 3.0f;
  for (uint32_t i = 0; i < terrain.vertexCount; i++) {
    float x = terrain.vertices[count];
    float z = terrain.vertices[count + 2];

    float r = Perlin(x, z, 2.0f, 400, 1.0f, 12);

    terrain.vertices[count + 1] = r * amplitude;

    count += (sizeof(float) * 3);
  }

  state->terrain = terrain;

  state->camera.position = (v3){0.0f, 0.0f, -1.2f};
  state->camera.target = (v3){0.0f, 0.0f, 0.0f};

  state->camera.up = (v3){0.0f, 1.0f, 0.0f};
  state->camera.fovy = 60.0f;
  state->camera.projection = CAMERA_PERSPECTIVE;

  state->lookRotation = (v2){0.0f, 0.0f};
  state->mouseSens = (v2){.x = 0.001f, .y = 0.001f};

  state->vel = (v3){0.0f, 0.0f, 0.0f};

  state->max_speed = 25.0f;
  state->mov_speed = 2.0f;

  state->litShading = LoadShader("assets/shaders/basic_lighting_vert.glsl", "assets/shaders/basic_lighting_frag.glsl");
  state->sun_pos_loc = GetShaderLocation(state->litShading, "sunPos");
  state->sun_color_loc = GetShaderLocation(state->litShading, "sunColor");

  SetShaderValue(state->litShading, state->sun_pos_loc, (float[3]){0.0f, 0.71f, 0.71f}, SHADER_UNIFORM_VEC3);
  SetShaderValue(state->litShading, state->sun_color_loc, (float[4]){0.57f, 0.29f, 0.13f, 1.0f}, SHADER_UNIFORM_VEC4);

  DisableCursor();
}

static void Exit(common_context *ctx, void *data) {
  if (!data) {
    return;
  }

  struct SceneState *state = (struct SceneState *)data;
  MemFree(state->arena.memory);
  MemFree(data);

  EnableCursor();
}

static void Render(common_context *ctx, void *data) {
  if (!data) {
    return;
  }

  struct SceneState *state = (struct SceneState *)data;

  ClearBackground(BLACK);

  BeginMode3D(state->camera);

  BeginShaderMode(state->litShading);
  DrawSphere(Vector3Zero(), 0.1f, VIOLET);
  EndShaderMode();

  //DrawMesh(state->terrain, LoadMaterialDefault(), MatrixIdentity());
  EndMode3D();

}

static void Update(common_context *ctx, void *data) {
  if (!data) {
    return;
  }

  struct SceneState *state = (struct SceneState *)data;

  v2 mouseDelta = GetMouseDelta();
  state->lookRotation.x -= mouseDelta.x*state->mouseSens.x;
  state->lookRotation.y += mouseDelta.y*state->mouseSens.y;

  v3 up = (Vector3){0.0f, 1.0f, 0.0f};
  v3 targetOffset = (Vector3){0.0f, 0.0f, -1.0f};

  v3 yaw = Vector3RotateByAxisAngle(targetOffset, up, state->lookRotation.x);

  float maxAngleUp = Vector3Angle(up, yaw);
  maxAngleUp -= 0.001f; 
  if ( -(state->lookRotation.y) > maxAngleUp) { state->lookRotation.y = -maxAngleUp; }

  float maxAngleDown = Vector3Angle(Vector3Negate(up), yaw);
  maxAngleDown *= -1.0f;
  maxAngleDown += 0.001f;
  if ( -(state->lookRotation.y) < maxAngleDown) { state->lookRotation.y = -maxAngleDown; }

  v3 right = Vector3Normalize(Vector3CrossProduct(yaw, up));

  float pitchAngle = -state->lookRotation.y;
  pitchAngle = Clamp(pitchAngle, -PI/2 + 0.0001f, PI/2 - 0.0001f);
  v3 pitch = Vector3RotateByAxisAngle(yaw, right, pitchAngle);

  v3 inDir = (v3){(IsKeyDown(KEY_D) - (IsKeyDown(KEY_A))), 0.0f, (IsKeyDown(KEY_W) - IsKeyDown(KEY_S))};
  
  move_camera(state, ctx->dt, state->lookRotation.x, inDir);

  state->camera.target = Vector3Add(state->camera.position, pitch);

}

v2 randomGradient(int ix, int iy) {
  const uint32_t w = 8 * sizeof(uint32_t);
  const uint32_t s = w / 2;
  uint32_t a = ix, b = iy;

  a *= 3284157443;
  b ^= a << s | a >> w - s;
  b *= 1911520717;

  a ^= b << s | b >> w - s;
  a *= 2048419325;

  uint32_t max = ~(~0u >> 1);
  float random = a * (3.14159265) / max;
  
  v2 v;
  v.x = sin(random);
  v.y = cos(random);

  return v;
}

float dotGridGradient(int32_t ix, int32_t iy, float x, float y) {
  v2 gradient = randomGradient(ix, iy);

  float dx = x - (float)ix;
  float dy = y - (float)iy;

  return Vector2DotProduct(gradient, (v2){dx, dy});
}

float interpolate(float a0, float a1, float w) {
  return (a1 - a0) * (3.0 - w * 2.0) * w * w + a0;
}

float perlin(float x, float y) {
  int32_t x0 = (int32_t)x;
  int32_t y0 = (int32_t)y;
  int32_t x1 = x0 + 1;
  int32_t y1 = y0 + 1;

  float sx = x - (float)x0;
  float sy = y - (float)y0;
  
  float n0 = dotGridGradient(x0, y0, x, y);
  float n1 = dotGridGradient(x1, y0, x, y);
  float ix0 = interpolate(n0, n1, sx);

  n0 = dotGridGradient(x0, y1, x, y);
  n1 = dotGridGradient(x1, y1, x, y);
  float ix1 = interpolate(n0, n1, sx);

  float value = interpolate(ix0, ix1, sy);

  return value;
}

// NOTE: X, Y are global cooridnates, F is start freqency, GS is Grid size, 
// A is amp or contrast, and OCT is the amount of Octaves overlayed.
float Perlin(int32_t X, int32_t Y, float F, float GS, float A, int32_t OCT) {
  float value = 0.0f;

  float freq = F;
  float amp = A;
  float grid_size = GS;

  for (uint32_t l = 0; l < OCT; l++) {
    float x = X * freq / grid_size;
    float y = Y * freq / grid_size;

    value += perlin(x, y) * amp;

    freq *= 2.0f;
    amp /= 2.0f;
  }
  
  value *= 1.4;

  
  if (value > 1.0f) value = 1.0f;
  else if (value < -1.0f) value = -1.0f;

  return value;
}

void move_camera(struct SceneState *state, float dt, float hRot, v3 inDir) {

  v2 input = (v2){inDir.x, -inDir.z};

  v3 front_ = (v3){ sinf(hRot), 0.f, cosf(hRot) };
  v3 right_ = (v3){ cosf(-hRot), 0.f, sinf(-hRot) };

  v3 wishDir = (v3){ input.x*right_.x + input.y*front_.x, 0.0f, input.x*right_.z + input.y*front_.z};

  float friction_co = 0.20f;
  v3 accel = {0};
  accel.x = (wishDir.x * state->mov_speed);
  accel.z = (wishDir.z * state->mov_speed);

  v3 vel = Vector3Add(Vector3Scale(accel, dt), Vector3Add(state->vel, Vector3Scale(state->vel, -friction_co)));

  v3 pos = Vector3Scale(Vector3Scale(accel, 0.5), (dt * dt));
  pos = Vector3Add(pos, Vector3Scale(state->vel, dt));
  pos = Vector3Add(pos, state->camera.position);

  state->camera.position = pos;
  state->vel = vel;

}

