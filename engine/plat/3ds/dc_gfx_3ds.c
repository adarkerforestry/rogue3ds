#include <3ds.h>
#include <citro3d.h>
#include <math.h>

#include "dc_atlas.h"
#include "dc_gfx.h"
#include "quad_shbin.h"

#define SCREEN_TRANSFER                                                                            \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0)                 \
     | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) \
     | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

static C3D_RenderTarget *left_eye, *right_eye, *bottom;
static shaderProgram_s program;
static DVLB_s *shader;
static int projection_place;
static C3D_Tex atlas;
static Corner *corners[2]; /* one for the GPU to read while the other is filled */
static uint16_t *order;
static int buffer, last_used;

void gfx_start(void)
{
    gfxInitDefault();
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    left_eye = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    right_eye = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    bottom = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(left_eye, GFX_TOP, GFX_LEFT, SCREEN_TRANSFER);
    C3D_RenderTargetSetOutput(right_eye, GFX_TOP, GFX_RIGHT, SCREEN_TRANSFER);
    C3D_RenderTargetSetOutput(bottom, GFX_BOTTOM, GFX_LEFT, SCREEN_TRANSFER);

    shader = DVLB_ParseFile((u32 *)quad_shbin, quad_shbin_size);
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &shader->DVLE[0]);
    C3D_BindProgram(&program);
    projection_place = shaderInstanceGetUniformLocation(program.vertexShader, "projection");

    C3D_AttrInfo *attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attributes, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(attributes, 2, GPU_UNSIGNED_BYTE, 4);

    C3D_TexInit(&atlas, ATLAS_W, ATLAS_H, GPU_A8);
    C3D_TexUpload(&atlas, atlas_pixels);
    C3D_TexSetFilter(&atlas, GPU_LINEAR, GPU_LINEAR);
    C3D_TexFlush(&atlas);

    for (int i = 0; i < 2; i++) {
        corners[i] = linearAlloc(MAX_QUADS * 4 * sizeof(Corner));
    }
    order = linearAlloc(MAX_QUADS * 6 * sizeof *order);
    for (int i = 0; i < MAX_QUADS; i++) {
        static const uint8_t two_triangles[6] = { 0, 1, 2, 2, 1, 3 };
        for (int j = 0; j < 6; j++) {
            order[i * 6 + j] = (uint16_t)(i * 4 + two_triangles[j]);
        }
    }
    GSPGPU_FlushDataCache(order, MAX_QUADS * 6 * sizeof *order);
}

void gfx_stop(void)
{
    linearFree(order);
    linearFree(corners[0]);
    linearFree(corners[1]);
    C3D_TexDelete(&atlas);
    shaderProgramFree(&program);
    DVLB_Free(shader);
    C3D_Fini();
    gfxExit();
}

void gfx_frame_begin(void)
{
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    buffer ^= 1;
    gfx_corners = corners[buffer];
    gfx_used = gfx_drawn = 0;

    C3D_BindProgram(&program);
    C3D_TexBind(0, &atlas);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env); /* color from the corner; the texture only says how much of it */
    C3D_TexEnvSrc(env, C3D_RGB, GPU_PRIMARY_COLOR, GPU_TEXTURE0, 0);
    C3D_TexEnvOpRgb(env, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA, 0);
    C3D_TexEnvFunc(env, C3D_RGB, GPU_MODULATE);
    C3D_TexEnvSrc(env, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_TEXTURE0, 0);
    C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
    C3D_CullFace(GPU_CULL_NONE);
    /* Rectangles arrive back to front, so no depth test is needed. */
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    /* Color is added and alpha says how much of what is behind it goes away. Paint has both; light
     * has color and no alpha. That way halos and letters share one draw call, in any order. */
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE,
                   GPU_ONE_MINUS_SRC_ALPHA);

    C3D_BufInfo *info = C3D_GetBufInfo();
    BufInfo_Init(info);
    BufInfo_Add(info, corners[buffer], sizeof(Corner), 3, 0x210);
}

void gfx_frame_end(void)
{
    last_used = gfx_used;
    C3D_FrameEnd(0);
}

static void draw_added(const C3D_Mtx *projection)
{
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, projection_place, projection);
    if (gfx_used > gfx_drawn) {
        C3D_DrawElements(GPU_TRIANGLES, (gfx_used - gfx_drawn) * 6, C3D_UNSIGNED_SHORT,
                         order + gfx_drawn * 6);
    }
}

void gfx_draw_bottom(uint32_t background)
{
    C3D_Mtx projection;
    Mtx_OrthoTilt(&projection, 0, 320, 240, 0, 0, 1, true);
    C3D_RenderTargetClear(bottom, C3D_CLEAR_COLOR, background, 0);
    C3D_FrameDrawOn(bottom);
    draw_added(&projection);
    gfx_drawn = gfx_used;
}

void gfx_draw_top_world(uint32_t background, float distance, float screen_depth, float strength)
{
    const float focus = distance - screen_depth;
    C3D_RenderTarget *eyes[2] = { left_eye, right_eye };
    /* As high as it is far away: see dc_top.c. */
    const float fov = 2.0f * atanf(0.5f);
    for (int i = 0; i < (strength > 0.0f ? 2 : 1); i++) {
        C3D_Mtx lens, eye, projection;
        const float offset = strength > 0.0f ? (i == 0 ? -strength : strength) : 0.0f;
        Mtx_PerspTilt(&lens, fov, C3D_AspectRatioTop, 1.0f, 100.0f, false);
        /* Move sideways to the eye, then slant the view back so that both eyes agree at the depth
         * `focus`. Nearer things pop out of the screen, farther ones go into it. */
        Mtx_Identity(&eye);
        eye.r[0].z = -offset / focus;
        eye.r[0].w = -offset;
        Mtx_Translate(&eye, 0.0f, 0.0f, -distance, true);
        Mtx_Multiply(&projection, &lens, &eye);
        C3D_RenderTargetClear(eyes[i], C3D_CLEAR_COLOR, background, 0);
        C3D_FrameDrawOn(eyes[i]);
        draw_added(&projection);
    }
    gfx_drawn = gfx_used;
}

float gfx_gpu_ms(void) { return C3D_GetDrawingTime(); }
int gfx_quads_used(void) { return last_used; }
