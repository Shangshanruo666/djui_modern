# 字体资源与生成说明

本目录保存 djui_modern 的内嵌字体文件和授权信息。运行期字体数据位于
`djui_modern_font_latin_data.h`、`djui_modern_font_cjk_data.h`、
`djui_modern_font_star_data.h`、`djui_modern_font_iquedx_data.h`、
`djui_modern_emoji_data.h` 和 `djui_modern_flag_data.h`。

## 内嵌资源

| 用途 | 文件 | 内容 | 授权 |
| --- | --- | --- | --- |
| 西文与通用标点 | `RobotoCondensed-Subset.ttf` | 116 KB，1248 个字形，853 个映射码点 | SIL OFL 1.1 |
| 中文字形补充 | `SourceHanSansSC-Subset.otf` | 12.75 MB，46973 个字形，28019 个映射码点 | SIL OFL 1.1 |
| sm64iquedx 接口字体 | `WenYuanRoundedSC-Subset.otf` | 10.45 MB，27962 个字形，27789 个映射码点（全角汉字、假名 + 21 个全角符号） | SIL OFL 1.1 |
| 星星 | `Power Star.otf` | 2 KB，2 个字形，1 个映射码位（U+007F） | SIL OFL 1.1 |
| Emoji 源字体 | `Noto-3D-128-Subset.ttf` | 13.4 MB，461 个字形，位图数据 | SIL OFL 1.1 |
| 国旗源字体 | `Noto-3D-128-flagsonly-Subset.ttf` | 6.9 MB，279 个字形，位图数据 | SIL OFL 1.1 |
| 彩色 Emoji | `djui_modern_emoji_data.h` | 512×512 PNG 图集，179 个条目 | SIL OFL 1.1 |
| 国旗 | `djui_modern_flag_data.h` | 512×512 PNG 图集，251 个条目 | SIL OFL 1.1 |

Noto 字体是图集生成的源文件，不参与运行期加载。

## 字体链

字体按注册顺序选择第一个包含目标码点的字体：

1. `font_path` 指定的外部字体。
2. 游戏目录中 `djui_modern/` 目录下的 `.ttf` 和 `.otf` 文件。
3. 游戏目录下的 `.ttf` 和 `.otf` 文件。
4. 内嵌 Roboto Condensed。
5. 内嵌 Source Han Sans SC。
6. 内嵌 Power Star。

Roboto Condensed 负责西文和通用标点。Source Han Sans SC 只保留 Roboto
子集不包含的字符，因此两份内嵌字体的 cmap 没有重叠。Power Star 只包含
U+007F，是该码位的唯一来源。

外部字体位于字体链首位，内嵌字体继续提供缺字回退。包含完整汉字的外部字体
会优先命中自身字形，不需要修改内嵌字体。文件名（去扩展名）以 `_iquedx` 结尾的
字体不参与该字体链扫描，只用于替换 sm64iquedx 接口字体（见下一节）。

## 中文字符范围

内嵌字体子集按 `make_subset_font.py` 的 `CHARSET_RANGES` 区段表收录：

| 区段 | 内容 |
| --- | --- |
| U+0020-U+007E | ASCII 可见区 |
| U+0080-U+00FF | Latin-1 Supplement |
| U+0100-U+017F | Latin Extended-A |
| U+0180-U+024F | Latin Extended-B |
| U+0400-U+04FF | Cyrillic |
| U+0500-U+052F | Cyrillic Supplement |
| U+2000-U+206F | General Punctuation |
| U+3000-U+303F | CJK 标点及全角空格 |
| U+3040-U+30FF | 平假名与片假名 |
| U+3400-U+4DBF | CJK 统一表意文字扩展 A |
| U+4E00-U+9FFF | CJK 统一表意文字（CJK Unified Ideographs） |
| U+FF01-U+FF5E | 全角形式常用子集 |
| U+FF66-U+FF9D | 半角片假名 |

`--han cjk` 即对应表中的扩展 A 与基本区。生成规则：全角标点（U+2000-U+206F /
U+3000-U+303F / U+FF01-U+FF5E 中的标点类字符，不含全角字母、数字与符号）必须由
思源黑体生成——Roboto 子集用 `--drop-fullwidth-punct` 丢弃全角标点，思源黑体
子集用 `--exclude-font` 时自动保留全角标点。Source Han Sans SC 子集最终为
28019 个映射码点和 46973 个字形，并保留 `ccmp` 的 `——` / `――` 连字规则。
`djui_modern_unicode_accepts()` 放行矢量字体链中确实有字形的码点（包括上述
全部统一表意文字），不再局限于 GB2312 字表。

## sm64iquedx 接口字体

`WenYuanRoundedSC-Subset.otf` 是 sm64iquedx 中文字库的接口字体。码点与字形码
一一对应，字形码从 `DJUI_MODERN_IQUEDX_CODE_BASE`（0x1000）起按码点升序编号，
与 sm64iquedx 的 Unifont 码段一致。字形由 djui_modern 光栅化并绘制
（`djui_modern_iquedx_render_char()` / `djui_modern_iquedx_render_rect()`），
沿用主字体的多档分辨率机制：同一档位表、1.25x 超采样、小字号汉字光栅下限
与 `font_raster_boost_cjk`，按屏幕物理像素字号取档，绘制时双线性缩小采样。
字格几何仍是 16px em、基线在格顶下 14px，排版与字号不变。

该字体的子集（`--fullwidth-only` + `--symbols-file font/iquedx-symbols.txt`）
只保留 `CHARSET_RANGES` 范围内的 CJK 全角汉字（统一表意文字扩展 A 与基本区，
共 27584 字）、日语假名（U+3040-U+30FF，平假名 90 + 片假名 94），以及
`iquedx-symbols.txt` 列出的 21 个全角符号：

```text
— （ ） ； ： ‘ ’ “ ” ？ 《 》 ， 、 。 … ！ 『 』 「 」
```

ASCII、全角拉丁字母与全角数字、半角片假名、其他符号均不在其中，
留给 sm64iquedx 自己的窄字形/别名回退。最终为 27789 个映射码点和
27962 个字形。

接口字体支持 OpenType 连字（由配置项 `font_ligatures_iquedx` 控制，默认仅标准）：
文渊圆体的 `liga` 把 `——` 合成为 2em 连字号，`dlig` 的 `！！`/`？？` 仅在“全部”
启用。接口字体的所有字符按“一个全角字符 = 一个 16px 字格”的网格排版，字格数
由字形 advance 四舍五入得到（至少 1 格）；连字不再保持被替换码点的数量，而是
按连字字形自身的 advance 占用整数个全角字格（`——` 占 2 格，`！！`/`？？` 合成后
占 1 格）。

运行期在 `djui_modern/` 与游戏根目录中查找文件名（去扩展名）以 `_iquedx`
结尾的 `.ttf`/`.otf` 字体；找到时它作为接口字体链首位，遇到其不支持的字形
回退到内嵌 WenYuan（内嵌子集始终作为最后回退加载），否则直接使用内嵌子集。
替换字体不参与 DJUI 主字体链。

## Emoji 与国旗

彩色 Emoji 和国旗使用离线生成的独立图集。Noto Emoji 的彩色字形以位图形式
存储在 `sbix` 表中，stb_truetype 无法直接光栅化这些字形，因此生成阶段将它们
提取为 RGBA 数据。

Emoji 图集包含 179 个条目。国旗图集包含 251 个条目，由两个 Regional
Indicator 字符组成一个键：

```text
key = (ri1 - 0x1F1E6) * 26 + (ri2 - 0x1F1E6)
```

两张图集使用相同的格布局，但编号相互独立。运行期分别通过升序键表进行二分查找。

Vtx.tc 使用 S10.5 定点坐标，单张图集的边长上限为 512。Emoji 与国旗分开存储，
以满足该限制。

## 重新生成字体

### Roboto Condensed

```sh
python src/pc/djui_modern/tools/make_subset_font.py \
  build/RobotoCondensed-Regular.ttf \
  src/pc/djui_modern/font/RobotoCondensed-Subset.ttf \
  --han none --drop-fullwidth-punct
```

`--drop-fullwidth-punct` 丢弃全角标点，使其由思源黑体提供。

### Source Han Sans SC

中文子集通过 `--exclude-font` 排除 Roboto 已提供的字符：

```sh
python src/pc/djui_modern/tools/make_subset_font.py \
  build/SourceHanSansSC-Regular.otf \
  src/pc/djui_modern/font/SourceHanSansSC-Subset.otf \
  --han cjk \
  --exclude-font src/pc/djui_modern/font/RobotoCondensed-Subset.ttf
```

生成器会读取 Roboto 的 cmap，并从中文候选字符中移除相同的码点；全角标点
（规则见上）不会被排除，始终由思源黑体提供。

### WenYuan Rounded SC（sm64iquedx 接口）

```sh
python src/pc/djui_modern/tools/make_subset_font.py \
  <WenYuanRoundedSC-Regular.otf> \
  src/pc/djui_modern/font/WenYuanRoundedSC-Subset.otf \
  --fullwidth-only \
  --symbols-file src/pc/djui_modern/font/iquedx-symbols.txt
```

`--fullwidth-only` 只保留 `CHARSET_RANGES` 范围内步进宽度等于 em 的全角字形；
未指定 `--symbols-file` 时收录其中全部全角字符（含全角拉丁字母、数字、假名等）。
`--symbols-file` 仅用于生成 sm64iquedx 专用字体：汉字与日语假名照常收录，其余
非汉字限定为清单中的 21 个全角符号（`font/iquedx-symbols.txt`，每行一个字符）。

### Power Star

Power Star 只包含 U+007F 码位，为 CoopDX 的星星字符提供字形。

```sh
python src/pc/djui_modern/tools/make_font_c.py \
  src/pc/djui_modern/font/Power Star.otf \
  src/pc/djui_modern/djui_modern_font_star_data.h \
  sDjuiModernStarFont DJUI_MODERN_STAR_FONT
```

### C 头文件

```sh
python src/pc/djui_modern/tools/make_font_c.py \
  src/pc/djui_modern/font/RobotoCondensed-Subset.ttf \
  src/pc/djui_modern/djui_modern_font_latin_data.h \
  sDjuiModernLatinFont DJUI_MODERN_LATIN_FONT

python src/pc/djui_modern/tools/make_font_c.py \
  src/pc/djui_modern/font/SourceHanSansSC-Subset.otf \
  src/pc/djui_modern/djui_modern_font_cjk_data.h \
  sDjuiModernCjkFont DJUI_MODERN_CJK_FONT

python src/pc/djui_modern/tools/make_font_c.py \
  src/pc/djui_modern/font/WenYuanRoundedSC-Subset.otf \
  src/pc/djui_modern/djui_modern_font_iquedx_data.h \
  sDjuiModernIqueDxFont DJUI_MODERN_IQUEDX_FONT
```

生成器使用 UTF-8 输出头文件，并写入字体文件大小和 SHA-256 摘要。

### Emoji 与国旗

```sh
python src/pc/djui_modern/tools/make_emoji_atlas.py \
  src/pc/djui_modern/font/Noto-3D-128-Subset.ttf \
  src/pc/djui_modern/djui_modern_emoji_data.h \
  --size 32 \
  --flags src/pc/djui_modern/font/Noto-3D-128-flagsonly-Subset.ttf
```

格尺寸为 32，PNG 为默认输出格式。

位图字体没有可用的字符范围，子集化范围由码点清单给出。清单已随仓库提供：

```sh
python src/pc/djui_modern/tools/make_subset_font.py \
  src/pc/djui_modern/font/Noto-3D-128-Subset.ttf \
  --codepoints src/pc/djui_modern/font/emoji-codepoints.txt

python src/pc/djui_modern/tools/make_subset_font.py \
  src/pc/djui_modern/font/Noto-3D-128-flagsonly-Subset.ttf \
  --codepoints src/pc/djui_modern/font/emoji-codepoints.txt
```

国旗字体的连字依赖 GSUB，子集化时保留全部布局特性，因此字形数量不变，
体积只减少未使用的 strike 数据。

`make_emoji_codepoints.py` 用于从完整字体重新生成码点清单，需要完整字体文件。

## 验证

确认两份内嵌字体的 cmap 没有交集：

```sh
python -c "from fontTools.ttLib import TTFont; \
a=TTFont('src/pc/djui_modern/font/RobotoCondensed-Subset.ttf'); \
b=TTFont('src/pc/djui_modern/font/SourceHanSansSC-Subset.otf'); \
print(len(set(a.getBestCmap()) & set(b.getBestCmap())))"
```

预期输出为 `0`。

使用字体探针检查汉字能否被 stb_truetype 正常打开和光栅化：

```sh
gcc -Iinclude -o /tmp/fontprobe \
  src/pc/djui_modern/tools/font_probe.c -lm
/tmp/fontprobe src/pc/djui_modern/font/SourceHanSansSC-Subset.otf
```

中文子集不包含 Roboto 已提供的 ASCII 字符，因此探针输出中
U+0041、U+0067、U+0031、U+0035、U+003F 和 U+0020 显示为 MISSING。
汉字与中文标点应正常输出尺寸和墨迹数据。

## 授权

内嵌字体和 Emoji 数据使用 SIL Open Font License 1.1。完整条款见
[OFL.txt](./OFL.txt)。

分发衍生字体时不得使用原字体的保留名称。本模块以数据文件形式内嵌原字体，
未修改字体名称，并随项目提供授权文本。
