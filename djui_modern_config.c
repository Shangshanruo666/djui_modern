#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "pc/djui/djui.h"
#include "djui_modern_config.h"
#include "pc/debuglog.h"
#include "pc/fs/fs.h"
#include "engine/math_util.h"

struct DjuiModernConfig gDjuiModernConfig;

static bool sConfigLoaded = false;

void djui_modern_config_set_defaults(struct DjuiModernConfig* cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->enabled = true;

    cfg->radiusPanel = 12.0f;
    cfg->radiusElement = 8.0f;

    cfg->cornerRoundness = 0.90f;

    cfg->panelAlpha = 244;
    cfg->elementAlpha = 208;
    cfg->overlayAlpha = 176;
    cfg->sliderAlpha = 208;

    cfg->gradients = true;
    cfg->gradientTopBoost = 1.18f;
    cfg->gradientBotScale = 0.86f;

    cfg->showBorders = true;

    cfg->fontEnabled = true;

    cfg->fontRasterBoostCJK = 1.0f;
    cfg->fontBilinear = true;

    cfg->fontNativeMetrics = true;

    cfg->fontFallbackKerning = false;

    cfg->fontLigatures = 1;
    cfg->fontLigaturesIquedx = 1;

    cfg->emojiModern = true;

    cfg->textScale = 1.0f;

    cfg->fontPlayerList = false;
    cfg->fontModDescription = false;

    {
        static const u8 kDefaultFontSlots[] = { 0, 3 };
        memcpy(cfg->fontSlots, kDefaultFontSlots, sizeof(kDefaultFontSlots));
        cfg->fontSlotCount = (u8)(sizeof(kDefaultFontSlots) / sizeof(kDefaultFontSlots[0]));
    }
}

static char* trim(char* s) {
    if (!s) { return s; }
    while (*s && isspace((unsigned char)*s)) { s++; }
    char* end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) { end--; }
    *end = '\0';
    return s;
}

static bool parse_bool(const char* v, bool fallback) {
    if (!v) { return fallback; }
    if (!strcasecmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcasecmp(v, "on")) { return true; }
    if (!strcasecmp(v, "0") || !strcasecmp(v, "false") || !strcasecmp(v, "no") || !strcasecmp(v, "off")) { return false; }
    return fallback;
}

/* OpenType 连字档位：off / standard / all。 */
static u8 parse_ligature_mode(const char* v, u8 fallback) {
    if (!v) { return fallback; }
    if (!strcasecmp(v, "off") || !strcasecmp(v, "none") ||
        !strcasecmp(v, "0") || !strcasecmp(v, "false")) { return 0; }
    if (!strcasecmp(v, "all") || !strcasecmp(v, "2")) { return 2; }
    if (!strcasecmp(v, "standard") || !strcasecmp(v, "std") ||
        !strcasecmp(v, "1") || !strcasecmp(v, "true")) { return 1; }
    return fallback;
}

/* 解析空格或逗号分隔的字体槽位列表，范围为 0-7。 */
static u8 parse_slot_list(const char* value, u8* out, u8 maxCount) {
    u8 count = 0;
    const char* p = value;
    while (*p != '\0' && count < maxCount) {
        while (*p != '\0' && (*p == ' ' || *p == ',' || *p == '\t')) { p++; }
        if (*p < '0' || *p > '9') { break; }
        int slot = 0;
        while (*p >= '0' && *p <= '9') { slot = slot * 10 + (*p - '0'); p++; }
        if (slot >= 0 && slot < DJUI_MODERN_FONT_SLOT_COUNT) { out[count++] = (u8)slot; }
    }
    return count;
}

static void apply_kv(struct DjuiModernConfig* cfg, const char* key, const char* value) {
    if (!strcasecmp(key, "enabled")) {
        cfg->enabled = parse_bool(value, cfg->enabled);
    } else if (!strcasecmp(key, "radius_panel")) {
        cfg->radiusPanel = (f32)atof(value);
    } else if (!strcasecmp(key, "radius_element")) {
        cfg->radiusElement = (f32)atof(value);
    } else if (!strcasecmp(key, "corner_roundness")) {
        cfg->cornerRoundness = (f32)atof(value);
        if (cfg->cornerRoundness < 0.0f) { cfg->cornerRoundness = 0.0f; }
        if (cfg->cornerRoundness > 1.0f) { cfg->cornerRoundness = 1.0f; }
    } else if (!strcasecmp(key, "panel_alpha")) {
        cfg->panelAlpha = (u8)clamp((s32)atoi(value), 0, 255);
    } else if (!strcasecmp(key, "element_alpha")) {
        cfg->elementAlpha = (u8)clamp((s32)atoi(value), 0, 255);
    } else if (!strcasecmp(key, "overlay_alpha")) {
        cfg->overlayAlpha = (u8)clamp((s32)atoi(value), 0, 255);
    } else if (!strcasecmp(key, "slider_alpha")) {
        cfg->sliderAlpha = (u8)clamp((s32)atoi(value), 0, 255);
    } else if (!strcasecmp(key, "gradients")) {
        cfg->gradients = parse_bool(value, cfg->gradients);
    } else if (!strcasecmp(key, "gradient_top_boost")) {
        cfg->gradientTopBoost = (f32)atof(value);
    } else if (!strcasecmp(key, "gradient_bottom_scale")) {
        cfg->gradientBotScale = (f32)atof(value);
    } else if (!strcasecmp(key, "show_borders")) {
        cfg->showBorders = parse_bool(value, cfg->showBorders);
    } else if (!strcasecmp(key, "font_enabled")) {
        cfg->fontEnabled = parse_bool(value, cfg->fontEnabled);
    } else if (!strcasecmp(key, "font_path")) {
        snprintf(cfg->fontPath, sizeof(cfg->fontPath), "%s", value);
    } else if (!strcasecmp(key, "font_cjk_raster_boost")) {
        cfg->fontRasterBoostCJK = (f32)atof(value);
    } else if (!strcasecmp(key, "font_bilinear")) {
        cfg->fontBilinear = parse_bool(value, cfg->fontBilinear);
    } else if (!strcasecmp(key, "font_native_metrics")) {
        cfg->fontNativeMetrics = parse_bool(value, cfg->fontNativeMetrics);
    } else if (!strcasecmp(key, "emoji")) {
        if (!strcasecmp(value, "modern") || !strcasecmp(value, "new") ||
            !strcasecmp(value, "1") || !strcasecmp(value, "true")) {
            cfg->emojiModern = true;
        } else if (!strcasecmp(value, "vanilla") || !strcasecmp(value, "original") ||
                   !strcasecmp(value, "0") || !strcasecmp(value, "false")) {
            cfg->emojiModern = false;
        }
    } else if (!strcasecmp(key, "font_fallback_kerning")) {
        cfg->fontFallbackKerning = parse_bool(value, cfg->fontFallbackKerning);
    } else if (!strcasecmp(key, "font_ligatures")) {
        cfg->fontLigatures = parse_ligature_mode(value, cfg->fontLigatures);
    } else if (!strcasecmp(key, "font_ligatures_iquedx")) {
        cfg->fontLigaturesIquedx = parse_ligature_mode(value, cfg->fontLigaturesIquedx);
    } else if (!strcasecmp(key, "font_slots")) {
        cfg->fontSlotCount = parse_slot_list(value, cfg->fontSlots, DJUI_MODERN_FONT_SLOT_COUNT);
    } else if (!strcasecmp(key, "text_scale")) {
        cfg->textScale = (f32)atof(value);
        if (cfg->textScale < 0.5f) { cfg->textScale = 0.5f; }
        if (cfg->textScale > 2.0f) { cfg->textScale = 2.0f; }
    } else if (!strcasecmp(key, "font_player_list")) {
        cfg->fontPlayerList = parse_bool(value, cfg->fontPlayerList);
    } else if (!strcasecmp(key, "font_mod_description")) {
        cfg->fontModDescription = parse_bool(value, cfg->fontModDescription);
    } else if (!strcasecmp(key, "show_stats")) {
        cfg->showStats = parse_bool(value, cfg->showStats);
    }
}

/* 配置文件路径、默认生成与缺失项补全。 */

#define DJUI_MODERN_CFG_FILE "djui_modern.cfg"

/* 桌面：游戏根目录；Android：fs 写入目录。两者均使用真实文件路径访问。 */
static const char* config_path(void) {
    static char buf[SYS_MAX_PATH];
    static bool sTried = false;
    if (!sTried) {
        sTried = true;
        buf[0] = '\0';
        char raw[SYS_MAX_PATH];
        raw[0] = '\0';

#if defined(__ANDROID__)
        // fs_get_write_path("") 返回带尾部分隔符的目录。
        const char* dir = fs_get_write_path("");
        if (dir != NULL && dir[0] != '\0') {
            snprintf(raw, sizeof(raw), "%s%s", dir, DJUI_MODERN_CFG_FILE);
        }
#else
        const char* dir = sys_exe_path_dir();
        if (dir != NULL && dir[0] != '\0') {
            snprintf(raw, sizeof(raw), "%s/%s", dir, DJUI_MODERN_CFG_FILE);
        }
#endif

        if (raw[0] != '\0') {
            fs_convert_path(buf, sizeof(buf), raw);
        }
    }
    return (buf[0] != '\0') ? buf : NULL;
}

static const char kDefaultCfgText[] =
"# djui_modern：现代化 DJUI 皮肤层配置\n"
"#\n"
"# 位置：Windows / macOS / Linux = 游戏根目录（与 coopdx 可执行文件同级）；\n"
"#       Android = 与 sm64config.txt 同级（游戏数据目录下的 user/ 里）。\n"
"# 删掉本文件，下次启动会自动重新生成一份带完整注释的默认配置。\n"
"# 版本更新后本文件会自动补上新增的配置项（连同说明注释），不必手动维护。\n"
"#\n"
"# 全部是 key = value 纯文本；'#' 或 ';' 开头是注释。改完需要重启游戏。\n"
"\n"
"# ---------------- 总开关 ----------------\n"
"enabled = true\n"
"\n"
"# ---------------- 形状 ----------------\n"
"# 圆角半径，单位是 DJUI 的 320x240 虚拟坐标系像素。\n"
"radius_panel   = 12     # 大面板\n"
"radius_element = 8      # 普通控件\n"
"\n"
"# 圆角形状，范围 0.0 ~ 1.0。\n"
"#   1.0 = 正圆弧\n"
"#   0.0 = 羊角螺线过渡\n"
"#   0.90 = 默认值\n"
"corner_roundness = 0.90\n"
"\n"
"# ---------------- 半透明 ----------------\n"
"panel_alpha   = 244     # 面板背景不透明度 0-255\n"
"element_alpha = 208     # 控件背景不透明度\n"
"overlay_alpha = 176     # Mod菜单中Mod条目和玩家列表中玩家条目背景的不透明度\n"
"slider_alpha  = 208     # 滑条填充不透明度\n"
"\n"
"# ---------------- 渐变 ----------------\n"
"# 在当前颜色的基础上做上亮下暗的渐变。\n"
"gradients             = true\n"
"gradient_top_boost    = 1.18   # 顶部亮度倍数\n"
"gradient_bottom_scale = 0.86   # 底部亮度倍数\n"
"\n"
"# ---------------- 边框 ----------------\n"
"# true = 显示圆角边框；false = 不显示边框。\n"
"show_borders = true\n"
"\n"
"# ---------------- 字体 ----------------\n"
"font_enabled = true\n"
"\n"
"# 字体文件路径。留空 = 按下列目录顺序自动查找任意文件名的 .ttf / .otf：\n"
"#   djui_modern/*.ttf, djui_modern/*.otf     （游戏根目录下的 djui_modern 文件夹）\n"
"#   *.ttf, *.otf                             （游戏根目录）\n"
"# 有多个字体时按文件名升序选择；找不到时使用内嵌字体。\n"
"font_path =\n"
"\n"
"# CJK 字形光栅尺寸倍率。提高该值会增加清晰度和内存占用。\n"
"font_cjk_raster_boost = 1.0\n"
"\n"
"font_bilinear = true          # 字形纹理的双线性过滤\n"
"\n"
"# true = 使用字体原生字距；false = 对齐原版点阵字体宽度。\n"
"font_native_metrics = true\n"
"\n"
"# 字体缺少字偶间距数据时，使用内置西文兜底表。\n"
"font_fallback_kerning = false\n"
"\n"
"# OpenType 连字（djui_modern 自己的文字）：\n"
"#   off      = 关闭\n"
"#   standard = 仅标准（ccmp / liga / clig / rlig，默认）\n"
"#   all      = 全部（再启用 dlig / hlig 等可选连字）\n"
"font_ligatures = standard\n"
"\n"
"# OpenType 连字（sm64iquedx 接口字体）：取值同上；连字保持字格宽度，不影响排版。\n"
"font_ligatures_iquedx = standard\n"
"\n"
"# 用 TTF 替换哪些字体槽：\n"
"#   0=Normal（DJUI 常规字体） 1=Title（DJUI 标题字体） 2=HUD 3=Aliased（DJUI 锐利字体）\n"
"#   4=CustomHUD 5=RecolorHUD 6=Special\n"
"#\n"
"# 默认替换槽 0（Normal）与槽 3（Aliased）。\n"
"font_slots = 0 3\n"
"\n"
"# Emoji 样式：\n"
"#   modern  = 内嵌彩色 Emoji 与国旗图集\n"
"#   vanilla = 原版 Emoji 贴图\n"
"emoji = modern\n"
"\n"
"# 全局字形光栅尺寸倍率 0.5 ~ 2.0，只影响清晰度和内存，不改变排版尺寸。\n"
"text_scale = 1.0\n"
"\n"
"# 玩家列表（PLAYERS 面板）是否用矢量字体。\n"
"#   true  = 矢量字体（默认）\n"
"#   false = 原版点阵字体\n"
"font_player_list = false\n"
"\n"
"# mod 列表 / mod 描述面板是否用矢量字体。语义同上。\n"
"font_mod_description = false\n"
"\n"
"# ---------------- 调试 ----------------\n"
"# 输出加载信息与每帧渲染统计。排查问题时启用。\n"
"show_stats = false\n";

/* 取下一行 [*pp, ...)，返回 false 表示已到末尾。 */
static bool cfg_next_line(const char** pp, const char** pstart, const char** pend) {
    const char* p = *pp;
    if (*p == '\0') { return false; }
    const char* nl = strchr(p, '\n');
    const char* end = (nl != NULL) ? nl : (p + strlen(p));
    *pstart = p;
    *pend = end;
    *pp = (nl != NULL) ? (nl + 1) : end;
    return true;
}

/* 提取 key = value 中的配置项名称。 */
static size_t cfg_line_key(const char* s, const char* e, const char** keyOut) {
    const char* cut = e;
    for (const char* q = s; q < e; q++) {
        if (*q == '#' || *q == ';') { cut = q; break; }
    }
    const char* eq = NULL;
    for (const char* q = s; q < cut; q++) {
        if (*q == '=') { eq = q; break; }
    }
    if (eq == NULL) { return 0; }
    const char* k0 = s;
    while (k0 < eq && isspace((unsigned char)*k0)) { k0++; }
    const char* k1 = eq;
    while (k1 > k0 && isspace((unsigned char)k1[-1])) { k1--; }
    if (k1 == k0) { return 0; }
    *keyOut = k0;
    return (size_t)(k1 - k0);
}

/* 配置文件的键值缓存。 */
struct CfgValue {
    char name[64];
    char value[320];
};

enum { CFG_VALUE_MAX = 64, CFG_TEXT_MAX = 16384 };

static struct CfgValue sCfgValues[CFG_VALUE_MAX];
static s32 sCfgValueCount = 0;

/* 记录配置项取值；同名配置项以最后一次出现为准。 */
static void cfg_value_set(const char* name, const char* value) {
    for (s32 i = 0; i < sCfgValueCount; i++) {
        if (!strcasecmp(sCfgValues[i].name, name)) {
            snprintf(sCfgValues[i].value, sizeof(sCfgValues[i].value), "%s", value);
            return;
        }
    }
    if (sCfgValueCount >= CFG_VALUE_MAX) { return; }
    snprintf(sCfgValues[sCfgValueCount].name, sizeof(sCfgValues[0].name), "%s", name);
    snprintf(sCfgValues[sCfgValueCount].value, sizeof(sCfgValues[0].value), "%s", value);
    sCfgValueCount++;
}

static const char* cfg_value_get(const char* name, size_t nameLen) {
    for (s32 i = 0; i < sCfgValueCount; i++) {
        if (strlen(sCfgValues[i].name) == nameLen &&
            !strncasecmp(sCfgValues[i].name, name, nameLen)) {
            return sCfgValues[i].value;
        }
    }
    return NULL;
}

/* 解析配置文件并写入指定配置结构。 */
static void cfg_parse_text(struct DjuiModernConfig* cfg, const char* text) {
    sCfgValueCount = 0;

    const char* p = text;
    char buf[512];
    while (*p != '\0') {
        const char* ls;
        const char* le;
        if (!cfg_next_line(&p, &ls, &le)) { break; }

        const size_t n = (size_t)(le - ls);
        if (n >= sizeof(buf)) { continue; }
        memcpy(buf, ls, n);
        buf[n] = '\0';

        char* cut = buf;
        while (*cut != '\0' && *cut != '#' && *cut != ';') { cut++; }
        *cut = '\0';

        char* eq = strchr(buf, '=');
        if (eq == NULL) { continue; }
        *eq = '\0';
        char* name = trim(buf);
        char* value = trim(eq + 1);
        if (*name == '\0') { continue; }

        cfg_value_set(name, value);
        apply_kv(cfg, name, value);
    }
}

/*
 * 用默认模板重建全文，把每个配置项的默认值换成缓存中的取值。
 * 模板之外的配置项不写入，缺失项保留模板默认值。
 */
static bool cfg_render(char* out, size_t cap) {
    size_t len = 0;
    const char* p = kDefaultCfgText;
    while (*p != '\0') {
        const char* ls;
        const char* le;
        if (!cfg_next_line(&p, &ls, &le)) { break; }

        const char* name;
        const size_t nameLen = cfg_line_key(ls, le, &name);
        const char* value = (nameLen > 0) ? cfg_value_get(name, nameLen) : NULL;

        if (value == NULL) {
            if (len + (size_t)(le - ls) + 1 >= cap) { return false; }
            memcpy(out + len, ls, (size_t)(le - ls));
            len += (size_t)(le - ls);
            out[len++] = '\n';
            continue;
        }

        const char* eq = ls;
        while (eq < le && *eq != '=') { eq++; }
        const char* vs = eq + 1;
        while (vs < le && (*vs == ' ' || *vs == '\t')) { vs++; }
        const char* ve = vs;
        while (ve < le && *ve != '#' && *ve != ';') { ve++; }
        const char* vt = ve;
        while (vt > vs && (vt[-1] == ' ' || vt[-1] == '\t')) { vt--; }

        const size_t vlen = strlen(value);
        const bool pad = (vt == vs) && (vlen > 0);
        const size_t need = (size_t)(vs - ls) + (pad ? 1u : 0u) + vlen
                          + (size_t)(le - vt) + 1u;
        if (len + need >= cap) { return false; }

        memcpy(out + len, ls, (size_t)(vs - ls));
        len += (size_t)(vs - ls);
        if (pad) { out[len++] = ' '; }
        memcpy(out + len, value, vlen);
        len += vlen;
        memcpy(out + len, vt, (size_t)(le - vt));
        len += (size_t)(le - vt);
        out[len++] = '\n';
    }
    out[len] = '\0';
    return true;
}

static bool config_write_text(const char* path, const char* text) {
    FILE* f = fopen(path, "w");
    if (f == NULL) {
        LOG_ERROR("djui_modern: could not write config to %s", path);
        return false;
    }
    fputs(text, f);
    fclose(f);
    return true;
}

static bool config_read_text(const char* path, char* text, size_t capacity, bool* truncated) {
    FILE* f = fopen(path, "r");
    if (f == NULL) { return false; }

    size_t length = 0;
    while (length + 1 < capacity) {
        if (fgets(text + length, (int)(capacity - length), f) == NULL) { break; }
        length += strlen(text + length);
    }
    *truncated = !feof(f);
    fclose(f);
    return true;
}

void djui_modern_config_load(void) {
    if (sConfigLoaded) { return; }
    sConfigLoaded = true;
    djui_modern_config_set_defaults(&gDjuiModernConfig);

    const char* path = config_path();
    if (path == NULL) {
        LOG_ERROR("djui_modern: cannot resolve game directory for djui_modern.cfg");
        return;
    }

    const char* error = NULL;
    if (!djui_modern_config_read(&gDjuiModernConfig, &error)) {
        if (error != NULL && strcmp(error, "无法读取配置文件") == 0) {
            if (config_write_text(path, kDefaultCfgText)) {
                LOG_INFO("djui_modern: wrote default config to %s", path);
            }
            return;
        }
        LOG_ERROR("djui_modern: config load failed: %s", error != NULL ? error : "unknown error");
        return;
    }

    static char current[CFG_TEXT_MAX];
    bool truncated = false;
    if (config_read_text(path, current, sizeof(current), &truncated) && !truncated) {
        static char merged[CFG_TEXT_MAX];
        if (cfg_render(merged, sizeof(merged)) && strcmp(merged, current) != 0) {
            if (config_write_text(path, merged)) {
                LOG_INFO("djui_modern: config rewritten from template -> %s", path);
            }
        }
    }
    LOG_INFO("djui_modern: loaded config from %s", path);
}

bool djui_modern_config_read(struct DjuiModernConfig* cfg, const char** error) {
    if (error != NULL) { *error = NULL; }
    if (cfg == NULL) {
        if (error != NULL) { *error = "配置数据为空"; }
        return false;
    }

    djui_modern_config_set_defaults(cfg);
    const char* path = config_path();
    if (path == NULL) {
        if (error != NULL) { *error = "无法解析配置文件路径"; }
        return false;
    }

    static char text[CFG_TEXT_MAX];
    bool truncated = false;
    if (!config_read_text(path, text, sizeof(text), &truncated)) {
        if (error != NULL) { *error = "无法读取配置文件"; }
        return false;
    }
    if (truncated) {
        if (error != NULL) { *error = "配置文件超出大小上限"; }
        return false;
    }

    cfg_parse_text(cfg, text);
    return true;
}

/* 把配置结构序列化为模板取值，供保存写回。 */
static void cfg_values_from_struct(const struct DjuiModernConfig* cfg) {
    sCfgValueCount = 0;
    char buf[320];

    cfg_value_set("enabled", cfg->enabled ? "true" : "false");

    snprintf(buf, sizeof(buf), "%.2f", cfg->radiusPanel);
    cfg_value_set("radius_panel", buf);
    snprintf(buf, sizeof(buf), "%.2f", cfg->radiusElement);
    cfg_value_set("radius_element", buf);
    snprintf(buf, sizeof(buf), "%.2f", cfg->cornerRoundness);
    cfg_value_set("corner_roundness", buf);

    snprintf(buf, sizeof(buf), "%u", (unsigned)cfg->panelAlpha);
    cfg_value_set("panel_alpha", buf);
    snprintf(buf, sizeof(buf), "%u", (unsigned)cfg->elementAlpha);
    cfg_value_set("element_alpha", buf);
    snprintf(buf, sizeof(buf), "%u", (unsigned)cfg->overlayAlpha);
    cfg_value_set("overlay_alpha", buf);
    snprintf(buf, sizeof(buf), "%u", (unsigned)cfg->sliderAlpha);
    cfg_value_set("slider_alpha", buf);

    cfg_value_set("gradients", cfg->gradients ? "true" : "false");
    snprintf(buf, sizeof(buf), "%.2f", cfg->gradientTopBoost);
    cfg_value_set("gradient_top_boost", buf);
    snprintf(buf, sizeof(buf), "%.2f", cfg->gradientBotScale);
    cfg_value_set("gradient_bottom_scale", buf);
    cfg_value_set("show_borders", cfg->showBorders ? "true" : "false");

    cfg_value_set("font_enabled", cfg->fontEnabled ? "true" : "false");
    cfg_value_set("font_path", cfg->fontPath);
    snprintf(buf, sizeof(buf), "%.2f", cfg->fontRasterBoostCJK);
    cfg_value_set("font_cjk_raster_boost", buf);
    cfg_value_set("font_bilinear", cfg->fontBilinear ? "true" : "false");
    cfg_value_set("font_native_metrics", cfg->fontNativeMetrics ? "true" : "false");
    cfg_value_set("font_fallback_kerning", cfg->fontFallbackKerning ? "true" : "false");
    cfg_value_set("font_ligatures",
                  (cfg->fontLigatures == 0) ? "off" :
                  ((cfg->fontLigatures >= 2) ? "all" : "standard"));
    cfg_value_set("font_ligatures_iquedx",
                  (cfg->fontLigaturesIquedx == 0) ? "off" :
                  ((cfg->fontLigaturesIquedx >= 2) ? "all" : "standard"));

    buf[0] = '\0';
    for (u8 i = 0; i < cfg->fontSlotCount && i < DJUI_MODERN_FONT_SLOT_COUNT; i++) {
        char piece[8];
        snprintf(piece, sizeof(piece), "%s%u", (i == 0) ? "" : " ",
                 (unsigned)cfg->fontSlots[i]);
        strncat(buf, piece, sizeof(buf) - strlen(buf) - 1);
    }
    cfg_value_set("font_slots", buf);

    cfg_value_set("emoji", cfg->emojiModern ? "modern" : "vanilla");
    snprintf(buf, sizeof(buf), "%.2f", cfg->textScale);
    cfg_value_set("text_scale", buf);
    cfg_value_set("font_player_list", cfg->fontPlayerList ? "true" : "false");
    cfg_value_set("font_mod_description", cfg->fontModDescription ? "true" : "false");
    cfg_value_set("show_stats", cfg->showStats ? "true" : "false");
}

bool djui_modern_config_save(const struct DjuiModernConfig* cfg, const char** error) {
    if (error != NULL) { *error = NULL; }
    if (cfg == NULL) {
        if (error != NULL) { *error = "配置数据为空"; }
        return false;
    }
    const char* path = config_path();
    if (path == NULL) {
        if (error != NULL) { *error = "无法解析配置文件路径"; }
        return false;
    }

    cfg_values_from_struct(cfg);

    static char merged[CFG_TEXT_MAX];
    if (!cfg_render(merged, sizeof(merged))) {
        if (error != NULL) { *error = "配置内容超出缓冲区上限"; }
        return false;
    }
    if (!config_write_text(path, merged)) {
        if (error != NULL) { *error = "配置文件写入失败"; }
        return false;
    }
    LOG_INFO("djui_modern: config saved to %s", path);
    return true;
}
