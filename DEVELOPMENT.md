# djui_modern 开发与维护

本文记录模块的集成方式、上游补丁边界、渲染约束和验证流程。面向发布用户的
安装说明与配置概览见 [README.md](./README.md)，模块边界和接口清单见
[ARCHITECTURE.md](./ARCHITECTURE.md)。

## 设计原则

1. 保持 DJUI 的布局、输入、裁剪、命中检测和 Lua 行为不变。
2. 能在模块内完成的功能，不增加原版源码修改。
3. 对上游的修改只保留必要的生命周期调用、弱定义和钩子调用点。
4. 桌面与 Android 共用实现，只对确有差异的原版文件生成平台变体补丁。

## 源码树与安装

安装脚本要求目标目录是 sm64coopdx 源码树，并包含：

- `Makefile`
- `src/pc/djui/`
- `src/pc/djui/djui.c`
- `src/pc/pc_main.c`

模块在目标源码树中的固定位置是：

```text
src/pc/djui_modern/
```

默认安装流程会把模块作为 git 子模块挂载到该位置，然后应用补丁：

```sh
sh install.sh --root /path/to/sm64coopdx
sh install.sh --android --root /path/to/sm64coopdx
```

参数 `--android` 会启用 Android 分支检查、配置文件路径提示和 Android 补丁变体。
不传该参数时安装桌面版本。

位置参数为挂载子模块时使用的分支。管道方式下，补丁从克隆出的模块目录读取：

```sh
curl -LSs https://raw.githubusercontent.com/Shangshanruo666/djui_modern/main/install.sh \
  | bash -s main --root /path/to/sm64coopdx
```

以下情况使用 `--no-submodule`：

- 模块目录已经存在。
- 目标源码树不是 git 仓库。
- 安装流程不希望修改 `.gitmodules` 或索引。

```sh
cd /path/to/sm64coopdx
sh src/pc/djui_modern/install.sh --no-submodule
```

补丁安装是幂等的。脚本先检查补丁能否应用，再写入文件；已应用项由
`patches/markers.txt` 识别。

## 上游补丁边界

桌面和 Android 内容不同的原版文件各自生成一份变体补丁。

| 原版文件 | 修改 |
| --- | --- |
| `Makefile` | 将 `src/pc/djui_modern` 加入 `SRC_DIRS` |
| `src/pc/djui/djui.c` | 初始化和每帧生命周期调用 |
| `src/pc/djui/djui_rect.c` | 转发矩形绘制并标记矩形类别 |
| `src/pc/djui/djui_gfx.c` | 上报文字字号和文字所属控件 |
| `src/pc/djui/djui_hud_utils.c` | 上报 N64 屏幕空间中的 HUD 字号，文本循环使用连字簇步进钩子 |
| `src/pc/djui/djui_unicode.c` | 放行模块能够渲染的字符（Emoji、国旗与矢量字体覆盖的汉字等） |
| `src/pc/djui/djui_text.c` | 上报新建文字节点，文本循环使用连字簇步进钩子 |
| `src/pc/djui/djui_inputbox.c` | 写入控件类别，输入框排版循环使用连字簇步进钩子 |
| `src/pc/djui/djui_base.h` | 增加 `DjuiBaseType` 枚举和类别字段 |
| `src/pc/djui/djui_base.c` | 初始化节点类别 |
| `src/pc/djui/djui_button.c` 等控件构造函数 | 写入控件和内部矩形类别 |
| `src/pc/djui/djui_panel_menu_options.c` | 调用设置面板入口钩子 |
| `src/pc/gfx/gfx_dxgi.cpp` | 合并 Windows UTF-16 代理对并转换 UTF-8 |
| `src/pc/gfx/gfx_pc.c` | 支持大尺寸 RGBA32 纹理上传 |

钩子声明仍写在调用它的 `.c` 文件中。控件类别属于原版数据结构，枚举和字段位于
`djui_base.h`。

### 弱符号

模块缺席时，原版文件仍需要正常编译和链接，因此各钩子在原版 `.c` 文件中提供
空定义：

```c
#if defined(__GNUC__)
__attribute__((weak))
#endif
bool djui_modern_rect_override(struct DjuiBase* base) {
    (void)base;
    return false;
}
```

`weak` 只写在空定义上。不要把 `weak` 加到声明上，否则模块内的强定义也可能被
降级，链接后可能静默选中空实现。

### 初始化顺序

`djui_modern_init()` 必须在 `djui_init()` 创建第一个文字节点之前调用。
`djui_text_create()` 会保存当前 `gDjuiFonts[slot]` 指针；如果模块稍后才替换
字体槽，已创建节点仍会持有原版字体指针。

## 模块结构

```text
src/pc/djui_modern/
├── djui_modern.c                 生命周期、主题、矩形接管
├── djui_modern_rrect.c           圆角轮廓、遮罩、边框、顶点池
├── djui_modern_font.c            DjuiFont 适配器和槽位安装
├── djui_modern_font_atlas.c      TTF/OTF 光栅化和字形纹理
├── djui_modern_iquedx.c          sm64iquedx 中文字库接口（多档光栅与渲染）
├── djui_modern_config.c          配置读取、保存和默认文件维护
├── djui_modern_settings.c        原版 DJUI 设置面板
├── djui_modern_lang.c            模块语言表查询
├── lang/                         模块界面文本与配置项说明
├── djui_modern_gbi.h             模块私有 display list 宏
├── *_data.h                      生成的字体、Emoji 和国旗数据
├── font/                         内嵌字体和授权信息
├── patches/                      生成的上游补丁
├── tools/                        补丁与字体资源生成工具
└── install.sh                    桌面与 Android 安装脚本
```

## 渲染流程

### 矩形接管

DJUI 的矩形填充集中在 `djui_rect_render()`。模块在函数入口调用：

```c
if (djui_modern_rect_override(base)) {
    return true;
}
```

返回 true 时，模块已经输出矩形；返回 false 时，原版实现继续执行。

接管点位于原版设置颜色之后，因此模块读取到的是当前帧实际的颜色、透明度、
渐变和交互状态。原版淡出效果不需要在模块中重新模拟。

### 控件类别

`DjuiBase.type` 只记录无法从原版结构可靠推断的角色：

- 滑条轨道通过 `SLIDER_FILL` 子节点识别并按比例统一绘制。
- `CHECKBOX_FRAME` 及其子节点交回原版绘制。
- `PANEL` 使用面板圆角和投影。
- 按钮面、输入框、选择框和绑定按钮使用普通控件圆角。

新增复合控件时，在构造函数中设置顶层控件和每个可见矩形子节点的类别。模块不
通过宽高、颜色、父节点是否可交互或子节点数量推断控件类型。

### 主题处理

模块不维护主题调色板。`pre_render` 只保存原版 alpha，并按设置重新缩放 alpha；
RGB 与边框颜色始终沿用原版写入的数据，悬停和按下高亮也由原版状态逻辑决定。

`djui_modern_pre_render()` 遍历当前 DJUI 控件树，将控件颜色映射为以下方案：

- 可交互元素。
- 半透明覆盖层。
- 面板背景。
- 次级面板或段落背景。
- 带自定义色相的填充。
- 自绘底板容器。

映射结果记录在 `sThemedMap` 中。后续帧只更新悬停、按下、禁用和透明度状态，
不会基于模块已修改过的颜色重复推导，避免颜色逐帧衰减。

### 圆角几何

圆角轮廓采用“羊角螺线 + 正圆弧 + 羊角螺线”：

- `corner_roundness = 1` 时退化为正圆弧。
- `corner_roundness = 0` 时全程使用羊角螺线。
- 默认值 `0.90` 保留圆的中段，并在与直边相接处平滑过渡曲率。

可见形状由 64x64 RGBA 遮罩承载，颜色由顶点色提供。主填充使用 4x6 顶点网格，
一次填充输出 24 个顶点和 9 个四边形。

圆角半径最终受下列条件限制：

- 配置半径。
- 元素短边的一半。
- `RRECT_MAX_RADIUS`，当前为 24 个 DJUI 坐标单位。

圆角遮罩纹理地址固定，运行期只上传一次。顶点来自预分配对象池，每帧重置，
正常绘制路径不在帧内分配内存。

### 边框

原版方角边框由模块接管，避免同一控件同时出现方角外框和圆角填充。

圆角边框由轮廓环带生成：

- 实心环带负责主要边框颜色。
- 内外羽化环带减小弧线边缘的锯齿。
- 边框沿轮廓向外生长，配置半径代表可见圆角半径。

关闭 `show_borders` 时，模块不绘制边框。

### 滑条

滑条轨道从边框内沿开始绘制。填充比例取 `SLIDER_FILL` 的相对宽度，左端半径
由外轮廓半径减去有效边框宽度得到，与边框内沿半径一致。常规值先绘制左圆角帽，
再从圆角切点铺整高直段，右端保持垂直截止并由最后绘制的边框裁出右圆角；短
填充直接按左圆角曲线裁剪。满值改用完整圆角内框，不保留右端截面。
矢量字体开启时，设置面板的反色前景文字保持完整轨道宽度并居中，由填充区域
负责裁剪，避免明暗数字错位或短填充裁出字形残片。

## 字体流程

### 字体槽

模块替换 `gDjuiFonts` 中由 `font_slots` 指定的槽位。

| 槽位 | 名称 | 说明 |
| --- | --- | --- |
| 0 | Normal | DJUI 常规字体 |
| 1 | Title | DJUI 标题字体 |
| 2 | HUD | HUD 字体 |
| 3 | Aliased | DJUI 锐利字体 |
| 4 | CustomHUD | 自定义 HUD 字体 |
| 5 | RecolorHUD | 重着色 HUD 字体 |
| 6 | Special | 特殊字体 |

默认替换槽 0 和槽 3。

其他槽位保持原版艺术字或 HUD 字形。崩溃界面使用原版字体的布局假设，因此
模块在 `gDjuiDisabled` 状态下交回原版字体回调和度量。

### 字号来源

`DjuiFont` 的绘制回调不直接接收字号。模块通过原版字号转换函数上报当前值：

- `djui_gfx_size_translate()` 覆盖 DJUI 控件和输入框文字。
- `djui_hud_utils.c` 的 N64 分支覆盖 HUD 文字。

上报名称为矩阵字号。字体后端根据窗口高度换算为屏幕 em 像素，再选择光栅档位。

### 字体链

字体按以下顺序加载：

1. `font_path` 指定的外部字体。
2. 游戏目录下 `djui_modern/` 中的 `.ttf` 或 `.otf`。
3. 游戏目录中的 `.ttf` 或 `.otf`。
4. 内嵌 Roboto Condensed、Source Han Sans SC 和 Power Star。

Power Star 只包含 U+007F 码位，为 CoopDX 的星星字符提供字形。

每个码点使用字体链中第一个包含该字形的字体。外部字体不会屏蔽内嵌字体的缺字
回退。文件名（去扩展名）以 `_iquedx` 结尾的字体不参与字体链扫描。

### sm64iquedx 接口字体

`djui_modern_iquedx_*`（`djui_modern_iquedx.h`）向 sm64iquedx 提供中文字库接口：
码点与字形码映射由接口字体决定，字形由 djui_modern 光栅化并绘制
（`djui_modern_iquedx_render_char()` 走光标矩阵路径，
`djui_modern_iquedx_render_rect()` 走屏幕坐标路径），用于替换 sm64iquedx
自身的中文字库。接口字体默认使用内嵌的 `WenYuanRoundedSC-Subset.otf`
（由 `--fullwidth-only --symbols-file font/iquedx-symbols.txt` 生成：只保留
全角汉字、日语假名与 `font/iquedx-symbols.txt` 中的 20 个全角符号）；如果 `djui_modern/`
或游戏根目录中存在文件名（去扩展名）以 `_iquedx` 结尾的 `.ttf`/`.otf`，
则把它放在字体链首位，其不支持的字形回退到内嵌 WenYuan（内嵌字体始终加载
作为最后回退）。

字形码与码点一一对应，从 `DJUI_MODERN_IQUEDX_CODE_BASE`（0x1000）起按码点
升序编号，码段与 sm64iquedx 的 Unifont 字库一致。光栅化复用主字体的多档分辨率
机制（`djui_modern_font_atlas_raster_tier()`：同一档位表、1.25x 超采样、小字号
汉字光栅下限 40px、`font_raster_boost_cjk`），按屏幕物理像素字号取档，绘制时
以双线性缩小采样。字格几何仍是 16px em、基线在格顶下 14px，排版与字号不变。

### 字形纹理

每个 `(字符, 光栅档位)` 使用一张独立的二次幂 RGBA32 纹理。纹理生成后不再修改，
因此 `gfx_pc` 以纹理数据地址为键的缓存可以安全复用。

主要限制：

- 单张字形纹理边长上限为 512。
- `Vtx.tc` 使用 S10.5 定点坐标，UV 不能超过 32767。
- 全部字形纹理预算上限为 128 MiB。
- 连续使用同一纹理时跳过重复绑定。

测量与绘制使用同一档位计算。`char_width()` 是无状态接口，并通过前瞻下一个
字符计算字偶间距。

### 文字裁剪

DJUI 按名义字格计算纹理裁剪比例：

```text
字格 = DjuiFont.charWidth × DjuiFont.charHeight
```

模块的字形四边形表示墨迹区域，与名义字格尺寸不同。`glyph_fix_pending_clip()`
将水平裁剪比例换算到墨迹四边形坐标，使裁剪边界落在与原版相同的位置。

垂直裁剪默认允许文字上下溢出控件。聊天框依赖裁剪隐藏滚出可见区的行，因此
仍保留垂直硬裁剪。

### Emoji 和国旗

彩色 Emoji 和国旗使用离线生成的 RGBA 图集。Emoji 与国旗分成两张 512x512 图集，
分别通过升序码点表查找。

国旗由两个 Regional Indicator 组成。DJUI 逐字符调用字体回调，因此模块在
`char_width()` 和 `render_char()` 中跟踪配对：

- 每面国旗的第一个字符负责宽度和绘制。
- 第二个字符宽度为零且不输出几何。
- 下一个字符继续沿用上一字符的结束指针，避免跨字符串误配对。

Windows 的非 BMP 输入经 `gfx_dxgi_on_text_input()` 合并 UTF-16 代理对，再按
UTF-8 发送给 DJUI。`djui_unicode_accepts()` 放行模块能够渲染的字符：Emoji 和
国旗，以及矢量字体链中有字形的码点（含 U+4E00-U+9FFF CJK 统一表意文字）。

### OpenType 连字

`djui_modern_ligature.c` 从字体数据解析 GSUB 的 LigatureSubst（lookup type 4，
含 Extension type 7 包装），只保留连字相关特性：

- `standard`（默认）：`ccmp`、`liga`、`clig`、`rlig`。
- `all`：在标准之上增加 `dlig`、`hlig`。
- `off`：不启用连字。

连字规则由实际渲染这些字符的字体决定：首字符由字体链里哪个字体显示，
就只查该字体的 GSUB 表，并要求后续字符也属于同一字体。命中的连字规则用合成
字形键（face + glyph ID）加入字符集并复用现有的字形槽、档位与纹理缓存；
`char_width()` 返回连字字形的 advance，`render_char()` 绘制连字字形。
`djui_modern_font_atlas_next_char()` 返回一个排版簇之后的字符指针，上游文本
循环通过 `djui_modern_next_char()` 钩子跳过被连字消耗的后续码点，因此测量、
换行、渲染三者一致。

生成脚本的规则：全角标点（U+2000-U+206F / U+3000-U+303F / U+FF01-U+FF5E 中的
标点类字符，不含全角字母、数字与符号）必须由思源黑体生成。Roboto 子集用
`--drop-fullwidth-punct` 丢弃全角标点；思源黑体子集用 `--exclude-font` 时自动
保留全角标点，从而 `——` / `――` 的 `ccmp` 连字规则和全角省略号等标点字形都在
思源黑体中，字体链自然选中它们。

sm64iquedx 接口字体使用独立的 `font_ligatures_iquedx` 配置，同样解析 GSUB 并
暴露 `djui_modern_iquedx_ligature_for_text()` 与 `djui_modern_iquedx_code_cells()`。
接口字体的所有字符按“一个全角字符 = 一个 16px 字格”的网格排版：
`djui_modern_iquedx_code_cells()` 返回字形占用的全角字格数（字形 advance 四舍五入
到全角字格，至少 1 格），sm64iquedx 的 `sm64iquedx_char_width` / `char_width_of`
按 `16 × cells` 计算。连字不再保持被替换码点的数量，而按连字字形自身的 advance
占用整数格（例如 `——` 占 2 格，`！！`/`？？` 合成为 `‼`/`⁇` 后占 1 格），字形
advance 小于占用格宽时在格内居中绘制。文渊圆体子集里 `——` 走 `liga`，`！！` /
`？？` 走 `dlig`（仅在“全部”启用）。

## 配置

配置文件名为 `djui_modern.cfg`。

- 桌面端位于可执行文件同级。
- Android 端位于游戏数据目录，与 `dynos/`、`mods/` 同级。

文件不存在时生成完整默认配置。文件已存在时只追加缺失键，不重写现有值。

| 配置项 | 默认值 | 说明 |
| --- | --- | --- |
| `enabled` | `true` | 模块总开关 |
| `radius_panel` | `12` | 大面板圆角 |
| `radius_element` | `8` | 普通控件圆角 |
| `corner_roundness` | `0.90` | 圆角过渡形状，范围 0 到 1 |
| `panel_alpha` | `244` | 面板不透明度 |
| `element_alpha` | `208` | 控件不透明度 |
| `overlay_alpha` | `176` | Mod菜单中Mod条目和玩家列表中玩家条目背景的不透明度 |
| `gradients` | `true` | 是否使用轻微渐变 |
| `gradient_top_boost` | `1.18` | 顶部亮度倍率 |
| `gradient_bottom_scale` | `0.86` | 底部亮度倍率 |
| `show_borders` | `true` | 是否绘制圆角边框 |
| `font_enabled` | `true` | 是否启用矢量字体 |
| `font_path` | 空 | 外部字体路径 |
| `font_cjk_raster_boost` | `1.0` | CJK 光栅尺寸倍率 |
| `font_bilinear` | `true` | 字形是否使用双线性过滤 |
| `font_native_metrics` | `true` | 使用字体原生西文宽度 |
| `font_fallback_kerning` | `false` | 字体无字偶数据时使用内置表 |
| `font_ligatures` | `standard` | OpenType 连字（djui_modern 自己的文字）：`off` 关 / `standard` 仅标准 / `all` 全部 |
| `font_ligatures_iquedx` | `standard` | OpenType 连字（sm64iquedx 接口字体）：`off` 关 / `standard` 仅标准 / `all` 全部 |
| `font_slots` | `0 3` | 替换的字体槽 |
| `emoji` | `modern` | `modern` 或 `vanilla` |
| `text_scale` | `1.0` | 全局字形光栅倍率，范围 0.5 到 2.0 |
| `font_player_list` | `false` | 玩家列表是否使用矢量字体 |
| `font_mod_description` | `false` | mod 列表和描述是否使用矢量字体 |
| `show_stats` | `false` | 输出矩形、字体和 display list 诊断 |

## 内嵌资源

字体子集和 Emoji 图集由 `tools/` 中的脚本生成：

```sh
# 子集化
python src/pc/djui_modern/tools/make_subset_font.py \
  build/RobotoCondensed-Regular.ttf \
  src/pc/djui_modern/font/RobotoCondensed-Subset.ttf --han none --drop-fullwidth-punct

python src/pc/djui_modern/tools/make_subset_font.py \
  build/SourceHanSansSC-Regular.otf \
  src/pc/djui_modern/font/SourceHanSansSC-Subset.otf \
  --han cjk \
  --exclude-font src/pc/djui_modern/font/RobotoCondensed-Subset.ttf

# sm64iquedx 接口字体：只保留全角汉字与白名单里的 20 个全角符号
python src/pc/djui_modern/tools/make_subset_font.py \
  <WenYuanRoundedSC-Regular.otf> \
  src/pc/djui_modern/font/WenYuanRoundedSC-Subset.otf \
  --fullwidth-only \
  --symbols-file src/pc/djui_modern/font/iquedx-symbols.txt

# 转换为 C 头文件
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

# Emoji 和国旗图集
python src/pc/djui_modern/tools/make_emoji_atlas.py \
  src/pc/djui_modern/font/Noto-3D-128-Subset.ttf \
  src/pc/djui_modern/djui_modern_emoji_data.h \
  --size 32 \
  --flags src/pc/djui_modern/font/Noto-3D-128-flagsonly-Subset.ttf
```

来源、授权和字表范围见 [font/README.md](./font/README.md)。

## 补丁生成

需要两份未修改的上游源码树作为基准：

- 桌面分支。
- Android 分支。

在已安装模块的源码树根目录执行：

```sh
python src/pc/djui_modern/tools/make_patches.py \
  --upstream /path/to/upstream-desktop \
  --upstream-android /path/to/upstream-android \
  --current .
```

脚本只处理 `TARGET_FILES` 中的文件，并重新生成：

- `patches/*.patch`
- 平台变体 `*.android.patch`
- `patches/markers.txt`

不要在补丁目录中手工维护额外修改。

## 构建与验证

### 桌面增量构建

MSYS2 环境需要先选择工具链目录：

```sh
export PATH="/ucrt64/bin:/mingw64/bin:$PATH"
make -j2
```

至少确认：

- `src/pc/djui_modern` 下的 `.c` 文件完成编译。
- 可执行文件完成链接。
- 启动日志出现 `djui_modern` 初始化信息。
- 主菜单、聊天栏、输入框、滑条和弹窗显示正常。

### 补丁检查

桌面：

```sh
sh install.sh --root /path/to/desktop-tree --no-submodule --dry-run
```

Android：

```sh
sh install.sh --android --root /path/to/android-tree --no-submodule --dry-run
```

在临时克隆或可恢复的源码树中测试。测试结束后恢复原版仓库，避免测试补丁进入
上游对照目录。

### 重点回归项

- 首次创建文字节点时已经安装字体槽。
- 点击、悬停、禁用和淡出颜色正常。
- 聊天消息滚出可见区后被正确裁剪。
- 普通控件的下伸字母和汉字不会被垂直裁掉。
- 滑条填充位于边框内沿，左右圆角与边框内沿一致，右端为垂直截面。
- 浮点配置滑条显示整数原值，说明面板显示对应的单位换算。
- 输入框可以输入中文（含 U+4E00-U+9FFF CJK 统一表意文字）、Emoji 和国旗。
- 崩溃界面仍使用原版等宽字体。
- 桌面和 Android 补丁均无失败项。

## 已知限制

- 圆角半径受 `RRECT_MAX_RADIUS` 和控件短边限制。
- 字形纹理最长边为 512，单字形不能继续提高分辨率。
- 字形纹理总预算为 128 MiB，超出后不再光栅化新字形。
- 内嵌中文字体覆盖 CJK 统一表意文字（扩展 A 与基本区）、假名、中文标点和全角形式；
  扩展 B 及以后的码点需要外部完整字体。
- sm64iquedx 接口字体只保留 CJK 统一表意文字（扩展 A 与基本区）、日语假名（U+3040-U+30FF）和 `font/iquedx-symbols.txt` 中的 20 个全角符号；ASCII、全角拉丁字母/数字、半角片假名及其他符号不在其中。
- Emoji 和国旗来自固定离线图集，新增字符需要重新生成数据头文件。
- Android 构建需要完整的 Android 分支和对应工具链。
- `show_stats` 会输出较多日志，只用于诊断。
