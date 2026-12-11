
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
  v3 planetCenter;
  
  float atmosphereRadius;
  float planetRadius;
  int32_t numInScatteringPoints;
  int32_t numOpticalDepthPoints;
  float intensity;

  v3 scatteringCoefficients;
  float ditherStrength;
  float ditherScale;
  float densityFalloff;

  RenderTexture2D framebuffer;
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
  state->planetCenter = Vector3Zero();
  state->atmosphereRadius = 24.0f;
  state->planetRadius = 20.0f;

  state->numInScatteringPoints = 10;
  state->numOpticalDepthPoints = 10;
  state->intensity = 2.0;
  float scatteringStrength = 1.2f;
  state->scatteringCoefficients.x = powf(400.0f / 700.0f, 4) * scatteringStrength;
  state->scatteringCoefficients.y = powf(400.0f / 510.0f, 4) * scatteringStrength;
  state->scatteringCoefficients.z = powf(400.0f / 440.0f, 4) * scatteringStrength;
  state->ditherStrength = 4.0f;
  state->ditherScale = 2.0f;
  state->densityFalloff = 7.0f;

  RenderTexture2D t = {0};
  t.id = rlLoadFramebuffer();
  if (t.id > 0) {
    rlEnableFramebuffer(t.id);

    t.texture.id = rlLoadTexture(0, GetScreenWidth(), GetScreenHeight(), PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    t.texture.width = GetScreenWidth();
    t.texture.height = GetScreenHeight();
    t.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    t.texture.mipmaps = 1;

    t.depth.id = rlLoadTextureDepth(GetScreenWidth(), GetScreenHeight(), false);
    t.depth.width = GetScreenWidth();
    t.depth.height = GetScreenHeight();
    t.depth.format = 19;
    t.depth.mipmaps = 1;

    rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);

    if (rlFramebufferComplete(t.id)) {
      TraceLog(LOG_INFO, "Working");
    }

    rlDisableFramebuffer();
  }

  state->framebuffer = t;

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

  DrawSphere(Vector3Zero(), state->planetRadius, VIOLET);



  rlEnableShader(state->skyShader.id);

  Matrix view = GetCameraMatrix(state->camera);
  Matrix proj = rlGetMatrixProjection();

  SetShaderValueMatrix(state->skyShader, 0, MatrixInvert(proj));
  SetShaderValueMatrix(state->skyShader, 1, MatrixInvert(view));

  rlSetUniform(2, &state->framebuffer.depth.id, SHADER_UNIFORM_SAMPLER2D, 1);
  rlSetUniform(3, &state->camera.position, SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(4, &state->sunDir, SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(5, &state->planetCenter, SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(6, &state->atmosphereRadius, SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform(7, &state->planetRadius, SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform(8, &state->numInScatteringPoints, SHADER_UNIFORM_INT, 1);
  rlSetUniform(9, &state->numOpticalDepthPoints, SHADER_UNIFORM_INT, 1);
  rlSetUniform(10, &state->intensity, SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(11, &state->scatteringCoefficients, SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(12, &state->ditherStrength, SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform(13, &state->ditherScale, SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform(14, &state->densityFalloff, SHADER_UNIFORM_FLOAT, 1);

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
