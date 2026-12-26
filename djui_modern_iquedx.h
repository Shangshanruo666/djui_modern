#pragma once
#include "pc/djui/djui.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * sm64iquedx 中文字库接口。
 *
 * 字形由 djui_modern 负责光栅化和渲染，并沿用主字体的多档分辨率机制：
 *   · 同一张字号档位表、1.25x 超采样、小字号汉字光栅下限与
 *     font_raster_boost_cjk 全部生效；
 *   · 屏幕字号按物理像素计算（320x240 逻辑像素 × 窗口高度 / 240），
 *     高分辨率窗口自动使用更高档位，双线性缩小采样。
 *
 * 排版与几何大小不变：字格仍是 16px em，基线在字格顶部下 14px（0.875em），
 * sm64iquedx 的 char_width / 行距计算不需要改动。
 *
 * 字体链：字体目录中的 *_iquedx 替换字体优先，它不支持的字形回退到内嵌
 * WenYuan Rounded SC 子集；码点表是整条字体链的并集。
 *
 * 字形码段与 sm64iquedx 的 Unifont 字库一致，从
 * DJUI_MODERN_IQUEDX_CODE_BASE 起按码点升序依次编号；字体里没有的
 * 码点返回 0。
 */

#define DJUI_MODERN_IQUEDX_CODE_BASE 0x1000
#define DJUI_MODERN_IQUEDX_CELL 16

/* 接口字体是否可用。 */
bool djui_modern_iquedx_available(void);

/* 码点对应的字形码；字体里没有这个字时返回 0。 */
u16 djui_modern_iquedx_code_for_cp(u32 cp);

/* 字形码对应的码点；未知时返回 0。连字字形码返回其首码点。 */
u32 djui_modern_iquedx_cp_for_code(u16 code);

/*
 * 在 UTF-8 文本 text 处按当前 "OpenType 连字" 设置匹配连字。
 * 成功时返回连字字形码（可直接交给 render_char / render_rect），
 * *consumedBytes 为连字消耗的字节数（对应多个码点）；未匹配返回 0。
 * 连字字形按自身的 advance 占用整数个全角字格（见 code_cells），
 * 因此可能改变后续字符的位置。
 */
u16 djui_modern_iquedx_ligature_for_text(const char* text, s32* consumedBytes);

/* 字形码占用的全角字格数：按字形 advance 四舍五入到全角字格（至少 1 格）。 */
u8 djui_modern_iquedx_code_cells(u16 code);

/* 当前接口字体名（内嵌字体名或被选中的外部字体路径）。 */
const char* djui_modern_iquedx_font_name(void);

/*
 * 在当前光标矩阵下绘制一个字格（菜单/对话框路径）。
 * 坐标与 sm64iquedx 的 16x16 字格一致：原点在字格左下，x、y ∈ [0,16]，
 * y 向上，纹理行 0 在 y=16。
 */
void djui_modern_iquedx_render_char(u16 code);

/*
 * 在屏幕坐标（320x240 逻辑像素，y 向下）绘制一个 cell×cell 的字格，
 * (x, y) 为字格左上角。cell=16 对应整格绘制，cell=12 等对应固定字格缩放。
 */
void djui_modern_iquedx_render_rect(u16 code, f32 x, f32 y, f32 cell);

/* 由 djui_modern 初始化/关闭流程调用。 */
void djui_modern_iquedx_init(void);
void djui_modern_iquedx_shutdown(void);

#ifdef __cplusplus
}
#endif
