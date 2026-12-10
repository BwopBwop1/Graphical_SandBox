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

// Credits: Raylib
Mesh genMeshPlane(float width, float length, int resX, int resZ, float *hValue, uint32_t hCount) {
  Mesh mesh = { 0 };

  resX++;
  resZ++;

  int32_t vertexCount = resX*resZ;

  v3 *vertices = (v3 *)RL_CALLOC(vertexCount, sizeof(v3));
  for (int32_t z = 0; z < resZ; z++) {
    // [-length/2, length/2]
    float zPos = ((float)z/(resZ - 1) - 0.5f)*length;
    for (int32_t x = 0; x < resX; x++) {
      // [-width/2, width/2]
      float xPos = ((float)x/(resX - 1) - 0.5f)*width;

      if (hCount == vertexCount && hValue) {
        vertices[x + z*resX] = (v3){ xPos, *hValue++, zPos };
      } else {
        vertices[x + z*resX] = (v3){ xPos, 0.0f, zPos };
      }
    }
  }

  // TexCoords definition
  v2 *texcoords = (v2 *)RL_CALLOC(vertexCount, sizeof(v2));
  for (int32_t v = 0; v < resZ; v++) {
    for (int32_t u = 0; u < resX; u++) {
      texcoords[u + v*resX] = (v2){ (float)u/(resX - 1), (float)v/(resZ - 1) };
    }
  }

  // Triangles definition (indices)
  int32_t numFaces = (resX - 1)*(resZ - 1);
  int32_t *triangles = (int32_t *)RL_CALLOC(numFaces*6, sizeof(int32_t));
  int32_t t = 0;
  for (int32_t face = 0; face < numFaces; face++) {
    // Retrieve lower left corner from face ind
    int32_t i = face + face/(resX - 1);

    triangles[t++] = i + resX;
    triangles[t++] = i + 1;
    triangles[t++] = i;

    triangles[t++] = i + resX;
    triangles[t++] = i + resX + 1;
    triangles[t++] = i + 1;
  }

  // Calculate Normals Per Triangle (no hValue should result in an up vector)
  v3 *normals = (v3 *)RL_CALLOC(vertexCount, sizeof(Vector3));
  for (int32_t i = 0; i < numFaces * 6; i += 3) {
    int32_t i1 = triangles[i];
    int32_t i2 = triangles[i + 1];
    int32_t i3 = triangles[i + 2];

    v3 p1 = vertices[i1];
    v3 p2 = vertices[i2];
    v3 p3 = vertices[i3];

    v3 e1 = Vector3Subtract(p2, p1);
    Vector3 e2 = Vector3Subtract(p3, p1);

    v3 normal = Vector3CrossProduct(e1, e2);
    normal = Vector3Normalize(normal);

    normals[i1] = normal;
    normals[i2] = normal;
    normals[i3] = normal;
  }

  mesh.vertexCount = vertexCount;
  mesh.triangleCount = numFaces*2;
  mesh.vertices = (float *)RL_CALLOC(mesh.vertexCount*3, sizeof(float));
  mesh.texcoords = (float *)RL_CALLOC(mesh.vertexCount*2, sizeof(float));
  mesh.normals = (float *)RL_CALLOC(mesh.vertexCount*3, sizeof(float));
  mesh.indices = (unsigned short *)RL_CALLOC(mesh.triangleCount*3, sizeof(unsigned short));

  // Mesh vertices position array
  for (int32_t i = 0; i < mesh.vertexCount; i++) {
    mesh.vertices[3*i] = vertices[i].x;
    mesh.vertices[3*i + 1] = vertices[i].y;
    mesh.vertices[3*i + 2] = vertices[i].z;
  }

  // Mesh texcoords array
  for (int32_t i = 0; i < mesh.vertexCount; i++) {
    mesh.texcoords[2*i] = texcoords[i].x;
    mesh.texcoords[2*i + 1] = texcoords[i].y;
  }

  // Mesh normals array
  for (int32_t i = 0; i < mesh.vertexCount; i++) {
    mesh.normals[3*i] = normals[i].x;
    mesh.normals[3*i + 1] = normals[i].y;
    mesh.normals[3*i + 2] = normals[i].z;
  }

  // Mesh indices array initialization
  for (int32_t i = 0; i < mesh.triangleCount*3; i++) {
    mesh.indices[i] = triangles[i]; 
  }

  RL_FREE(vertices);
  RL_FREE(normals);
  RL_FREE(texcoords);
  RL_FREE(triangles);

  UploadMesh(&mesh, false);
  return mesh;
}

float *genHeightValues(int32_t resX, int32_t resZ, float amp, int32_t *count) {
  resX++;
  resZ++;

  int32_t vertexCount = resX*resZ;
  float *result = (float *)RL_CALLOC(vertexCount, sizeof(float));
  *count = vertexCount;

  for (uint32_t i = 0; i < vertexCount; i++) {
    int32_t x = i % resX;
    int32_t y = i / resX;

    float r = Perlin(x, y, 2.0f, 400, 1.0f, 12) * amp;

    result[i] = r;
  }

  return result;
}
