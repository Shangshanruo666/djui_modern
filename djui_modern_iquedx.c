/*
 * sm64iquedx 中文字库接口。
 *
 * 字体链：优先使用字体目录中的 *_iquedx 替换字体，遇到其不支持的字形时回退到
 * 内嵌的 WenYuan Rounded SC 子集。字形由 djui_modern 光栅化并渲染，供
 * sm64iquedx 替换自身的中文字库。
 *
 * 光栅化沿用主字体的多档分辨率机制：按屏幕物理像素字号选择档位（复用
 * djui_modern_font_atlas_raster_tier，含 1.25x 超采样、小字号汉字光栅下限与
 * font_raster_boost_cjk），字形纹理按档位缓存，绘制时双线性缩小采样。
 * 字格几何与 sm64iquedx 的 16x16 字格完全一致，排版与字号不变。
 */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "pc/djui/djui.h"
#include "pc/djui/djui_gfx.h"
#include "pc/debuglog.h"
#include "pc/fs/fs.h"
#include "pc/platform.h"
#include "game/memory.h"
#include "djui_modern_config.h"
#include "djui_modern_gbi.h"
#include "djui_modern_iquedx.h"
#include "djui_modern_font_atlas.h"

// stb_truetype 的实现位于 djui_modern_font_atlas.c，这里只引用声明。
#include "stb_truetype.h"

#if defined(__has_include)
#  if __has_include("djui_modern_font_iquedx_data.h")
#    include "djui_modern_font_iquedx_data.h"
#  endif
#endif

#define IQUEDX_CELL DJUI_MODERN_IQUEDX_CELL
#define IQUEDX_CODE_BASE DJUI_MODERN_IQUEDX_CODE_BASE
// 0x1000..0xFFFF 之间可用的字形码数量。
#define IQUEDX_MAX_CODES 61440u
// 与主图集 GLYPH_TEX_MAX 一致。
#define IQUEDX_TEX_MAX 512
// 16x16 字格内的基线行：下方 2 行留给下伸笔画（= 0.875em，与旧 16px 位图一致）。
#define IQUEDX_BASELINE 14

// 菜单/对话框文字的纹理缩放基准（与 sm64iquedx 的字体绘制一致）。
#if defined(VERSION_JP) || defined(VERSION_SH)
#define IQUEDX_TEX_SCALE_DEFAULT 0x8000
#else
#define IQUEDX_TEX_SCALE_DEFAULT 0xFFFF
#endif

typedef struct {
    u8*  tex;         // 生成后不可修改，按 (码点, 档位) 缓存
    s32  tw, th;
    s32  twLog2, thLog2;
    s32  bw, bh;
    s32  xoff, yoff;  // 光栅像素，相对笔位置/基线
    f32  rasterEm;    // 本槽的光栅 em 基准像素
    u8   state;       // 0 未生成，1 可用，2 失败/无墨迹
} IquedxGlyph;

// 接口字体链，按优先级排列：
//   [0] 字体目录中的 *_iquedx 替换字体（存在时）
//   [末尾] 内嵌 WenYuan Rounded SC 子集（始终加载作为回退）
#define IQUEDX_MAX_FACES 2

typedef struct {
    stbtt_fontinfo font;
    u8*  data;
    u32  dataSize;
    char name[300];
} IquedxFace;

static IquedxFace sFaces[IQUEDX_MAX_FACES];
static s32  sFaceCount = 0;
static bool sReady = false;

static u32* sCps = NULL;        // 升序码点表（字体链并集）
static u8*  sCpFace = NULL;     // [sCount] 每个码点由字体链里哪个 face 提供
static u32  sCount = 0;
static IquedxGlyph** sSets = NULL;  // [sCount] 每个码点按档位惰性分配

static bool path_is_font(const char* p) {
    const size_t n = (p != NULL) ? strlen(p) : 0;
    if (n < 5) { return false; }
    const char* ext = p + n - 4;
    return (strcasecmp(ext, ".ttf") == 0) || (strcasecmp(ext, ".otf") == 0);
}

/* 文件名（去扩展名）是否以 _iquedx 结尾。 */
static bool path_has_iquedx_suffix(const char* path) {
    if (path == NULL || !path_is_font(path)) { return false; }

    const char* base = path;
    for (const char* s = path; *s != '\0'; s++) {
        if (*s == '/' || *s == '\\') { base = s + 1; }
    }
    const size_t len = strlen(base);
    if (len < 5) { return false; }
    const size_t stemLen = len - 4;
    static const char kSuffix[] = "_iquedx";
    const size_t suffixLen = sizeof(kSuffix) - 1;
    if (stemLen < suffixLen) { return false; }
    return strncasecmp(base + stemLen - suffixLen, kSuffix, suffixLen) == 0;
}

typedef struct {
    char best[SYS_MAX_PATH];
    bool found;
} IquedxScan;

static bool iquedx_scan_cb(void* user, const char* path) {
    IquedxScan* s = (IquedxScan*)user;
    if (path_has_iquedx_suffix(path) && (!s->found || strcmp(path, s->best) < 0)) {
        snprintf(s->best, sizeof(s->best), "%s", path);
        s->found = true;
    }
    return true;   // 继续遍历完，才能确定字典序最小的那个
}

/* 添加一个字体 face（所有权转交，失败时调用方负责 free(data)）。 */
static bool iquedx_add_face_data(u8* data, u32 size, const char* name) {
    if (data == NULL || size < 12) { return false; }
    if (sFaceCount >= IQUEDX_MAX_FACES) { return false; }

    const int offset = stbtt_GetFontOffsetForIndex(data, 0);
    if (offset < 0) { return false; }

    IquedxFace* face = &sFaces[sFaceCount];
    memset(face, 0, sizeof(*face));
    if (!stbtt_InitFont(&face->font, data, offset)) {
        memset(face, 0, sizeof(*face));
        return false;
    }
    face->data = data;
    face->dataSize = size;
    snprintf(face->name, sizeof(face->name), "%s", (name != NULL) ? name : "embedded");
    sFaceCount++;
    return true;
}

static bool iquedx_add_face_file(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) { return false; }

    fseek(f, 0, SEEK_END);
    const long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 64 * 1024 * 1024) { fclose(f); return false; }

    u8* data = (u8*)malloc((size_t)sz);
    if (data == NULL) { fclose(f); return false; }

    const size_t rd = fread(data, 1, (size_t)sz, f);
    fclose(f);
    if (rd != (size_t)sz) { free(data); return false; }

    if (!iquedx_add_face_data(data, (u32)sz, path)) { free(data); return false; }
    return true;
}

/* 在 dir 中查找 *_iquedx 字体，取文件名字典序最小者；找到返回其路径。 */
static bool iquedx_find_in_dir(const char* dir, char* pathOut, size_t pathOutSize) {
    if (dir == NULL || dir[0] == '\0') { return false; }
    if (!fs_sys_dir_exists(dir)) { return false; }

    IquedxScan scan;
    memset(&scan, 0, sizeof(scan));
    fs_sys_walk(dir, iquedx_scan_cb, &scan, false);
    if (!scan.found) { return false; }
    snprintf(pathOut, pathOutSize, "%s", scan.best);
    return true;
}

#if defined(DJUI_MODERN_IQUEDX_FONT_PRESENT)
static u8* iquedx_join_embedded(u32* sizeOut) {
    const s32 count = (s32)(sizeof(sDjuiModernIqueDxFont) / sizeof(sDjuiModernIqueDxFont[0]));
    u32 total = 0;
    for (s32 i = 0; i < count; i++) { total += sDjuiModernIqueDxFont[i].size; }
    u8* data = (u8*)malloc(total);
    if (data == NULL) { return NULL; }
    u32 offset = 0;
    for (s32 i = 0; i < count; i++) {
        memcpy(data + offset, sDjuiModernIqueDxFont[i].data, sDjuiModernIqueDxFont[i].size);
        offset += sDjuiModernIqueDxFont[i].size;
    }
    *sizeOut = total;
    return data;
}
#endif

/* 返回字体链中第一个包含 cp 字形的 face 下标；都不支持时返回 -1。 */
static s32 iquedx_face_for_cp(u32 cp) {
    for (s32 f = 0; f < sFaceCount; f++) {
        if (stbtt_FindGlyphIndex(&sFaces[f].font, (s32)cp) != 0) { return f; }
    }
    return -1;
}

/*
 * 枚举 BMP 内字体链实际映射的码点（跳过代理区）。
 * 码点升序排列，字形码 = IQUEDX_CODE_BASE + 下标；每个码点记录它由哪个
 * face 光栅化（替换字体优先，缺字回退内嵌字体）。
 */
static bool iquedx_build_cps(void) {
    u32 total = 0;
    for (u32 cp = 0x20; cp <= 0xFFFF; cp++) {
        if (cp >= 0xD800 && cp <= 0xDFFF) { continue; }
        if (iquedx_face_for_cp(cp) >= 0) { total++; }
    }
    if (total == 0) { return false; }
    if (total > IQUEDX_MAX_CODES) {
        LOG_ERROR("djui_modern: iquedx font has %u codepoints, truncated to %u",
                  total, IQUEDX_MAX_CODES);
        total = IQUEDX_MAX_CODES;
    }

    sCps = (u32*)malloc((size_t)total * sizeof(u32));
    sCpFace = (u8*)malloc((size_t)total * sizeof(u8));
    if (sCps == NULL || sCpFace == NULL) {
        free(sCps); sCps = NULL;
        free(sCpFace); sCpFace = NULL;
        return false;
    }

    u32 n = 0;
    for (u32 cp = 0x20; cp <= 0xFFFF && n < total; cp++) {
        if (cp >= 0xD800 && cp <= 0xDFFF) { continue; }
        const s32 face = iquedx_face_for_cp(cp);
        if (face >= 0) {
            sCps[n] = cp;
            sCpFace[n] = (u8)face;
            n++;
        }
    }
    sCount = n;
    return true;
}

static void iquedx_free_state(void) {
    if (sSets != NULL) {
        for (u32 i = 0; i < sCount; i++) {
            if (sSets[i] != NULL) {
                const s32 tierCount = djui_modern_font_atlas_tier_count();
                for (s32 t = 0; t < tierCount; t++) { free(sSets[i][t].tex); }
                free(sSets[i]);
            }
        }
        free(sSets);
        sSets = NULL;
    }
    free(sCps);
    sCps = NULL;
    free(sCpFace);
    sCpFace = NULL;
    sCount = 0;

    for (s32 f = 0; f < sFaceCount; f++) {
        free(sFaces[f].data);
        sFaces[f].data = NULL;
        sFaces[f].dataSize = 0;
        sFaces[f].name[0] = '\0';
    }
    sFaceCount = 0;
    sReady = false;
}

void djui_modern_iquedx_init(void) {
    if (sReady) { return; }

    // 1) 字体目录中的 *_iquedx 字体：字体链首位，缺字回退到内嵌字体。
    const char* exeDir = sys_exe_path_dir();
    if (exeDir != NULL && exeDir[0] != '\0') {
        char path[SYS_MAX_PATH];
        bool found = false;
        char dir[SYS_MAX_PATH];
        if (snprintf(dir, sizeof(dir), "%s/djui_modern", exeDir) > 0) {
            found = iquedx_find_in_dir(dir, path, sizeof(path));
        }
        if (!found) { found = iquedx_find_in_dir(exeDir, path, sizeof(path)); }
        if (found) {
            if (!iquedx_add_face_file(path)) {
                LOG_ERROR("djui_modern: failed to load iquedx override font %s", path);
            }
        }
    }

    // 2) 内嵌的 WenYuan Rounded SC 子集：始终加载作为最后一个回退。
#if defined(DJUI_MODERN_IQUEDX_FONT_PRESENT)
    {
        u32 size = 0;
        u8* data = iquedx_join_embedded(&size);
        if (data != NULL) {
            if (!iquedx_add_face_data(data, size, "embedded:" DJUI_MODERN_IQUEDX_FONT_NAME)) {
                free(data);
            }
        }
    }
#endif

    if (sFaceCount == 0) {
        LOG_ERROR("djui_modern: iquedx font unavailable");
        iquedx_free_state();
        return;
    }

    if (!iquedx_build_cps()) {
        LOG_ERROR("djui_modern: iquedx font has no usable codepoints");
        iquedx_free_state();
        return;
    }

    sReady = true;
    if (sFaceCount > 1) {
        LOG_INFO("djui_modern: iquedx font ready (%u codepoints, %s -> %s fallback)",
                 sCount, sFaces[0].name, sFaces[1].name);
    } else {
        LOG_INFO("djui_modern: iquedx font ready (%u codepoints, %s, %u bytes)",
                 sCount, sFaces[0].name, sFaces[0].dataSize);
    }
}

void djui_modern_iquedx_shutdown(void) {
    iquedx_free_state();
}

bool djui_modern_iquedx_available(void) {
    return sReady;
}

u16 djui_modern_iquedx_code_for_cp(u32 cp) {
    if (!sReady) { return 0; }

    s32 lo = 0;
    s32 hi = (s32)sCount - 1;
    while (lo <= hi) {
        const s32 mid = lo + (hi - lo) / 2;
        const u32 midCp = sCps[mid];
        if (midCp == cp) { return (u16)(IQUEDX_CODE_BASE + (u32)mid); }
        if (midCp < cp) { lo = mid + 1; } else { hi = mid - 1; }
    }
    return 0;
}

u32 djui_modern_iquedx_cp_for_code(u16 code) {
    if (!sReady || code < IQUEDX_CODE_BASE) { return 0; }
    const u32 index = (u32)code - IQUEDX_CODE_BASE;
    return (index < sCount) ? sCps[index] : 0;
}

///////////////////////////////////////////////////////////////////////////////
// 字形光栅化（与主字体共用档位规则）
///////////////////////////////////////////////////////////////////////////////

static s32 iq_pot_ceil(s32 v) {
    s32 p = 4;
    while (p < v && p < IQUEDX_TEX_MAX) { p <<= 1; }
    return p;
}

static s32 iq_log2(s32 v) {
    s32 n = 0;
    while ((1 << n) < v) { n++; }
    return n;
}

/* 320x240 逻辑像素字号 -> 屏幕物理像素 em 高度。 */
static f32 iquedx_physical_em(f32 logicalEm) {
    u32 w = 0, h = 0;
    gfx_get_dimensions(&w, &h);
    if (h == 0) { h = SCREEN_HEIGHT; }
    return logicalEm * ((f32)h / (f32)SCREEN_HEIGHT);
}

static void iquedx_rasterize(IquedxGlyph* g, u32 cp, f32 rasterEm, u8 faceIndex) {
    g->state = 2;
    if (rasterEm < 1.0f || faceIndex >= (u8)sFaceCount) { return; }
    stbtt_fontinfo* font = &sFaces[faceIndex].font;

    const s32 gi = stbtt_FindGlyphIndex(font, (s32)cp);
    if (gi == 0) { return; }

    const f32 scale = stbtt_ScaleForMappingEmToPixels(font, rasterEm);
    s32 bw = 0, bh = 0, xoff = 0, yoff = 0;
    u8* bmp = stbtt_GetGlyphBitmap(font, scale, scale, gi, &bw, &bh, &xoff, &yoff);
    if (bmp == NULL || bw <= 0 || bh <= 0) {
        if (bmp != NULL) { stbtt_FreeBitmap(bmp, NULL); }
        return;
    }

    if (bw + 2 > IQUEDX_TEX_MAX || bh + 2 > IQUEDX_TEX_MAX) {
        stbtt_FreeBitmap(bmp, NULL);
        return;
    }

    const s32 tw = iq_pot_ceil(bw + 2);
    const s32 th = iq_pot_ceil(bh + 2);
    u8* tex = (u8*)calloc((size_t)tw * (size_t)th, 1);
    if (tex == NULL) {
        stbtt_FreeBitmap(bmp, NULL);
        return;
    }

    // 墨迹四周留 1 像素透明边距；IA8 高 4 位强度恒 0xF，低 4 位保存覆盖度。
    for (s32 y = 0; y < bh; y++) {
        const u8* src = bmp + (size_t)y * (size_t)bw;
        u8* dst = tex + (size_t)(y + 1) * (size_t)tw + 1;
        for (s32 x = 0; x < bw; x++) {
            dst[x] = (u8)(0xF0u | (src[x] >> 4));
        }
    }
    stbtt_FreeBitmap(bmp, NULL);

    g->tex = tex;
    g->tw = tw;
    g->th = th;
    g->twLog2 = iq_log2(tw);
    g->thLog2 = iq_log2(th);
    g->bw = bw;
    g->bh = bh;
    g->xoff = xoff;
    g->yoff = yoff;
    g->rasterEm = rasterEm;
    g->state = 1;
}

/*
 * 取 (码点, 档位) 的字形槽并按需光栅化。
 * limitDsdx 为真时限制档位，使 gSPTextureRectangle 的 dsdx/dtdy（S5.10）
 * 不溢出 16 位有符号数（仅极小字格 + 超高分辨率才会触发）。
 */
static IquedxGlyph* iquedx_slot(u32 ci, f32 logicalEm, bool limitDsdx, f32 cell) {
    if (!sReady || ci >= sCount) { return NULL; }
    const u32 cp = sCps[ci];
    const s32 tierCount = djui_modern_font_atlas_tier_count();
    const f32 physicalEm = iquedx_physical_em(logicalEm);
    s32 tier = djui_modern_font_atlas_raster_tier(cp, physicalEm);
    if (tier < 0 || tier >= tierCount) { return NULL; }

    if (limitDsdx && cell > 0.0f) {
        while (tier > 0) {
            const f32 rasterEm = djui_modern_font_atlas_tier_raster_em(tier, cp);
            if (rasterEm * 1024.0f / cell <= 32000.0f) { break; }
            tier--;
        }
    }

    if (sSets == NULL) {
        sSets = (IquedxGlyph**)calloc((size_t)sCount, sizeof(IquedxGlyph*));
        if (sSets == NULL) { return NULL; }
    }
    if (sSets[ci] == NULL) {
        sSets[ci] = (IquedxGlyph*)calloc((size_t)tierCount, sizeof(IquedxGlyph));
        if (sSets[ci] == NULL) { return NULL; }
    }

    IquedxGlyph* g = &sSets[ci][tier];
    if (g->state == 0) {
        iquedx_rasterize(g, cp, djui_modern_font_atlas_tier_raster_em(tier, cp), sCpFace[ci]);
    }
    return (g->state == 1 && g->tex != NULL) ? g : NULL;
}

///////////////////////////////////////////////////////////////////////////////
// 绘制
///////////////////////////////////////////////////////////////////////////////

static void iquedx_bind_texture(const IquedxGlyph* g) {
    gDPLoadTextureBlockWithoutTexture(gDisplayListHead++, NULL, G_IM_FMT_IA, G_IM_SIZ_8b,
        g->tw, g->th, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
    gDPSetTextureOverrideDjui(gDisplayListHead++, g->tex,
        g->twLog2, g->thLog2, G_IM_FMT_IA, G_IM_SIZ_8b);
    *(gDisplayListHead++) = (Gfx) gsSPExecuteDjui(G_TEXOVERRIDE_DJUI);
}

static void iquedx_filter_begin(void) {
    gDPSetTextureFilter(gDisplayListHead++,
        gDjuiModernConfig.fontBilinear ? G_TF_BILERP : G_TF_POINT);
}

static void iquedx_filter_end(void) {
    // 菜单、对话框与 HUD 文字都在 G_TF_POINT 下绘制，画完恢复。
    gDPSetTextureFilter(gDisplayListHead++, G_TF_POINT);
}

void djui_modern_iquedx_render_char(u16 code) {
    if (!sReady || code < IQUEDX_CODE_BASE) { return; }
    const u32 ci = (u32)code - IQUEDX_CODE_BASE;
    if (ci >= sCount) { return; }

    IquedxGlyph* g = iquedx_slot(ci, (f32)IQUEDX_CELL, false, 0.0f);
    if (g == NULL) { return; }

    const f32 inv = 1.0f / g->rasterEm;
    const f32 cellEm = (f32)IQUEDX_CELL;                         // 字格 = 1em = 16 单位
    const f32 baselineY = (f32)(IQUEDX_CELL - IQUEDX_BASELINE);  // y 向上：基线在格底上方 2 单位
    const f32 x0 = (f32)g->xoff * inv * cellEm;
    const f32 x1 = (f32)(g->xoff + g->bw) * inv * cellEm;
    const f32 y0 = baselineY + (-(f32)g->yoff) * inv * cellEm;   // 顶（y 向上更大）
    const f32 y1 = baselineY - ((f32)(g->yoff + g->bh)) * inv * cellEm;
    const s16 u0 = 1 << 5;
    const s16 v0 = 1 << 5;
    const s16 u1 = (s16)((g->bw + 1) << 5);
    const s16 v1 = (s16)((g->bh + 1) << 5);

    Vtx* vtx = (Vtx*)alloc_display_list(sizeof(Vtx) * 4);
    if (vtx == NULL) { return; }
    memset(vtx, 0, sizeof(Vtx) * 4);
    for (s32 i = 0; i < 4; i++) {
        vtx[i].v.cn[0] = 255;
        vtx[i].v.cn[1] = 255;
        vtx[i].v.cn[2] = 255;
        vtx[i].v.cn[3] = 255;
    }
    // 与 sm64iquedx 的 16x16 字格一致：行 0 在上（y 大），左下为原点。
    vtx[0].v.ob[0] = x0; vtx[0].v.ob[1] = y1; vtx[0].v.tc[0] = u0; vtx[0].v.tc[1] = v1;
    vtx[1].v.ob[0] = x1; vtx[1].v.ob[1] = y1; vtx[1].v.tc[0] = u1; vtx[1].v.tc[1] = v1;
    vtx[2].v.ob[0] = x0; vtx[2].v.ob[1] = y0; vtx[2].v.tc[0] = u0; vtx[2].v.tc[1] = v0;
    vtx[3].v.ob[0] = x1; vtx[3].v.ob[1] = y0; vtx[3].v.tc[0] = u1; vtx[3].v.tc[1] = v0;

    gDPPipeSync(gDisplayListHead++);
    iquedx_filter_begin();
    iquedx_bind_texture(g);
    gSPTexture(gDisplayListHead++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gSPVertexNonGlobal(gDisplayListHead++, vtx, 4, 0);
    gSP2Triangles(gDisplayListHead++, 0, 1, 3, 0, 0, 3, 2, 0);
    gSPTexture(gDisplayListHead++, IQUEDX_TEX_SCALE_DEFAULT, IQUEDX_TEX_SCALE_DEFAULT,
               0, G_TX_RENDERTILE, G_ON);
    iquedx_filter_end();
}

static s32 iquedx_round_q(f32 px) {
    return (s32)(px * 4.0f + (px >= 0.0f ? 0.5f : -0.5f));
}

void djui_modern_iquedx_render_rect(u16 code, f32 x, f32 y, f32 cell) {
    if (!sReady || code < IQUEDX_CODE_BASE || cell <= 0.0f) { return; }
    const u32 ci = (u32)code - IQUEDX_CODE_BASE;
    if (ci >= sCount) { return; }

    IquedxGlyph* g = iquedx_slot(ci, cell, true, cell);
    if (g == NULL) { return; }

    const f32 inv = 1.0f / g->rasterEm;
    // 字格 em 顶对齐格顶，基线在格顶下 14/16 em（与旧 16px 位图一致）。
    const f32 inkLeft = x + (f32)g->xoff * inv * cell;
    const f32 inkTop  = y + ((f32)IQUEDX_BASELINE / (f32)IQUEDX_CELL) * cell
                          + (f32)g->yoff * inv * cell;
    const f32 texLeft = inkLeft - inv * cell;    // 1 像素透明边距
    const f32 texTop  = inkTop  - inv * cell;
    const f32 drawW = (f32)g->tw * inv * cell;
    const f32 drawH = (f32)g->th * inv * cell;

    s32 ulx = iquedx_round_q(texLeft);
    s32 uly = iquedx_round_q(texTop);
    s32 lrx = iquedx_round_q(texLeft + drawW);
    s32 lry = iquedx_round_q(texTop + drawH);
    if (lrx <= ulx) { lrx = ulx + 1; }
    if (lry <= uly) { lry = uly + 1; }

    const s32 dsdx = (s32)(((s64)(g->tw << 12)) / (lrx - ulx));
    const s32 dtdy = (s32)(((s64)(g->th << 12)) / (lry - uly));

    gDPPipeSync(gDisplayListHead++);
    iquedx_filter_begin();
    iquedx_bind_texture(g);
    gSPTextureRectangle(gDisplayListHead++, ulx, uly, lrx, lry,
                        G_TX_RENDERTILE, 0, 0, (s16)dsdx, (s16)dtdy);
    iquedx_filter_end();
}

const char* djui_modern_iquedx_font_name(void) {
    return (sReady && sFaceCount > 0) ? sFaces[0].name : "none";
}
