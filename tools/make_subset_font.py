#!/usr/bin/env python3
"""将完整字体子集化到按 Unicode 区段定义的字符范围。

用法:
    python src/pc/djui_modern/tools/make_subset_font.py <源字体> <输出字体>
        [--han LEVEL] [--exclude-font PATH] [--codepoints PATH]
        [--fullwidth-only] [--keep-cps LIST] [--drop-fullwidth-punct]

收录范围由下列区段给出，覆盖中文、日文与西文的界面文本、玩家命名和
mod 文本：

    U+0020-U+007E  ASCII 可见区
    U+0080-U+00FF  Latin-1 Supplement
    U+0100-U+017F  Latin Extended-A
    U+0180-U+024F  Latin Extended-B
    U+0400-U+04FF  Cyrillic
    U+0500-U+052F  Cyrillic Supplement
    U+2000-U+206F  General Punctuation
    U+3000-U+303F  CJK 标点及全角空格
    U+3040-U+30FF  平假名与片假名
    U+3400-U+4DBF  CJK 扩展 A
    U+4E00-U+9FFF  CJK 基本区
    U+FF01-U+FF5E  全角形式常用子集
    U+FF66-U+FF9D  半角片假名

思源黑体 / 思源宋体的 OTF 通常为 15~20MB。直接内嵌为 C 头文件会膨胀到
约 4 倍（60MB+），显著增大仓库体积和构建时间。子集化后通常只剩 1~3MB。

--han 保留用于缩小汉字范围，默认 cjk：
    cjk       U+3400-U+4DBF 与 U+4E00-U+9FFF 全部汉字（默认）
    none      按区段表收录
    gb2312    GB2312 全部汉字，6763 字
    common    常用 3500 字（GB2312 一级字库），体积更小

生成规则（全角标点由中文字体提供）：
  全角标点（U+2000-U+206F / U+3000-U+303F / U+FF01-U+FF5E 中的标点类字符，
  不含全角字母、全角数字与全角符号）始终由中文字体（思源黑体）生成：
  · 用 --exclude-font 生成中文字体子集时，自动保留全角标点，不因拉丁字体
    已有这些码点而排除；
  · 生成拉丁字体子集时传入 --drop-fullwidth-punct，丢弃全角标点，使字体链
    回退到中文字体的全角标点字形。

--keep-cps 配合 --exclude-font 使用：逗号分隔的码点列表（十六进制或十进制），
这些码点即使被排除字体包含也保留在本字体中。

--exclude-font 用于排除另一字体已经提供的码点。生成中文字体子集时传入
RobotoCondensed-Subset.ttf，可避免重复内嵌 Roboto 已有的 ASCII 和标点。

--codepoints 指定码点列表文件，每行一个十进制或十六进制码点。
位图字体（sbix 表）没有可用的字符范围，需要用该选项显式给出收录范围。

--fullwidth-only 只保留全角字形（按字体度量判定：advance == unitsPerEm），
非全角字符字形直接丢弃。未指定 --symbols-file 时收录范围内的全部全角字形
（含全角拉丁字母、全角数字、假名等）。

--symbols-file 只用于生成 sm64iquedx 专用字体（配合 --fullwidth-only 使用）：
汉字（CJK 统一表意文字扩展 A 与基本区）与日语假名（U+3040-U+30FF）照常收录；
其余非汉字只保留该文件列出的全角符号（每行一个字符，空行忽略）。中文引号、
破折号、省略号等东亚宽度为歧义（A）但在中文字体中按全角设计的标点只有列入
清单才保留。不指定时行为不变（见上）。

注：子集化只影响内嵌默认字体。仍可在游戏根目录或 djui_modern/ 文件夹中
放置任意 .ttf/.otf 覆盖它。该字体在运行期完整加载，不受这里限制。
"""

import os
import sys
import unicodedata


# 收录区段。顺序与文档一致，覆盖西文、标点、假名与汉字。
CHARSET_RANGES = (
    (0x0020, 0x007E),
    (0x0080, 0x00FF),
    (0x0100, 0x017F),
    (0x0180, 0x024F),
    (0x0400, 0x04FF),
    (0x0500, 0x052F),
    (0x2000, 0x206F),
    (0x3000, 0x303F),
    (0x3040, 0x30FF),
    (0x3400, 0x4DBF),
    (0x4E00, 0x9FFF),
    (0xFF01, 0xFF5E),
    (0xFF66, 0xFF9D),
)

def gb2312_hanzi(level):
    """返回 GB2312 编码里定义的汉字集合。"""
    out = set()
    if level == "none":
        return out

    # GB2312 分 94 个区。一级字库(常用)在 16-55 区，二级字库在 56-87 区。
    hi_start, hi_end = (0xB0, 0xF8)          # 16 区 ~ 87 区
    if level == "common":
        hi_end = 0xD8                        # 只到 55 区（一级字库）

    for hi in range(hi_start, hi_end):
        for lo in range(0xA1, 0xFF):
            try:
                ch = bytes([hi, lo]).decode("gb2312")
            except UnicodeDecodeError:
                continue
            out.add(ch)
    return out


def cjk_unified_hanzi():
    """返回 U+3400-U+4DBF 与 U+4E00-U+9FFF 的全部码点。"""
    return {chr(cp) for cp in range(0x3400, 0x4DC0)} | \
           {chr(cp) for cp in range(0x4E00, 0xA000)}


def build_text(level, excluded_codepoints=None):
    chars = set()
    for lo, hi in CHARSET_RANGES:
        chars |= {chr(cp) for cp in range(lo, hi + 1)}

    if level == "cjk":
        chars |= cjk_unified_hanzi()
    elif level in ("gb2312", "common"):
        chars |= gb2312_hanzi(level)

    if excluded_codepoints:
        chars = {ch for ch in chars if ord(ch) not in excluded_codepoints}

    return "".join(sorted(chars))



def load_symbols(path):
    """读取符号白名单：每行一个（或多个）字符，返回码点集合。"""
    with open(path, encoding="utf-8") as f:
        lines = f.read().splitlines()
    cps = set()
    for line in lines:
        line = line.strip()
        if not line:
            continue
        cps.update(ord(ch) for ch in line)
    return cps


def is_han_ideograph(cp):
    """CJK 统一表意文字（扩展 A 与基本区）。"""
    return (0x3400 <= cp <= 0x4DBF) or (0x4E00 <= cp <= 0x9FFF)


def is_fullwidth_punctuation(cp):
    """全角标点：CJK 标点与全角形式中的标点类字符（不含全角字母/数字/符号）。"""
    if unicodedata.category(chr(cp))[0] != "P":
        return False
    return (0x2000 <= cp <= 0x206F) or (0x3000 <= cp <= 0x303F) or (0xFF01 <= cp <= 0xFF5E)


def is_kana(cp):
    """日语假名：平假名、片假名与片假名音标扩展（U+3040-U+30FF）。"""
    return 0x3040 <= cp <= 0x30FF


def filter_fullwidth(font, chars, symbols=None):
    """只保留全角字形：步进宽度等于 em。

    未指定 symbols 时保留全部全角字形；指定 symbols（sm64iquedx 专用字体）时
    汉字与日语假名照常保留，其余非汉字只保留 symbols 中的码点。
    """
    upem = font["head"].unitsPerEm
    cmap = font.getBestCmap() or {}
    hmtx = font["hmtx"]
    out = set()
    for ch in chars:
        cp = ord(ch)
        if symbols is not None:
            if not (is_han_ideograph(cp) or is_kana(cp)) and cp not in symbols:
                continue
        glyph = cmap.get(cp)
        if glyph is None:
            continue
        if hmtx[glyph][0] == upem:
            out.add(ch)
    return out


def parse_args(argv):
    src = None
    dst = None
    level = "cjk"
    exclude_font = None
    codepoints_file = None
    symbols_file = None
    keep_cps = set()
    drop_fullwidth_punct = False
    fullwidth_only = False
    i = 0
    while i < len(argv):
        arg = argv[i]
        if arg == "--han":
            if i + 1 >= len(argv):
                raise ValueError("--han requires a value")
            level = argv[i + 1]
            i += 2
        elif arg == "--exclude-font":
            if i + 1 >= len(argv):
                raise ValueError("--exclude-font requires a path")
            exclude_font = argv[i + 1]
            i += 2
        elif arg == "--codepoints":
            if i + 1 >= len(argv):
                raise ValueError("--codepoints requires a path")
            codepoints_file = argv[i + 1]
            i += 2
        elif arg == "--fullwidth-only":
            fullwidth_only = True
            i += 1
        elif arg == "--symbols-file":
            if i + 1 >= len(argv):
                raise ValueError("--symbols-file requires a path")
            symbols_file = argv[i + 1]
            i += 2
        elif arg == "--keep-cps":
            if i + 1 >= len(argv):
                raise ValueError("--keep-cps requires a comma-separated list")
            for tok in argv[i + 1].split(","):
                tok = tok.strip()
                if tok:
                    keep_cps.add(int(tok, 0))
            i += 2
        elif arg == "--drop-fullwidth-punct":
            drop_fullwidth_punct = True
            i += 1
        elif arg.startswith("-"):
            raise ValueError("unknown option: %s" % arg)
        elif src is None:
            src = arg
            i += 1
        elif dst is None:
            dst = arg
            i += 1
        else:
            raise ValueError("unexpected argument: %s" % arg)

    if src is None or dst is None:
        raise ValueError("source and output font paths are required")
    if level not in ("cjk", "gb2312", "common", "none"):
        raise ValueError("--han must be one of cjk/gb2312/common/none")

    return (src, dst, level, exclude_font, codepoints_file, fullwidth_only,
            symbols_file, keep_cps, drop_fullwidth_punct)


def load_codepoint_list(path):
    out = set()
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            out.add(int(line, 0))
    if not out:
        raise ValueError("no codepoints found in %s" % path)
    return out


def load_codepoints(path):
    from fontTools.ttLib import TTFont

    font = TTFont(path, lazy=True)
    try:
        return set(font.getBestCmap().keys())
    finally:
        font.close()


def main():
    try:
        (src, dst, level, exclude_font, codepoints_file, fullwidth_only,
         symbols_file, keep_cps, drop_fullwidth_punct) = parse_args(sys.argv[1:])
    except ValueError as exc:
        print("error: %s" % exc, file=sys.stderr)
        print(__doc__)
        return 1

    if not os.path.isfile(src):
        print("error: %s not found" % src, file=sys.stderr)
        return 1
        if not os.path.isfile(path):
            print("error: %s not found" % path, file=sys.stderr)
            return 1
    if exclude_font is not None and not os.path.isfile(exclude_font):
        print("error: %s not found" % exclude_font, file=sys.stderr)
        return 1
    if codepoints_file is not None and not os.path.isfile(codepoints_file):
        print("error: %s not found" % codepoints_file, file=sys.stderr)
        return 1
    if symbols_file is not None and not os.path.isfile(symbols_file):
        print("error: %s not found" % symbols_file, file=sys.stderr)
        return 1

    symbols = load_symbols(symbols_file) if symbols_file is not None else None

    from fontTools import subset
    from fontTools.ttLib import TTFont

    font = TTFont(src)
    font.recalcTimestamp = False

    excluded_codepoints = load_codepoints(exclude_font) if exclude_font else set()
    if keep_cps:
        excluded_codepoints -= keep_cps
    if exclude_font:
        # 规则：全角标点始终由中文字体生成，不因排除字体已有而移除。
        excluded_codepoints = {cp for cp in excluded_codepoints
                               if not is_fullwidth_punctuation(cp)}
    if codepoints_file is not None:
        try:
            codepoints = load_codepoint_list(codepoints_file)
        except ValueError as exc:
            print("error: %s" % exc, file=sys.stderr)
            return 1
        chars = {chr(cp) for cp in codepoints}
        if fullwidth_only:
            chars = filter_fullwidth(font, chars, symbols)
        text = "".join(sorted(chars))
        excluded_count = len(excluded_codepoints)
    else:
        try:
            text = build_text(level, excluded_codepoints)
        except ValueError as exc:
            print("error: %s" % exc, file=sys.stderr)
            return 1
        if fullwidth_only:
            text = "".join(sorted(filter_fullwidth(font, set(text), symbols)))
        excluded_count = len(excluded_codepoints)
    if drop_fullwidth_punct:
        text = "".join(ch for ch in text if not is_fullwidth_punctuation(ord(ch)))
    print("source : %s (%d bytes)" % (src, os.path.getsize(src)))
    if exclude_font:
        print("exclude: %s (%d mapped codepoints)" % (exclude_font, len(excluded_codepoints)))
    if codepoints_file:
        print("codepoints: %d entries from %s"
              % (len(text), codepoints_file))
    else:
        print("charset: %d chars (han level=%s, excluded=%d, fullwidth_only=%s%s)"
              % (len(text), level, excluded_count, fullwidth_only,
                 (", symbols=%d" % len(symbols)) if symbols is not None else ""))

    options = subset.Options()
    # 移除不参与运行期渲染的表。
    options.drop_tables += ["DSIG", "FFTM", "LTSH", "VDMX", "hdmx", "PCLT"]
    options.name_IDs = ["*"]
    options.name_legacy = True
    options.notdef_outline = True
    options.recommended_glyphs = True
    # 位图字体的连字（国旗）依赖 GSUB，保留全部布局特性。
    options.layout_features = ["*"]
    options.notdef_glyph = True
    options.recalc_timestamp = False

    before = len(font.getGlyphOrder())

    subsetter = subset.Subsetter(options=options)
    subsetter.populate(text=text)
    subsetter.subset(font)

    after = len(font.getGlyphOrder())

    out_dir = os.path.dirname(dst)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    font.save(dst)
    font.close()

    print("glyphs : %d -> %d" % (before, after))
    print("output : %s (%d bytes, %.1f%% of source)"
          % (dst, os.path.getsize(dst),
             100.0 * os.path.getsize(dst) / os.path.getsize(src)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
