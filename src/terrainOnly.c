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
  Material terrainMat;
};

static void Entry(common_context *ctx, void **data);
static void Exit(common_context *ctx, void *data);
static void Render(common_context *ctx, void *data);
static void Update(common_context *ctx, void *data);

struct Scene s_terrainOnly = {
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
Mesh genMeshPlane(float width, float length, int resX, int resZ, float *hValue, uint32_t hCount);
float *genHeightValues(int32_t resX, int32_t resZ, float amp, int32_t *count);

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

  int32_t count = 0;
  float *values = genHeightValues(16, 16, 5, &count);
  Mesh terrain = genMeshPlane(8, 8, 16, 16, values, count);
  //Mesh terrain = GenMeshPlane(8, 8, 16, 16);
  RL_FREE(values);

  state->terrain = terrain;

  state->camera.position = (v3){0.0f, 2.0f, -1.2f};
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

  state->terrainMat = LoadMaterialDefault();
  state->terrainMat.shader = state->litShading;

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
    DrawMesh(state->terrain, state->terrainMat, MatrixIdentity());
  EndShaderMode();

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

