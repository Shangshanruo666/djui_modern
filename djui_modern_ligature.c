#include <stdlib.h>
#include <string.h>
#include "djui_modern_ligature.h"

/* 大端读取，所有访问都带边界检查（字体数据可能被外部替换为任意文件）。 */
static bool rd8(const u8* d, u32 size, u32 off, u8* out) {
    if (off >= size) { return false; }
    *out = d[off];
    return true;
}

static bool rd16(const u8* d, u32 size, u32 off, u16* out) {
    if (off + 2 > size) { return false; }
    *out = (u16)(((u16)d[off] << 8) | (u16)d[off + 1]);
    return true;
}

static bool rd32(const u8* d, u32 size, u32 off, u32* out) {
    if (off + 4 > size) { return false; }
    *out = ((u32)d[off] << 24) | ((u32)d[off + 1] << 16)
         | ((u32)d[off + 2] << 8) | (u32)d[off + 3];
    return true;
}

static bool tag_eq(const u8* d, u32 size, u32 off, const char* tag) {
    if (off + 4 > size) { return false; }
    return d[off] == (u8)tag[0] && d[off + 1] == (u8)tag[1]
        && d[off + 2] == (u8)tag[2] && d[off + 3] == (u8)tag[3];
}

/* 特性标签 → 启用档位：0 = 不参与连字，1 = 标准，2 = 全部。 */
static u8 feature_tier(const u8* d, u32 size, u32 off) {
    if (tag_eq(d, size, off, "ccmp") || tag_eq(d, size, off, "liga")
        || tag_eq(d, size, off, "clig") || tag_eq(d, size, off, "rlig")) {
        return 1;
    }
    if (tag_eq(d, size, off, "dlig") || tag_eq(d, size, off, "hlig")) {
        return 2;
    }
    return 0;
}

/* 在 sfnt 目录中查找表偏移（相对 fontStart）。 */
static bool find_table(const u8* d, u32 size, u32 fontStart, const char* tag, u32* offOut, u32* lenOut) {
    u16 numTables = 0;
    if (!rd16(d, size, fontStart + 4, &numTables)) { return false; }
    const u32 recBase = fontStart + 12;
    for (u32 i = 0; i < numTables; i++) {
        const u32 rec = recBase + i * 16;
        if (rec + 16 > size) { return false; }
        if (!tag_eq(d, size, rec, tag)) { continue; }
        u32 off = 0, len = 0;
        if (!rd32(d, size, rec + 8, &off) || !rd32(d, size, rec + 12, &len)) { return false; }
        if (off >= size || off + len > size) { return false; }
        *offOut = off;
        *lenOut = len;
        return true;
    }
    return false;
}

/* Coverage 表中第 index 个字形的 glyph ID。 */
static bool coverage_glyph_at(const u8* d, u32 size, u32 cov, u32 index, u16* out) {
    u16 format = 0;
    if (!rd16(d, size, cov, &format)) { return false; }
    if (format == 1) {
        u16 count = 0;
        if (!rd16(d, size, cov + 2, &count)) { return false; }
        if (index >= count) { return false; }
        return rd16(d, size, cov + 4 + index * 2, out);
    }
    if (format == 2) {
        u16 rangeCount = 0;
        if (!rd16(d, size, cov + 2, &rangeCount)) { return false; }
        for (u32 i = 0; i < rangeCount; i++) {
            const u32 rec = cov + 4 + i * 6;
            u16 start = 0, end = 0, startIdx = 0;
            if (!rd16(d, size, rec, &start) || !rd16(d, size, rec + 2, &end)
                || !rd16(d, size, rec + 4, &startIdx)) {
                return false;
            }
            if (index < startIdx) { return false; }
            if (index < (u32)startIdx + (u32)(end - start) + 1u) {
                *out = (u16)(start + (index - startIdx));
                return true;
            }
        }
    }
    return false;
}

static bool rule_append(DjuiModernLigatureTable* t, const DjuiModernLigatureRule* rule) {
    if (t->count >= t->cap) {
        const s32 next = (t->cap == 0) ? 8 : t->cap * 2;
        DjuiModernLigatureRule* grown = (DjuiModernLigatureRule*)realloc(
            t->rules, (size_t)next * sizeof(DjuiModernLigatureRule));
        if (grown == NULL) { return false; }
        t->rules = grown;
        t->cap = next;
    }
    t->rules[t->count++] = *rule;
    return true;
}

/* 解析一个 LigatureSubst (format 1) 子表。 */
static void parse_ligature_subst(const u8* d, u32 size, u32 st, u8 tier,
                                 DjuiModernLigatureTable* out) {
    u16 format = 0;
    if (!rd16(d, size, st, &format) || format != 1) { return; }

    u16 covOff = 0, setCount = 0;
    if (!rd16(d, size, st + 2, &covOff) || !rd16(d, size, st + 4, &setCount)) { return; }
    const u32 cov = st + covOff;
    if (cov >= size) { return; }

    for (u32 i = 0; i < setCount; i++) {
        u16 setOff = 0;
        if (!rd16(d, size, st + 6 + i * 2, &setOff)) { return; }
        const u32 set = st + setOff;
        u16 ligCount = 0;
        if (!rd16(d, size, set, &ligCount)) { return; }

        u16 firstGlyph = 0;
        if (!coverage_glyph_at(d, size, cov, i, &firstGlyph)) { continue; }

        for (u32 j = 0; j < ligCount; j++) {
            u16 ligOff = 0;
            if (!rd16(d, size, set + 2 + j * 2, &ligOff)) { break; }
            const u32 lig = set + ligOff;
            u16 ligGlyph = 0, compCount = 0;
            if (!rd16(d, size, lig, &ligGlyph) || !rd16(d, size, lig + 2, &compCount)) { break; }
            if (compCount < 2 || compCount > DJUI_MODERN_LIGATURE_MAX_COMPS) { continue; }

            DjuiModernLigatureRule rule;
            memset(&rule, 0, sizeof(rule));
            rule.ligGlyph = ligGlyph;
            rule.compCount = (u8)compCount;
            rule.tier = tier;
            rule.comps[0] = firstGlyph;

            bool ok = true;
            for (u32 k = 1; k < compCount; k++) {
                u16 comp = 0;
                if (!rd16(d, size, lig + 4 + (k - 1) * 2, &comp)) { ok = false; break; }
                rule.comps[k] = comp;
            }
            if (!ok) { break; }
            if (!rule_append(out, &rule)) { return; }
        }
    }
}

DjuiModernLigatureTable* djui_modern_ligature_build(const u8* data, u32 size, s32 fontOffset) {
    if (data == NULL || fontOffset < 0 || (u32)fontOffset >= size) { return NULL; }

    u32 gsub = 0, gsubLen = 0;
    if (!find_table(data, size, (u32)fontOffset, "GSUB", &gsub, &gsubLen)) { return NULL; }

    u16 featureOff = 0, lookupOff = 0;
    if (!rd16(data, size, gsub + 6, &featureOff) || !rd16(data, size, gsub + 8, &lookupOff)) {
        return NULL;
    }

    const u32 featureList = gsub + featureOff;
    const u32 lookupList  = gsub + lookupOff;

    u16 featureCount = 0;
    if (!rd16(data, size, featureList, &featureCount)) { return NULL; }

    u16 lookupCount = 0;
    if (!rd16(data, size, lookupList, &lookupCount)) { return NULL; }
    if (lookupCount == 0) { return NULL; }

    u8* lookupTier = (u8*)calloc(lookupCount, 1);
    if (lookupTier == NULL) { return NULL; }

    /* 收集选中特性引用的 lookup，并记录其所需档位（同一 lookup 被多特性引用取较高档位）。 */
    for (u32 i = 0; i < featureCount; i++) {
        const u32 rec = featureList + 2 + i * 6;
        const u8 tier = feature_tier(data, size, rec);
        if (tier == 0) { continue; }
        u16 featOff = 0;
        if (!rd16(data, size, rec + 4, &featOff)) { continue; }
        const u32 feat = featureList + featOff;
        u16 count = 0;
        if (!rd16(data, size, feat + 2, &count)) { continue; }
        for (u32 j = 0; j < count; j++) {
            u16 idx = 0;
            if (!rd16(data, size, feat + 4 + j * 2, &idx)) { break; }
            if (idx >= lookupCount) { continue; }
            if (tier > lookupTier[idx]) { lookupTier[idx] = tier; }
        }
    }

    DjuiModernLigatureTable* table = (DjuiModernLigatureTable*)calloc(1, sizeof(*table));
    if (table == NULL) {
        free(lookupTier);
        return NULL;
    }

    for (u32 i = 0; i < lookupCount; i++) {
        const u8 tier = lookupTier[i];
        if (tier == 0) { continue; }

        u16 lookupType = 0, subCount = 0;
        const u32 lookupOffAbs = lookupList + 0; // placeholder for clarity below
        (void)lookupOffAbs;
        u16 loOff = 0;
        if (!rd16(data, size, lookupList + 2 + i * 2, &loOff)) { continue; }
        const u32 lo = lookupList + loOff;
        if (!rd16(data, size, lo, &lookupType) || !rd16(data, size, lo + 4, &subCount)) {
            continue;
        }
        if (lookupType != 4 && lookupType != 7) { continue; }

        for (u32 s = 0; s < subCount; s++) {
            u16 stOff = 0;
            if (!rd16(data, size, lo + 6 + s * 2, &stOff)) { break; }
            u32 st = lo + stOff;
            u32 type = lookupType;

            if (type == 7) {
                u16 extFormat = 0, extType = 0;
                u32 extOff = 0;
                if (!rd16(data, size, st, &extFormat) || extFormat != 1) { continue; }
                if (!rd16(data, size, st + 2, &extType) || !rd32(data, size, st + 4, &extOff)) {
                    continue;
                }
                type = extType;
                st = st + extOff;
            }
            if (type != 4) { continue; }
            parse_ligature_subst(data, size, st, tier, table);
        }
    }

    free(lookupTier);

    if (table->count == 0) {
        free(table->rules);
        free(table);
        return NULL;
    }
    return table;
}

void djui_modern_ligature_free(DjuiModernLigatureTable* table) {
    if (table == NULL) { return; }
    free(table->rules);
    free(table);
}

const DjuiModernLigatureRule* djui_modern_ligature_match(
    const DjuiModernLigatureTable* table,
    const u16* glyphs,
    s32 count,
    u8 mode) {
    if (table == NULL || table->rules == NULL || glyphs == NULL) { return NULL; }
    if (mode == DJUI_MODERN_LIGATURE_OFF || count < 2) { return NULL; }

    for (s32 i = 0; i < table->count; i++) {
        const DjuiModernLigatureRule* r = &table->rules[i];
        if (r->tier > mode) { continue; }
        if ((s32)r->compCount > count) { continue; }
        if (r->comps[0] != glyphs[0]) { continue; }
        bool ok = true;
        for (s32 k = 1; k < (s32)r->compCount; k++) {
            if (r->comps[k] != glyphs[k]) { ok = false; break; }
        }
        if (ok) { return r; }
    }
    return NULL;
}
