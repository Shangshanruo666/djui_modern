#pragma once
#include "types.h"

/*
 * OpenType GSUB 连字表的最小解析器。
 *
 * 只解析 LigatureSubst（lookup type 4，含 Extension type 7 包装），
 * 覆盖字体里实际使用的连字特性：
 *   标准（standard）：ccmp、liga、clig、rlig
 *   全部（all）：再包含 dlig、hlig
 * 每个规则记录输出字形与输入字形序列（同一字体内的 glyph ID）。
 * 表在字体加载时构建一次，之后只读，可在多线程/多字体链间共享。
 */

enum {
    DJUI_MODERN_LIGATURE_OFF = 0,
    DJUI_MODERN_LIGATURE_STANDARD = 1,
    DJUI_MODERN_LIGATURE_ALL = 2,
};

#define DJUI_MODERN_LIGATURE_MAX_COMPS 8

typedef struct DjuiModernLigatureRule {
    u16 ligGlyph;
    u16 comps[DJUI_MODERN_LIGATURE_MAX_COMPS];
    u8  compCount;
    u8  tier;   // 1 = 标准特性，2 = 仅“全部”启用
} DjuiModernLigatureRule;

typedef struct DjuiModernLigatureTable {
    DjuiModernLigatureRule* rules;
    s32 count;
    s32 cap;
} DjuiModernLigatureTable;

/* 解析字体数据中的 GSUB；没有可用的连字规则时返回 NULL。 */
DjuiModernLigatureTable* djui_modern_ligature_build(const u8* data, u32 size, s32 fontOffset);
void djui_modern_ligature_free(DjuiModernLigatureTable* table);

/*
 * 在表中查找以 glyphs[0..count) 开头的连字规则。
 * 规则按字体的查找顺序存放，返回第一条完整匹配且档位允许的规则。
 */
const DjuiModernLigatureRule* djui_modern_ligature_match(
    const DjuiModernLigatureTable* table,
    const u16* glyphs,
    s32 count,
    u8 mode);
