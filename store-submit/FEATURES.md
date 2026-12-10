# 最基本功能说明（中 / 英）

> 用途：写商店 `longDescription` 时的底稿。中文给用户看，英文直接可粘；需要更长的宣传文案再自己扩。

## 中文

CPaint-C 是给 CASIO ClassPad II（fx-CP400）写的**原生 C** 像素画板，跑在 HollyHock-3 上。画布 160×240，显示 2 倍（正好 320×480），下面是工具条和色板。

**主要功能**

- **两层 alpha 图层**：每像素 8 位 alpha，第二层的半透明笔能透出第一层；每层可单独显示/隐藏、清空、压合、切换
- **笔刷**：大小 1–16、间距、透明度（一笔的上限）、Flow（每一滴加多少）；透明度 0 = 擦除
- **透明色**：取色界面的预备色里有"透明"，用它画或填充就是擦除/清空一片
- **平滑笔迹**：采样点用二次曲线连接，快速画的曲线不会变折线；采样排队不丢
- **选框**：拖框后可移动、复制、剪贴、删除、粘贴（粘贴自动偏移并选中，可直接拖）
- **缩放**：2×/3×/4×/6×/8×，6× 起有像素网格；方向键或 PAN 拖动平移
- **撤销/重做**：8 步（按脏矩形存，占用小）
- **文件**：`7` 保存工程 `.cpc`、`8` 读取（`.cpc` 或 `.bmp`）、`9` 导出 24 位 BMP；导入支持 1/4/8/16/24/32 位、调色板、自顶向下、任意尺寸缩放
- **菜单**：点画布角上的指示框或按 `CLEAR`/`0` 打开全屏菜单；`SWAP` 把指示框换到另一个角，`EXIT` 退出

**按键**：1–6 工具（画笔/橡皮/填充/取色/选框/平移）、`+/−` 笔刷大小、`EXE` 缩放、方向键平移、`=` 换层、`x` 显示隐藏当前层、`z` 撤销、`^` 重做、`7/8/9` 文件、`0`/`CLEAR` 菜单。

**要求**：fx-CP400 + HollyHock-3；`.hh3` 放在存储根目录（不要放子文件夹）；画画文件约 1 MB 空间。

**已知限制**：画布 160×240；暂无文字/渐变工具；32 位 BMP 的 alpha 忽略（按不透明导入）；不支持 RLE 压缩 BMP。

---

## English

CPaint-C is a native pixel paint program for the CASIO ClassPad II (fx-CP400), written in C against the HollyHock-3 SDK. The canvas is 160×240 shown at 2× (320×480), with the tool bar and the colour slots underneath.

**Features**

- **Two alpha layers**: 8 bit alpha per pixel, so a 50 % brush on layer 2 shows layer 1 through it. Each layer can be hidden, cleared, merged or switched on its own.
- **Brush**: size 1–16, spacing, opacity (the ceiling of one stroke) and flow (how much every stamp adds). Opacity 0 paints transparency, which means it erases.
- **Transparent colour**: the colour picker has a prepared transparent swatch; paint or fill with it to erase or clear an area.
- **Smooth strokes**: sampled touch points are joined with a quadratic curve, so fast curves stay round; samples are queued, never dropped.
- **Selection**: drag a box, then move, copy, cut, delete or paste. A paste lands next to the source, already selected and ready to drag.
- **Zoom**: 2×, 3×, 4×, 6× and 8× with a pixel grid from 6×; arrow keys or the pan tool move the view.
- **Undo / redo**: 8 steps, stored as dirty rectangles.
- **Files**: `7` saves a `.cpc` project, `8` loads a project or a `.bmp`, `9` exports a 24 bit BMP. Import handles 1/4/8/16/24/32 bpp, paletted images, top down or bottom up, and any size (scaled to the canvas).
- **Menu**: tap the box in the canvas corner or press `CLEAR` / `0` for the full screen menu. `SWAP` moves that box to the other corner, `EXIT` quits.

**Controls**: 1–6 tools (pencil, eraser, fill, picker, selection, pan), `+/-` brush size, `EXE` zoom, arrows pan, `=` switch layer, `x` show or hide the active layer, `z` undo, `^` redo, `7/8/9` file dialogs, `0`/`CLEAR` menu.

**Requirements**: CASIO ClassPad II (fx-CP400) with HollyHock-3; `cpaint.hh3` in the root of the calculator storage (not a sub folder); about 1 MB free for drawings.

**Known limitations**: 160×240 canvas; no text or gradient tool yet; 32 bit BMPs import as opaque (alpha ignored); RLE compressed BMPs are not supported.
