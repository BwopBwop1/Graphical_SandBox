
#include "common.h"

struct SceneState {
  memoryArena arena;
  Camera camera;

  Shader skyShader;

  int32_t screenRect_VAO;

  v2 lookRotation;
  v2 mouseSens;
  v3 sunDir;
  float sunAngle;
};

static void Entry(common_context *ctx, void **data);
static void Exit(common_context *ctx, void *data);
static void Render(common_context *ctx, void *data);
static void Update(common_context *ctx, void *data);

struct Scene s_skyOnly = {
  .EntryFunction = Entry, 
  .ExitFunction = Exit, 
  .RenderFunction = Render, 
  .UpdateFunction = Update
};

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

  state->camera.position = (v3){0.0f, 20.1f, 0.f};
  state->camera.target = (v3){0.0f, 0.0f, 0.0f};

  state->camera.up = (v3){0.0f, 1.0f, 0.0f};
  state->camera.fovy = 60.0f;
  state->camera.projection = CAMERA_PERSPECTIVE;

  // Duplicating vertices because an indice buffer is my enemy
  uint32_t verticesCount = 6;
  float *vertices = (float *)pushSize(&state->arena, sizeof(float) * 2 * verticesCount);

  vertices[0] = -1.0f; vertices[1] = -1.0f;
  vertices[2] = 1.0f;  vertices[3] = 1.0f;
  vertices[4] = -1.0f; vertices[5] = 1.0f;

  vertices[6] = -1.0f; vertices[7] = -1.0f; 
  vertices[8] = 1.0f;  vertices[9] = -1.0f; 
  vertices[10] = 1.0f; vertices[11] = 1.0f;

  state->screenRect_VAO = rlLoadVertexArray();
  rlEnableVertexArray(state->screenRect_VAO);

  rlLoadVertexBuffer(vertices, sizeof(float) * 2 * verticesCount, false); rlSetVertexAttribute(0, 2, RL_FLOAT, false, 0, 0);
  rlEnableVertexAttribute(0);

  state->skyShader = LoadShader("assets/shaders/sky_vert.glsl", "assets/shaders/sky_frag.glsl");

  state->lookRotation = (v2){0.0f, 0.0f};
  state->mouseSens = (v2){.x = 0.001f, .y = 0.001f};
  state->sunDir = Vector3Normalize((v3){0.0f, 1.0f, 1.0f});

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


  BeginMode3D(state->camera);

  ClearBackground(BLACK);

  rlEnableShader(state->skyShader.id);

  Matrix view = GetCameraMatrix(state->camera);
  Matrix proj = rlGetMatrixProjection();

  SetShaderValueMatrix(state->skyShader, 0, MatrixInvert(proj));
  SetShaderValueMatrix(state->skyShader, 1, MatrixInvert(view));

  rlSetUniform(2, &state->sunDir, SHADER_UNIFORM_VEC3, 1);

  rlEnableVertexArray(state->screenRect_VAO);
  rlDisableDepthMask();

  rlDrawVertexArray(0, 6);
  
  rlEnableDepthMask();
  rlDisableVertexArray();
  rlDisableShader();

  EndMode3D();

}

static void Update(common_context *ctx, void *data) {
  if (!data) {
    return;
  }

  struct SceneState *state = (struct SceneState *)data;

  state->sunDir = Vector3Normalize((v3){cosf(state->sunAngle), sinf(state->sunAngle), 0.0f});
  if (IsKeyDown(KEY_RIGHT)) state->sunAngle += 0.5f * ctx->dt;
  if (IsKeyDown(KEY_LEFT))  state->sunAngle -= 0.5f * ctx->dt;

  v2 mouseDelta = GetMouseDelta();
  state->lookRotation.x -= mouseDelta.x*state->mouseSens.x;
  state->lookRotation.y += mouseDelta.y*state->mouseSens.y;

  v3 up = (Vector3){0.0f, 1.0f, 0.0f};
  v3 targetOffset = (Vector3){0.0f, 0.0f, 1.0f};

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

  state->camera.target = Vector3Add(state->camera.position, pitch);
}
