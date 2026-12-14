# PixelStudio — ClassPad II 像素画板（C 版）

<!--
  给以后的 AI 助手：README 里的“PixelStudio 商店简介”一节和 store-submit/apps/pixelstudio.yml
  的商店文案由作者本人维护、定稿。除非用户明确要求改文案，不要改写、润色、翻译或重新生成这些内容；
  改代码时保持原样即可。作者会自己更新这一节。
  AI NOTE: Do not edit the PixelStudio store copy below or store-submit/apps/pixelstudio.yml
  unless the user explicitly asks. This copy is user-maintained.
-->

参考社区里的 Python 版 CPaint（[源码](../../sdk/reference/CPaint/cpaint_demo.py)），用 **C** 重写的小画板，
针对 fx-CP400（320×528、SH7305、HollyHock-3）设计。

这一版把画布模型换成了**真正的 8 位 alpha 图层**，并修好了 BMP 导入、第二层笔刷、加载后不刷新等一堆问题。

![主界面 + 菜单](docs/00_menu.png)

## 1.5 改了什么

| 问题 | 处理 |
|---|---|
| 保存/读取要**再点一下**才消失，确认框还吃掉了下一次输入 | 点 OK 后**立刻**画 `SAVING...` / `LOADING...` 并推屏；写完**成功就自己关掉**，不用点、也不再挡下一笔。只有出错时才留一条会自动消失的提示。 |
| **图层 1 的橡皮擦擦完再 fill 填不满** | 图层 1 是白纸：擦它其实就是"还原成纸"。现在擦 / 透明色 / 选框 DEL / 清空作用在图层 1 上时写回**白纸色（不透明）**，不再是透明的洞。洞在屏幕上看不出区别，却把纸切成两种颜色，fill 就卡在洞边上——这就是填不满的原因。老工程里已经有的洞，fill 也当成纸来填。 |
| **色板第 3 格每次启动又被透明"棋盘格"覆盖** | 读配置时硬写了 `slot[2].a = 0`（旧模型"黑/白/透明"三格留下的残留），已经删掉：除了第 1、2 格固定黑白，其余都是你的颜色。 |
| **撤销有时会"自己按一下"** | 查过一遍：能触发撤销的只有 `z`（重做只有 `x^y`），触摸、填充、保存、加载都不会碰撤销栈。所以是同一次按键被**重复投递**（按住或键抖）导致连撤多步。现在**一次按下只撤一步**：漏掉的 release 用 `Input_IsAnyKeyDown` 兜底，笔画进行中也不响应撤销。 |
| 色板最后一格加**形状工具** | 第 16 格换成图标，点开是形状面板：线段 / 正方形 / 圆 / 长方形 / 椭圆。选好后在画布上**点起点和终点**（长方形和椭圆点**三个点**）就画出来；颜色、笔宽、当前图层都跟随，整条轮廓算**一步撤销**。放点时状态框显示 `LINE 1/2`。 |
| 选完再点别的工具，**选框不消失** | 切工具时只重画了工具栏，选框的像素留在画布上。现在离开选框工具会**提交浮动内容并整屏重画**，选框立刻消失。 |
| 框里的 `A100` 看不懂 | 那是**不透明度**，现在直接写 `OPACITY 100`；菜单说明里也加了一行 `BOX = ZOOM, SIZE, OPACITY, UNDO / REDO`。 |
| **SPACING 调了没反应** | 间距计数器原来每段线都重置，而一笔被切成很多小段，于是每段开头都盖一个点——间距自然看不出效果。改成整笔累积，`1` 实线、`8` 才真的每 8 像素一个点。 |
| `+/-` 一次跳 2 像素 | 改成每次 1 像素（长按仍然是连续 1 像素）。 |
| 选了自己的颜色再点黑白，**两格同时有框**（白框+红框） | 白框是"按 OK 会写进的那格"，在主色板上只会让人误解。现在主色板只有"正在用的颜色"一个红框，编辑目标只在取色界面里标。 |
| **透明棋盘格右侧溢出边框** | 棋盘格按 4 像素块绘制，格子宽/高不是 4 的倍数时最后一块画到了框外。现在最后一块按剩余像素裁剪。 |
| **取色（PICK）会盖掉颜色** | 吸到画布上某个颜色时，如果**调色板里已经有这个颜色**，现在直接**跳到那一格**（选中它），不再覆盖你正在编辑的格子；只有真的新颜色才写进编辑格。 |
| **抗锯齿变成一个勾选项** | 笔刷页的 `EDGE` 滑块换成复选框 `ANTI ALIAS`：**不勾 = 正常硬边**，**勾上 = 每个台阶角补一颗 50% 透明像素**（就是原来 EDGE 2 的效果）。点整行就能切换。 |
| **高级抖色恢复四级色阶** | `ADVANCED` 回到 8×8 矩阵 + 四级色阶（A→1/3→2/3→B），不再用交替方块。 |
| **放大到 16 倍** | `EXE` 循环 2 → 3 → 4 → 6 → 8 → **16** → 2。 |
| **形状工具的小工具栏** | 选了形状工具后，画布下方多一条和选框栏一样的条：`UNDO PT`（撤掉上一个点）和 `DONE`（完成并退出工具）。状态框里也显示 `PEN n PTS` 之类的进度。 |
| **选点落在方格中央** | 高倍放大时，形状的点标记现在画在格子**正中间**，不再压在格子左上角。 |
| **形状面板定成 8 格** | `LINE / SQUARE / CIRCLE / RECT / ELLIPSE / SIMPLE / ADVANCED / BEZIER`，两列四行；“图样”抖色删掉了，只留**简单**和**高级**。 |
| **贝塞尔曲线（钢笔）** | `BEZIER`：点一下放锚点，**拖动**拉出这个点的控制柄，点数不限；再点锚点可以移动它，点控制柄可以改方向；虚线预览曲线。`DONE` 时整条路径一次成型（颜色/笔宽/图层跟随，**一步撤销**）。 |
| **电量百分比算错**（4.3 V 显示 0%） | 电压读取没问题，是换算错了：原来按 4.40–6.00 V 线性映射。现在用 **Casio 自己的四档曲线**（和 WinCE 一样）：**3.47 V = 0%，3.83 V = 33%，4.29 V = 67%，4.75 V = 100%**，段内线性。所以 4.30 V 显示 67%。 |

## 1.4 改了什么

| 问题 | 处理 |
|---|---|
| **菜单 SWITCH 只换了当前层**，和 `L1 / L2` 那两行重复 | `SWITCH` 现在是**交换两层的内容**：上层画的东西沉到下面，下层画的东西浮上去。底层的白纸不会被翻到上面（否则整屏立刻全白），所以画面只在两笔画**重叠**的地方变，别处一模一样。一次可撤销。 |
| **撤销顺序乱了**（合并之后按撤销，像"晚了一步"） | 合并现在**只记一条撤销**，而且：① 上层是空的就不记（以前按 MERGE 会白吃掉一次撤销，看起来就是历史错位）；② 整条记录要么全成功要么不写（以前可能只存了半层，撤销后两层顺序就乱了）；③ 记录了**当时的层状态**（哪层在用、哪层隐藏），撤销时一起还原。 |
| **左上角框框**看不出笔刷多大、还有几步可撤 | 状态框三行：`MENU / L1`、`ZOOM 2X SIZE 4 A100`、`UNDO 2 REDO 0`（有重做时这行变红）。数字用 5×7 字库，1x 就能看清。 |
| 菜单里看不到**电量** | 菜单右上角加了电池图标 + 百分比 + 电压，**每次打开菜单重新读一次**（`Battery_GetVoltage`，0.01 V），按 4×AAA 的 4.40 V～6.00 V 折算。读不到就显示 `BATTERY N/A`，不会瞎猜。 |
| 菜单**最下面的字超出屏幕** | 版本号和提示那两行从 EXIT 下面挪到上面了；现在整页最低一笔就是 EXIT 按钮底边（500 行），下面 28 行留空。 |

## 这一版改了什么（1.3）

| 问题 | 处理 |
|---|---|
| **BMP 加载失败**（专用格式正常） | 导入不再把整张图 malloc 到一块 512 KB 缓冲里：文件用 `File_GetAddr` 内存映射（拿不到就 `File_Lseek`+`File_Read` 定位读），**边读边解码**。同时支持 1/4/8/16/24/32 位、调色板、BITFIELDS、自顶向下、OS/2 头。4000×3000 的照片也能进。 |
| **图层 2 的笔刷设置无效** | 根本原因是旧模型用 1 bit 遮罩：空图层上第一笔永远是"不透明写入"。现在是每像素 alpha，50% 笔刷在任何图层都是 50%。 |
| 快速画线变直 | 采样点不再用直线连：用**二次贝塞尔（中点）平滑**，快速划出的折线变成圆角；采样先进队列，按帧预算慢慢画完，**轨迹一个点都不丢**。 |
| 擦除是白色覆盖，干扰 fill | 擦除改成 **alpha=0**；另外新增 **透明色**（色板第 3 格）和 `opacity 0 = 擦除`。fill 用透明色就是"大面积清除"。 |
| 图层 2 看不见图层 1 | 有了 alpha 之后 50% 的笔刷自然透出下层，两层还能各自显示/隐藏。 |
| 加载工程后要手点才刷新 | `app_file_apply` 在加载/保存/导出后**立刻整屏重绘并推屏**一次，同时把合成缓存全部标脏。 |
| 底部色板轮换历史色 | 常驻格只有 **黑 / 白 / 透明**，其余 13 格是"我的颜色"：**点中哪一格，吸取或取色界面确认后才会写进那一格**，不再自动轮换。 |
| 4x 的白色网格线看不清 | 只在 **6x / 8x** 画网格，而且改成暗灰。 |
| 没有图层菜单 | 左上角框框就是菜单（详见下文）。 |
| 关机键 | 挪进菜单里；物理 `CLEAR` 键改成开菜单，不会误退出。 |

![50% 图层叠在纸上](docs/12_alpha.png)


## 界面

```
+--------------------------------------+
| [MENU            L1]                 |  <- 点它开/关菜单面板（也是状态框）
|  2X SIZE 4 OPACITY 100               |
|  UNDO 3 REDO 1                       |
|                                      |
|              画布                     |
|                                      |
+--------------------------------------+
| PEN ERS FIL PIK SEL PAN BRS COL      |  工具（40px 一格）
| ■ □ ■ ■ ■ ■ ■ ■ ■ ■ ■ ■ ■ ■ ■ [形状] |  色板：黑/白 + 13 格自定义 + 形状按钮
+--------------------------------------+
```

- **画布**：160×240，双层 RGBA（RGB565 + 8 位 alpha），2x 显示正好 320×480
- **缩放**：2x / 3x / 4x / 6x / 8x（EXE 循环），6x 以上才有像素网格
- **状态框**（左上角）：`L1` 绿=正在画这层、红=这层被隐藏（画了不生效）；
  `2X` 缩放、`SIZE` 笔刷大小、`OPACITY` 不透明度（100 = 完全不透明，0 = 画出来是擦除）；
  第三行 `UNDO n REDO n` 是**当前可撤销 / 可重做的步数**，有重做时变红；
  形状工具在放点时中间显示 `LINE 1/2`
- **菜单面板**：点状态框打开整屏菜单，`SWAP` 把状态框换到右边让开被挡的画面，右上角 X 关闭
- **选框工具**：拖出框后，画布下方出现 `MOVE COPY CUT DEL PASTE DONE`
- **形状按钮**：色板最右那一格（方框+圆的图标），点开就是形状面板
- **指针**：屏幕中央的十字就是放大中心，换缩放时围绕它；PAN 工具点一下可以把指针放到别处

![选框](docs/14_selbar.png)

## 形状工具

色板最后一格是形状按钮（图标：方框 + 圆 + 线）。点开是整屏面板：

```
+--------------------------------------+
| SHAPE                                |
| PICK ONE, THEN TAP THE CANVAS        |
|  [ LINE  2 PTS ]  [ SQUARE 2 PTS ]   |
|  [ CIRCLE 2 PTS]  [ RECT   3 PTS ]   |
|  [ ELLIPSE 3 PTS]                    |
|  ...每种形状点几下、怎么点...          |
|  [        BACK TO THE CANVAS       ] |
+--------------------------------------+
```

| 形状 | 点数 | 怎么点 |
|---|---|---|
| `LINE` 线段 | 2 | 起点、终点 |
| `SQUARE` 正方形 | 2 | 一个角、另一点定边长（取长边） |
| `CIRCLE` 圆 | 2 | 圆心、边缘上一点 |
| `RECT` 长方形 | 3 | 一条边的两个端点，第三点定**宽度**（可以斜着） |
| `ELLIPSE` 椭圆 | 3 | 长轴两端，第三点定短轴（可以斜着） |
| `SIMPLE` 抖色 | 3 | 前两点是**长度**，第三点定**宽度**；2×2 网格、两色过渡 |
| `ADVANCED` 抖色 | 3 | 同上，8×8 矩阵 + **四级色阶**（三层中间色，过渡最密） |
| `BEZIER` 钢笔 | 不限 | 点一下放锚点，**拖动拉出控制柄**；再点锚点移动它、点控制柄改方向；`DONE` 一次成型 |

- 轮廓用**当前颜色 / 笔宽 / 当前图层**画，用透明色就是擦出形状
- 整个形状是**一步撤销**
- 放点的时候画布上会出现红十字标记，状态框显示 `LINE 1/2`
- 点上方任意一个工具按钮（`PEN/ERS/...`）就退出形状模式

![形状面板](docs/10_shape.png)

## 菜单（点左上角那个框）

菜单现在是**整屏页面**：点画布左上角的指示框，或者按 `CLEAR` / `0` 打开；右上角 `X` 关闭；`EXIT` 退出程序。

```
+--------------------------------------+
| [SWAP]  MENU   [batt] 83% 5.74V [X]  |
|  +----+  L1                          |
|  |缩略|  VISIBLE   [EYE ON]          |
|  +----+  ACTIVE                      |
|  +----+  L2                          |
|  |缩略|  VISIBLE   [EYE ON]          |
|  +----+                              |
|  [CLEAR] [MERGE] [SWITCH]            |
|  1-6 PENCIL ERASER FILL ...          |
|  ...按键说明...                       |
|  PIXELSTUDIO 2.0.0                   |
|  TAP THE BOX IN THE CANVAS ...       |
|  [            EXIT            ]      |
+--------------------------------------+
```

- `SWAP`：把画布左上角那个指示框**换到右上角**（它挡住的画面就能画了），再按一次换回来
- `L1 / L2`：点那一行选层；`EYE ON/OFF` 只切显示
- `CLEAR`：清空当前层（可撤销）
- `MERGE`：上层按 alpha 压到下层，**记一条可撤销的操作**；上层是空的时候什么都不做（不占撤销步）
- `SWITCH`：**交换两层的内容**——上层画的沉到底下、底层画的浮到上面。底层的白纸留在最底下，
  所以画面只在两笔重叠处变；一次可撤销
- **电量**：右上角图标 + 百分比 + 电压，每次打开菜单重新读一次；读不到显示 `BATTERY N/A`
- 缩略图是每层**单独**的内容（叠在白纸上），所以能一眼看出哪层有什么

![菜单](docs/04_menu.png)

## 撤销 / 重做

`z` 撤销、`^` 重做，左上角状态框的第三行就是"现在还能撤几步 / 重做几步"。

- 一笔 = 一步，只存这一笔碰到的矩形（不是整层）
- `CLEAR`、`MERGE`、`SWITCH`、形状、粘贴、拖动选区各算**一步**
- `MERGE` / `SWITCH` 这类"整层操作"会把当时的层状态（当前层、哪层隐藏）一起记下来，
  撤销后连"当时在用哪层、哪层是隐藏的"都还原
- **一次按键只撤一步**：按住或键抖送来的重复 press 事件会被忽略，笔画还在画的时候也不响应；
  万一固件漏发 release，`Input_IsAnyKeyDown` 会把它解开
- 撤销栈 8 步；新的操作会清掉重做分支；读取工程会把两条栈都清空

## 按键

| 按键 | 功能 |
|---|---|
| 1 / 2 / 3 / 4 / 5 / 6 | 画笔 / 橡皮 / 填充 / 取色 / **选框** / 平移 |
| + / − | 画笔大小（每次 1 像素，长按可连续） |
| EXE | 缩放 2x→3x→4x→6x→8x（围绕指针） |
| ↑ ↓ ← → | 平移（**长按自动重复**，硬件不发 release 也行，用 `Input_IsAnyKeyDown` 判断） |
| **=** | 换当前图层（画到哪层） |
| **x** | 显示 / 隐藏当前图层（隐藏后不画，笔迹直接忽略） |
| **z** | 撤销 |
| **^**（x^y 键） | 重做 |
| **7 / 8 / 9** | 保存工程 / 读取 / 导出 BMP |
| 0 | 开关菜单面板 |
| CLEAR | 打开菜单（退出在菜单里） |

> 交换两层的内容在菜单的 `SWITCH` 里（整层操作，不是选层）。

PC 预览：`R` = 重做，`` ` `` 或 `\` = `^`，`]` = `=`，Esc = CLEAR。

## 颜色 / 透明 / Flow

底部 16 格：**第 1、2 格固定是黑和白**，第 3–15 格是"我的颜色"，第 16 格是形状按钮。
点格子只是选中；要改某格的颜色，先点中它，再用取色工具吸色，或者在取色界面调好按 OK。
点格子时如果那格是透明的（棋盘格），画出来就是擦除。

**色板上只有"正在用的那一格"有红框**——以前还会给"按 OK 会写进的那格"画一个白框，
选了黑/白之后白框留在别的格子上，看起来像两个选中状态，已经去掉；
"OK 写进哪一格"只在取色界面里用红框标出来。

取色界面分三块：

| 区域 | 内容 |
|---|---|
| 三条滑条 | HSV 或 RGB（每通道 0–31），右上角切换 |
| `SELECT` | 16 个**预备色**：黑、白、**透明**、红橙黄绿青蓝紫、粉、橄榄、天蓝、三档灰。点一下载入编辑器 |
| `MY COLORS` | 你保存的 14 格，红色边框 = 按 OK 会写进的那一格 |

**透明色在 SELECT 里**（棋盘格那格），不再是常驻格；用它画 = 擦除，用它填充 = 清空一片。
`opacity 0` 同样等于擦除。

![取色界面](docs/06_color.png)

**透明度（OPACITY）和 Flow 的区别**：

- `SIZE` 是笔尖大小（像素）
- `SPACING` 是**每几个像素盖一个笔尖**：`1` = 连续实线，越大越像点线（默认 1）
- `OPACITY` 是一笔的**上限**：`50` 画一遍到 50%，来回涂也不会超过 50%
- `FLOW` 是**每一滴加多少**：`20` 涂一遍很浅，来回涂几遍慢慢加深，直到撞上 opacity 的天花板

一笔内部有覆盖率图，并且**从这笔开始前的图层快照重新合成**，所以半透明叠色不会越描越黑。

![笔刷界面](docs/07_brush.png)

## 选框

选 `SEL`（或按 5）在画布上拖出一个框，画布下方出现操作条：

| 按钮 | 作用 |
|---|---|
| MOVE | 拿起框里的内容，拖动放置，DONE 落下时才写一条撤销 |
| COPY | 复制到剪贴板 |
| CUT | 复制 + 清空原位置 |
| DEL | 清空框内（变透明） |
| PASTE | 把剪贴板贴到原位置**右下方 8 px**，原选框消失、新内容自动被选中并处于"可拖动"状态，直接拖就行 |
| DONE | 结束（浮动的内容落定并写入撤销，选框取消） |

![选框](docs/03_select.png)

## 文件名对话框（QWERTY + 大小写）

按 `7/8/9` 打开，屏幕键盘是 **QWERTY 顺序**，右下角 `aa/AA` 切大小写
（PC 上也能直接敲物理键盘，`Enter` 确定）。

对话框用 **5×7 点阵字体**（`tools/genfont5.py` 生成），不做放大，字母是清晰的；
画布上的工具条/指示框仍用 3×5 像素字体，保持像素风。

![文件名对话框](docs/08_file.png)

- 默认名 `pixelstudio.cpc` / `pixelstudio.bmp`，开始打字时第一个字符会替换默认名
- `DEL` 删一个字，`CANCEL` 取消
- 读取时按扩展名分流：`.bmp` 当图片导入当前图层，其他当 `.cpc` 工程

## 文件格式

| 文件 | 内容 |
|---|---|
| `pixelstudio.cpc` | 头 `CPC0` + 1 字节版本 + 层数 + 宽高，然后 2 层，每层 `160×240` 的 RGB565 + 1 字节 alpha，固定 230410 字节 |
| `pixelstudio.bmp` | 标准 24 位 BMP，160×240，自底向上，行 4 字节对齐 |
| `pixelstudio.cfg` | `CPC3` + 当前格 + 编辑格 + 16 格颜色/alpha，共 56 字节。**只存颜色**，缩放/画笔/图层每次启动都回到初始值 |

**BMP 导入**支持（比上一版宽得多）：

- 1/4/8 位调色板、16 位（555 或 BITFIELDS）、24 位、32 位
- 自底向上和自顶向下（负高度）
- OS/2 的 12 字节头、40/108/124 字节的 INFO 头
- 尺寸任意：按最近邻缩放到 160×240
- **不再有 512 KB 大小上限**，也不整张读进内存：只按行定位读（设备上走内存映射）

不支持：RLE 压缩、16/32 位的奇怪掩码（会报 `BMP FORMAT`），路径/尺寸不对报 `BMP OPEN` / `BMP TOO BIG`，
状态栏和弹框都会写清楚，画布保持原样。

## 性能（这一版做了什么）

计算器只有 100 MHz、没有 FPU，所以每条热路径都过了一遍：

0. **只推脏矩形到 LCD**：`LCD_SetDrawingBounds()` 把下一次 `LCD_Refresh()` 限制在受损区域——全屏一次要传 338 KB，一笔笔刷通常只有几百字节；换工具只推 320×48 的工具条。VRAM 始终是完整正确的，所以窗口给大一点也只会多传、不会花屏。
1. **合成缓存**：两层 alpha 合成只做一次，结果存进 `cache[160×240]`；屏幕重绘只是从缓存取像素，不再每帧每像素混色。
2. **屏幕↔画布映射表**：`mapx[320]` / `mapy[480]`，缩放/平移时重建，blit 时不再每像素做除法（SH4 没有硬件除法器）。
3. **脏矩形**：笔画只重画受影响的屏幕矩形 + 只重新合成受影响的画布矩形；工具栏/菜单/切屏才整屏。
   **状态框有自己的脏标记**：一笔画完撤销步数变了，只单独推 152×40 那一小块（约 12 KB），
   不会为了更新一个数字把整条横带推出去。
4. **`/255` 用移位近似**：`(x + 1 + (x >> 8)) >> 8`，混色里没有浮点和除法。
5. **撤销只存脏矩形**：一笔一个 bbox 快照，不再每笔整层 115 KB；`MERGE` / `SWITCH` 也只存
   真正碰到的那个矩形（上层内容的 bbox），不是整画布。
6. **笔画队列 + 每帧预算**：输入优先，画不完的采样排队继续画（快画时显示慢一点，但轨迹全记录）。
7. **事件合批**：阻塞取第一个事件 → 非阻塞 drain 一整批 → 只重绘一次。
8. **文件流式 IO**：工程/BMP 都不再整文件 malloc，按 8 行 / 1 行分块读写。
9. **电量只在开菜单时读**：ADC 读一次就缓存，画图路径完全不碰它。

内存账：画布 230 KB（2×115 KB）、合成缓存 77 KB、笔画覆盖率 38 KB、撤销预快照 115 KB、
剪贴/浮动各 115 KB，撤销栈按 bbox（`MERGE` / `SWITCH` 一般只有几 KB～几十 KB）。
SDK 堆 12 MB，够用。

## 程序放在哪里（1.2.4 起很重要）

`.hh3` 代码段的链接地址决定了运行时占哪块内存，算错就是真机上的 `ADDRESS ERROR`：

| 版本 | 链接地址 | 镜像跨度（含 .bss） | 结果 |
|---|---|---|---|
| 1.0.x | `0x8CFF0000`（64 KB 程序区） | 58,980 B | 正常 |
| 1.2.0–1.2.3 | `0x8CFF0000` | **66,676 B** | 越过 RAM 末端 1,140 B → ADDRESS ERROR、空文本框 |
| **1.2.4+** | `0x8C052800`（vbak，约 330 KB） | 62,652 B | 正常 |

1.2.x 之前只看 `PT_LOAD` 的 `filesz`，漏了 `.bss`：`.bss` 一直排到 `0x8D000474`，
而 RAM 只到 `0x8CFFFFFF`。现在按官方文档
[Overcoming the 64kb App Size Limit](https://classpad.dev/wiki/hh3/getting-started/advanced-limits/)
把代码段放进 vbak（`-Wl,-Ttext-segment,0x8C052800`）。

vbak 原本是系统存屏幕备份的地方，所以 `platform/hh3/main.c` 覆盖了 SDK 的弱定义
`calcInit` / `calcExit`，用堆内存自己备份和恢复 VRAM。

CI 现在会检查链接地址必须是 `0x8C052800`、跨度不超过 300 KB，否则构建直接失败。

## 商店提交包

`store-submit/` 里是提交到 [ClassPad.Dev Store](https://classpaddev.github.io/store/) 的整套材料：
`apps/pixelstudio.yml`（id 46，name `pixelstudio`，author `SaphriNeko`）、封面和 8 张 320×528 截图
（路径已按商店要求摆好）、`README.md`（提交步骤）、`FEATURES.md`（功能底稿）、
`check_submit.py`（按商店解析器规则做本地校验）。

## PixelStudio 商店简介（English）

<!-- STORE-COPY-BEGIN：作者本人维护，AI 不要改写/润色/翻译/重新生成；只有用户明确要求时才改 -->

**Short description**

> A powerful pixel art studio for the CASIO ClassPad II (fx-CP400): two alpha layers, smooth brushes, shapes, Bezier pen, selection, zoom and BMP import/export.

**Long description**

PixelStudio is a powerful pixel art studio for the CASIO ClassPad II (fx-CP400), written in C against the HollyHock-3 SDK. It is built around a 160 x 240 canvas shown at 2x or more, with an 8-bit alpha layer model and drawing code tuned for the 100 MHz SH7305.

### Features

- **Two alpha layers**: 8-bit alpha per pixel, so semi-transparent brushwork on one layer reveals the other. Hide, show, clear, merge or swap the layers; erasing the paper layer restores white paper.
- **Brush engine**: size 1-16, spacing, opacity ceiling and flow. Transparent colour and opacity 0 erase.
- **Pixel-art helpers**: optional selective anti-aliasing on brush edges and two dithering modes, including an 8 x 8 four-level pattern.
- **Smooth strokes**: fast stylus movement is joined with quadratic curves, and queued samples are never dropped.
- **Shapes and pen**: line, square, circle, rectangle and ellipse, plus a Bezier pen with draggable handles and editable anchor points. Every shape is one undo step.
- **Selection**: move, copy, cut, delete and paste, with pasted content offset and already selected for dragging.
- **Zoom**: 2x, 3x, 4x, 6x, 8x and 16x, with a pixel grid from 6x, centred on the on-screen cursor.
- **Undo / redo**: 8 steps stored as dirty rectangles. Layer merge, layer swap and whole shapes each undo as a single step.
- **Files**: save and load .cpc projects, import BMP at 1/4/8/16/24/32 bpp with palettes at any size, and export 24-bit BMP. Saving shows a progress box that closes itself when the write finishes.
- **Status box and menu**: active layer, zoom, brush size, opacity, undo/redo counters, layer thumbnails and a battery gauge that is read each time the menu opens.

### Controls

| Key | Action |
| --- | --- |
| 1 - 6 | Pencil, eraser, fill, colour picker, selection, pan |
| + / - | Brush size |
| EXE | Cycle zoom |
| Arrow keys | Pan |
| = | Choose the active layer |
| x | Show or hide the active layer |
| z / ^ | Undo / redo |
| 7 / 8 / 9 | Save, load, export BMP |
| 0 or CLEAR | Open the menu (layers, merge, swap, power, battery) |

### Requirements

- CASIO ClassPad II (fx-CP400) running HollyHock-3
- pixelstudio.hh3 in the root of the calculator storage, not in a subfolder
- About 1 MB of free space for drawings and projects

### Credits

Inspired by CPaint by Phoebe (PythonExtra). Built with the HollyHock-3 SDK and the ClassPad.Dev documentation.

<!-- STORE-COPY-END -->

## 目录

```
pixelstudio/
├─ src/
│  ├─ cp.h          配置、事件/键位枚举、电量折算区间
│  ├─ core.c/h      alpha 画布、合成、撤销栈（含层状态）、调色板、填充
│  ├─ color.c/h     HSV <-> RGB565（整数实现，无 FPU）
│  ├─ app.c/h       状态机：工具、笔画平滑队列、选框、图层操作（clear/merge/switch）、菜单
│  ├─ ui.c/h        视口、工具栏、状态框、菜单页、选框条、取色/笔刷/文件界面、两种点阵字体
│  ├─ fileio.c/h    cfg / cpc / BMP（流式）
│  ├─ plat.h        平台接口（帧缓冲、输入、文件句柄、睡眠、按键状态、电量）
│  └─ font_data.h   3×5 点阵字体（含小写，tools/genfont.py 生成）
├─ platform/
│  ├─ hh3/          HollyHock-3 SDK（LCD/VRAM、GetInput、File_*、Battery_GetVoltage）
│  ├─ win32/        Windows 窗口（GDI 显示、鼠标/键盘、文件）
│  └─ host/         桌面桩（内存 framebuffer + 文件 + BMP 截图 + 假电量）
├─ tests/test_main.c 247 项主机端场景测试
├─ tests/demo_shots.c 生成 README / 商店用的截图
├─ tools/genfont.py  重新生成字体表
├─ tools/bmp2png.py  BMP → PNG，并把 docs/ 与商店图送到位（--docs）
├─ Makefile          make test / make win32 / make hh3 SDK_DIR=...
├─ build_host.ps1    Windows 一键编译并跑测试
└─ build_win32.ps1   Windows 一键编译 PC 预览（-Launch 直接启动）
```

## 构建

| 平台层 | 产物 | 用途 |
|---|---|---|
| `platform/hh3/` | `build/hh3/pixelstudio.hh3` | **计算器**上运行 |
| `platform/win32/` | `build/pixelstudio_win.exe` | **PC 窗口预览**（鼠标 = 触摸屏） |
| `platform/host/` | `build/pixelstudio_tests.exe` | 自动测试（注入事件 + BMP 截图） |

### 1) PC 窗口版

```powershell
cd projects\pixelstudio
powershell -ExecutionPolicy Bypass -File build_win32.ps1 -Launch
```

- 左键拖动 = 手指画；点工具栏/色板/菜单
- 键盘同上表（Enter = EXE，Esc = CLEAR，Backspace = 对话框取消/删字）
- 文件写在 exe 同目录

### 2) 主机测试

```powershell
.\build_host.ps1          # 或 make test
```

247 项检查：笔刷 opacity/flow、图层 alpha 合成、透明色与擦除、填充、选框（移动/复制/剪贴/粘贴/撤销）、
**纸张擦除后 fill 要填满（含老工程里的透明洞）**、**色板第 3 格不被覆盖**、**一次按键只撤一步**、
**切工具后选框消失**、**形状工具（线段/正方形/圆/长方形/椭圆、点数、撤销）**、
**图层交换与合并（含撤销顺序、层状态还原、"空合并不占撤销步"）**、**状态框内容与分区推屏**、
**菜单电量读数与"页面底部不越界"**、菜单面板、缩放与指针、4x 无网格、QWERTY 文件名输入与大小写、
工程存取、**7 种 BMP 导入**（含 800×600 大图、自顶向下、调色板、16 位）、颜色记忆只存颜色、
加载后自动刷新、按键映射。

生成文档 / 商店截图：

```powershell
gcc -std=c11 -O2 -Isrc -Iplatform -Iplatform/host `
    src/core.c src/ui.c src/app.c src/fileio.c src/color.c src/sfmt.c src/shape.c `
    platform/host/plat_host.c tests/demo_shots.c -o build/pixelstudio_demo_shots.exe
.\build\pixelstudio_demo_shots.exe
python tools/bmp2png.py --docs        # BMP -> PNG，并复制到 docs/ 和 store-submit/
```

### 3) 计算器（.hh3）

`.hh3` 是计算器上能执行的文件（SH4 机器码），需要 **sh4a_nofpueb-elf-gcc** 交叉编译器，
这个编译器只随官方 Docker 镜像分发：

```bash
docker pull ghcr.io/classpaddev/hollyhock-3:v2.2.2
# 容器里直接（镜像自带 /sdk）：
make hh3
# -> build/hh3/pixelstudio.hh3
```

> 注意：HH3 SDK 的头文件是 C++ 的（例如 `sdk/os/file.h` 里有 `#include <cstdint>`），
> 所以 `make hh3` 用 `g++ -x c++ -std=c++20` 编译这些 `.c` 文件，用 `sh4a_nofpueb-elf-g++` 链接。

**在线编译好的版本**：<https://github.com/Albert-s-library/pixelstudio>
（Actions → `build` → 最新 run → Artifacts → `pixelstudio-hh3`）

### 直接下载 `.hh3`（不需要登录）

- Release 页面：<https://github.com/Albert-s-library/pixelstudio/releases>
- 直链：<https://github.com/Albert-s-library/pixelstudio/releases/latest/download/pixelstudio.hh3>

> GitHub Actions 的 Artifact 即使仓库是 public 也要求登录才能下载；Release 附件是公开直链。

把 `pixelstudio.hh3` 复制到计算器存储**根目录**（`\fls0\`），菜单 → System → HollyHock Launcher 运行。

## 设备端文件 IO 的坑（已踩过）

1. **路径是单反斜杠**：`\fls0\file`。C 源码写 `"\\fls0\\"`；写成双反斜杠会静默失败。
2. `File_Open(path, FILE_OPEN_WRITE | FILE_OPEN_CREATE)` 直接覆盖，不用先删。
3. `File_Read`/`File_Write` 返回实际字节数，可能短读短写 → 循环到 len（`<= 0` 才算错）。
4. `File_GetAddr` 能把文件映射进地址空间（LazyFile 思路）：大图/大工程直接原地解析，不占 RAM。
5. 写 flash 慢：先画 `SAVING...` 并 `LCD_Refresh()`，写完弹确认框。

## 电量是怎么读的（1.4 起）

菜单右上角那个电池来自 SDK 的 `Battery_GetVoltage`（`sdk/os/misc.h`）。有三个坑：

1. 它**不是一个函数，而是一个函数指针变量**，地址由 HollyHock 加载器在运行时填进去；
   链接进镜像时值还是个占位常量（`0xDEADxxxx`）。所以直接 call 有可能跳进虚空——
   `plat_battery_cv()` 先看指针是不是已经落在 RAM/OS 段（`>= 0x80000000`），否则当作"读不到"。
2. `platform/hh3/plat_hh3.c` **自己声明**这个符号，不 include `misc.h`：SDK 镜像有新旧，
   头文件里有没有这条声明不该决定能不能编译。
3. 返回值单位是 **0.01 V**（`574` = 5.74 V）。4×AAA 按 **4.40 V 空 / 6.00 V 满**折算百分比，
   超出 `0 < v <= 900` 的一律当无效，显示 `BATTERY N/A`（不编数字）。

读取时机：**只在打开菜单时读一次**（`app_menu_open()`），画画路径完全不碰 ADC。
如果某个 SDK 镜像里根本没有这个符号，`make hh3 SH4_FLAGS+='-DCP_NO_BATTERY'` 可以把它整个摘掉。

## 后续可以加

- 更多图层（先把撤销栈改成按层位图池）
- 局部撤销只存脏行 → 更多步数
- 文字工具（需要更大字库）
- 2x 导出（320×480 BMP）
- 按住 PAN 两指缩放
