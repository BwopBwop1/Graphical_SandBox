#include "common.h"

typedef struct grass_chunk {
  int32_t gpuposID;
  int32_t gpudisplacementID;
} grass_chunk;
typedef struct grass_list {
 int32_t chunk_size;
 int32_t chunk_count;
 int32_t side_length;
 grass_chunk *chunks;
} grass_list;

struct SceneState {
  memoryArena arena;
  Camera camera;

  v2 lookRot;
  v2 mouseSens;
  v3 sunDir;
  float sunAngle;

  Texture2D heightTex;
  Image heightBuf;

  grass_list glist;
  // Maybe a structure to describe drawing objects? \o/
  int32_t screenRect_VAO;

  Shader sky_shader;
  Shader lit_shader;
  Shader grassLOD0_shader;
  Shader grassLOD1_shader;
  uint32_t grass_compute;

  Mesh terrain;
  Material terrainMat;

  int32_t grassLOD0VAO;
  int32_t grassLOD0_vert_count;

  int32_t grassLOD1VAO;
  int32_t grassLOD1_vert_count;

  int32_t num_of_particles;
};

static void Entry(common_context *ctx, void **data);
static void Exit(common_context *ctx, void *data);
static void Render(common_context *ctx, void *data);
static void Update(common_context *ctx, void *data);

void GetVerticeRange(v2 *x, v2 *y, v2 *z, float *vertices, uint32_t count);
v2 randomGradient(int ix, int iy);
float dotGridGradient(int32_t ix, int32_t iy, float x, float y);
float interpolate(float a0, float a1, float w);
float perlin(float x, float y);
float Perlin(int32_t X, int32_t Y, float F, float GS, float A, int32_t OCT);
Mesh genMeshPlane(float width, float length, int resX, int resZ, float *hValue, uint32_t hCount);
float *genHeightValues(int32_t resX, int32_t resZ, float amp, float offset, int32_t *count);
void rotateCamera(v3 *cameraTarget, v3 *cameraPosition, v2 *lookRot, v2 *mouseSens);
void drawSkyShader(Shader sky_shader, v3 sunDir, int32_t screenRect_VAO, Camera camera);
void drawTerrain(Mesh terrain, Material terrainMat, v4 sunColor, v3 sunDir);
void drawGrass(Camera camera, grass_list glist, Shader grassLOD0_shader, Shader grassLOD1_shader, int32_t grassLOD0VAO, int32_t grassLOD1VAO, int32_t grassLOD0_vert_count, int32_t grassLOD1_vert_count, int32_t num_of_particles);
void loadGrass(char *path, int32_t *vaoId, int32_t *vertCount);

struct Scene s_world = {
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

  state->camera.position = (v3){0.0f, 15.0f, -1.2f};
  state->camera.target = (v3){0.0f, 0.0f, 0.0f};

  state->camera.up = (v3){0.0f, 1.0f, 0.0f};
  state->camera.fovy = 60.0f;
  state->camera.projection = CAMERA_PERSPECTIVE;

  state->lookRot = (v2){0.0f, 0.0f};
  state->mouseSens = (v2){.x = 0.001f, .y = 0.001f};
  state->sunDir = Vector3Normalize((v3){0.0f, 1.0f, 1.0f});

  // Screen Space Rectangle Creation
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

  rlDisableVertexArray();

  state->sky_shader = LoadShader("assets/shaders/sky_vert.glsl", "assets/shaders/sky_frag.glsl");

  // generate Terrain Mesh.
  int32_t count = 0;
  float *values = genHeightValues(32, 32, 5, 10, &count);
  Mesh terrain = genMeshPlane(24, 24, 32, 32, values, count);

  state->heightBuf = (Image){
    .data = values,
    .width = 33,
    .height = 33,
    .mipmaps = 1,
    .format = PIXELFORMAT_UNCOMPRESSED_R32
  };
  state->heightTex = LoadTextureFromImage(state->heightBuf);

  SetTextureFilter(state->heightTex, TEXTURE_FILTER_BILINEAR);
  SetTextureWrap(state->heightTex, TEXTURE_WRAP_CLAMP);

  state->terrain = terrain;
  state->lit_shader = LoadShader("assets/shaders/basic_lighting_vert.glsl", "assets/shaders/basic_lighting_frag.glsl");

  state->terrainMat = LoadMaterialDefault();
  state->terrainMat.shader = state->lit_shader;

  // Setting up grass models and instancing data for the grass.
  loadGrass("assets/models/grass_Lod0.obj", &state->grassLOD0VAO, &state->grassLOD0_vert_count);
  loadGrass("assets/models/grass_Lod1.obj", &state->grassLOD1VAO, &state->grassLOD1_vert_count);

  state->grassLOD0_shader = LoadShader(("assets/shaders/grass_lod0_vert.glsl"), ("assets/shaders/grass_lod0_frag.glsl"));
  state->grassLOD1_shader = LoadShader(("assets/shaders/grass_lod1_vert.glsl"), ("assets/shaders/grass_lod1_frag.glsl"));

  int32_t num_of_work_groups = 1024;
  state->num_of_particles = num_of_work_groups * 9;

  char *shaderCode = LoadFileText("assets/shaders/example_compute.glsl");
  int32_t computeData = rlLoadShader(shaderCode, RL_COMPUTE_SHADER);
  state->grass_compute = rlLoadShaderProgramCompute(computeData);
  UnloadFileText(shaderCode);

  {
    grass_list zeroList = {0};
    state->glist = zeroList;
  }

  state->glist.chunk_size = 8;
  state->glist.side_length = 4;
  state->glist.chunk_count = state->glist.side_length * state->glist.side_length;
  state->glist.chunks = pushSize(&state->arena, state->glist.chunk_count * sizeof(grass_chunk));

  for (uint32_t i = 0; i < state->glist.chunk_count; i++) {
    state->glist.chunks[i].gpuposID = rlLoadShaderBuffer(state->num_of_particles*sizeof(v4), 0, RL_DYNAMIC_COPY);
  }

  int32_t grid_size = (int32_t)(ceil(sqrt(state->num_of_particles)));

  rlEnableShader(state->grass_compute);
  for (uint32_t i = 0; i < state->glist.chunk_count; i++) {
    float x = (float)(i % (state->glist.side_length));
    float y = (float)(i / (state->glist.side_length));

    v2 chunk_pos = {x, y};

    rlSetUniform(0, &ctx->dt, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(1, &grid_size, SHADER_UNIFORM_INT, 1);
    rlSetUniform(2, &state->glist.chunk_size, SHADER_UNIFORM_INT, 1);
    rlSetUniform(3, &state->glist.side_length, SHADER_UNIFORM_INT, 1);
    rlSetUniform(4, &chunk_pos, SHADER_UNIFORM_VEC2, 1);

    rlBindShaderBuffer(state->glist.chunks[i].gpuposID, 0);

    int unit = 5;
    rlSetUniform(5, &unit, RL_SHADER_UNIFORM_INT, 1);

    rlActiveTextureSlot(unit);
    rlEnableTexture(state->heightTex.id);

    rlComputeShaderDispatch(state->num_of_particles / 1024, 1, 1);
  }
  rlDisableShader();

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
  DrawSphere(Vector3Zero(), 10.0f, WHITE);
  
  drawSkyShader(state->sky_shader, state->sunDir, state->screenRect_VAO, state->camera);
  drawGrass(state->camera, state->glist, state->grassLOD0_shader, 
            state->grassLOD1_shader, state->grassLOD0VAO, state->grassLOD1VAO, 
            state->grassLOD0_vert_count, state->grassLOD1_vert_count,
            state->num_of_particles);
  drawTerrain(state->terrain, state->terrainMat, (v4){0.8, 0.5, 0.3, 1.0}, state->sunDir);



  EndMode3D();
}

static void Update(common_context *ctx, void *data) {
  if (!data) {
    return;
  }

  struct SceneState *state = (struct SceneState *)data;
  rotateCamera(&state->camera.target, &state->camera.position, &state->lookRot, &state->mouseSens);
}

void rotateCamera(v3 *cameraTarget, v3 *cameraPosition, v2 *lookRot, v2 *mouseSens) {

  v2 mouseDelta = GetMouseDelta();
  lookRot->x -= mouseDelta.x*mouseSens->x;
  lookRot->y += mouseDelta.y*mouseSens->y;

  v3 up = (Vector3){0.0f, 1.0f, 0.0f};
  v3 targetOffset = (Vector3){0.0f, 0.0f, -1.0f};

  v3 yaw = Vector3RotateByAxisAngle(targetOffset, up, lookRot->x);

  float maxAngleUp = Vector3Angle(up, yaw);
  maxAngleUp -= 0.001f; 
  if ( -(lookRot->y) > maxAngleUp) { lookRot->y = -maxAngleUp; }

  float maxAngleDown = Vector3Angle(Vector3Negate(up), yaw);
  maxAngleDown *= -1.0f;
  maxAngleDown += 0.001f;
  if ( -(lookRot->y) < maxAngleDown) { lookRot->y = -maxAngleDown; }

  v3 right = Vector3Normalize(Vector3CrossProduct(yaw, up));

  float pitchAngle = -lookRot->y;
  pitchAngle = Clamp(pitchAngle, -PI/2 + 0.0001f, PI/2 - 0.0001f);
  v3 pitch = Vector3RotateByAxisAngle(yaw, right, pitchAngle);

  *cameraTarget = Vector3Add(*cameraPosition, pitch);
}

void drawSkyShader(Shader sky_shader, v3 sunDir, int32_t screenRect_VAO, Camera camera) {
  rlEnableShader(sky_shader.id);

  Matrix view = GetCameraMatrix(camera);
  Matrix proj = rlGetMatrixProjection();

  SetShaderValueMatrix(sky_shader, 0, MatrixInvert(proj));
  SetShaderValueMatrix(sky_shader, 1, MatrixInvert(view));

  rlSetUniform(2, &sunDir, SHADER_UNIFORM_VEC3, 1);

  rlEnableVertexArray(screenRect_VAO);
  rlDisableDepthMask();

  rlDrawVertexArray(0, 6);
  
  rlEnableDepthMask();
  rlDisableVertexArray();
  rlDisableShader();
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
    triangles[t++] = i + 1; triangles[t++] = i;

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

float *genHeightValues(int32_t resX, int32_t resZ, float amp, float offset, int32_t *count) {
  resX++;
  resZ++;

  int32_t vertexCount = resX*resZ;
  float *result = (float *)RL_CALLOC(vertexCount, sizeof(float));
  *count = vertexCount;

  for (uint32_t i = 0; i < vertexCount; i++) {
    int32_t x = i % resX;
    int32_t y = i / resX;

    float r = Perlin(x, y, 2.0f, 400, 1.0f, 12) * amp + offset;

    result[i] = r;
  }

  return result;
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

void drawTerrain(Mesh terrain, Material terrainMat, v4 sunColor, v3 sunDir) {
  BeginShaderMode(terrainMat.shader);
  SetShaderValue(terrainMat.shader, GetShaderLocation(terrainMat.shader, "sunPos"), &sunDir, SHADER_UNIFORM_VEC3);
  SetShaderValue(terrainMat.shader, GetShaderLocation(terrainMat.shader, "sunColor"), &sunColor, SHADER_UNIFORM_VEC4);
  DrawMesh(terrain, terrainMat, MatrixIdentity());
  EndShaderMode();
}

void GetVerticeRange(v2 *x, v2 *y, v2 *z, float *vertices, uint32_t count) {

  v2 x_dim = {0};
  v2 y_dim = {0};
  v2 z_dim = {0};

  uint32_t index = 0;
  for (uint32_t i = 0; i < count; i++) {
    float x = vertices[index];
    float y = vertices[index + 1];
    float z = vertices[index + 2];
    
    if (i == 0) {
      x_dim = (v2){x, x};
      y_dim = (v2){y, y};
      z_dim = (v2){z, z};
      continue;
    }

    if (x < x_dim.x) { x_dim.x = x; }
    if (x > x_dim.y) { x_dim.y = x; }
    if (y < y_dim.x) { y_dim.x = y; }
    if (y > y_dim.y) { y_dim.y = y; }
    if (z < z_dim.x) { z_dim.x = z; }
    if (z > z_dim.y) { z_dim.y = z; }

    // Advance by 3 because we are looking at a buffer of floats not bytes
    // index += sizeof(v3); -Bwop
    index += 3;   
  }
  
  *x = x_dim;
  *y = y_dim;
  *z = z_dim;
}

void loadGrass(char *path, int32_t *vaoId, int32_t *vertCount) {
  // NOTE: This has minor memory concerns as it might be loading in more things then needed.
  // and keeping them loaded, however it's more succinct.
  // Plus memory shouldn't be a concern at this point and time.
  Model grass = LoadModel(path);
  Mesh grass_mesh = grass.meshes[0];

  *vaoId = grass_mesh.vaoId;
  *vertCount = grass_mesh.vertexCount;

  v2 x_dim, y_dim, z_dim = {0};
  GetVerticeRange(&x_dim, &y_dim, &z_dim, grass_mesh.vertices, grass_mesh.vertexCount);

  v2 *buffer = MemAlloc(grass_mesh.vertexCount * sizeof(v2));
  uint32_t index = 0;
  for (uint32_t i = 0; i < grass_mesh.vertexCount; i++) {
    float x = grass_mesh.vertices[index];
    float y = grass_mesh.vertices[index + 1];

    buffer[i].x = Remap(x, x_dim.x, x_dim.y, 0.0f, 1.0f);
    buffer[i].y = Remap(y, y_dim.x, y_dim.y, 0.0f, 1.0f);

    index += 3;
  }

  rlEnableVertexArray(grass_mesh.vaoId);

  rlEnableVertexAttribute(1);
  rlLoadVertexBuffer(buffer, grass_mesh.vertexCount * sizeof(v2), false);
  rlSetVertexAttribute(1, 2, RL_FLOAT, false, 0, 0);

  rlDisableVertexArray();

  MemFree(buffer);
}

void drawGrass(Camera camera, grass_list glist, 
               Shader grassLOD0_shader, Shader grassLOD1_shader, 
               int32_t grassLOD0VAO, int32_t grassLOD1VAO, 
               int32_t grassLOD0_vert_count, int32_t grassLOD1_vert_count,
               int32_t num_of_particles) {
  rlDisableBackfaceCulling();

  Matrix projection = rlGetMatrixProjection();
  Matrix view = GetCameraMatrix(camera);

  for (uint32_t i = 0; i < glist.chunk_count; i++) {
    float rX = ((float)(i % (glist.side_length)) - (glist.side_length / 2)) + 0.5;
    float rY = ((float)(i / (glist.side_length)) - (glist.side_length / 2)) + 0.5;

    float time = (float)GetTime();
    float scale = 0.5;

    v3 rChunk_pos = {rX * glist.chunk_size, 0.0, rY * glist.chunk_size};
    v3 rCamera_pos = camera.position;
    float chunk_distance = Vector3Distance(rCamera_pos, rChunk_pos);

    uint32_t vertexCount = 0;
    float lod_distance = glist.chunk_size;
    if (chunk_distance < lod_distance * 2.0f) {
      rlEnableShader(grassLOD0_shader.id);
      rlEnableVertexArray(grassLOD0VAO);

      SetShaderValueMatrix(grassLOD0_shader, 0, projection);
      SetShaderValueMatrix(grassLOD0_shader, 1, view);

      vertexCount = grassLOD0_vert_count;

      rlSetUniform(3, &time, SHADER_UNIFORM_FLOAT, 1);
      rlSetUniform(4, &scale, SHADER_UNIFORM_FLOAT, 1);

    } else if (chunk_distance < lod_distance * 3.0f) {
      rlEnableShader(grassLOD0_shader.id);
      rlEnableVertexArray(grassLOD1VAO);

      SetShaderValueMatrix(grassLOD0_shader, 0, projection);
      SetShaderValueMatrix(grassLOD0_shader, 1, view);

      vertexCount = grassLOD1_vert_count;

      rlSetUniform(3, &time, SHADER_UNIFORM_FLOAT, 1);
      rlSetUniform(4, &scale, SHADER_UNIFORM_FLOAT, 1);
    } else if (chunk_distance < lod_distance * 4.0f) {
      rlEnableShader(grassLOD1_shader.id);
      rlEnableVertexArray(grassLOD1VAO);

      SetShaderValueMatrix(grassLOD1_shader, 0, projection);
      SetShaderValueMatrix(grassLOD1_shader, 1, view);

      vertexCount = grassLOD1_vert_count;
    }

    float x = (float)(i % (glist.side_length));
    float y = (float)(i / (glist.side_length));

    v2 chunk_pos = {x, y};

    rlSetUniform(2, &chunk_pos, SHADER_UNIFORM_VEC2, 1);

    rlBindShaderBuffer(glist.chunks[i].gpuposID, 0);
    rlDrawVertexArrayInstanced(0, vertexCount, num_of_particles);

    rlDisableVertexArray();
    rlDisableShader();

  }

  rlEnableBackfaceCulling();
}
