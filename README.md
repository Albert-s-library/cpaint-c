# CPaint-C — ClassPad II 像素画板（C 版）

参考社区里的 Python 版 CPaint（[源码](../../sdk/reference/CPaint/cpaint_demo.py)），用 **C** 重写的小画板，
针对 fx-CP400（320×528、SH7305、HollyHock-3）设计。

界面按 CPaint 的思路改成了**底部工具栏 + 独立设置界面**：

- 底部两行：第一行是工具条（PEN / ERS / FILL / PICK / PAN / BRSH / COLR），第二行是 16 格颜色框
- 点 `COLR` 进入**取色界面**：HSV / RGB 两种三滑条模式（右上角切换），RGB 每条 **0–31**（和 CPaint 一样），另有调色板 / 最近色 / 当前色预览
- 点 `BRSH` 进入**画笔界面**（大小 / 间距 / 透明度 / Flow 四个滑条）
- 底部颜色框**只负责选色**；只有"确认取色"或"取色工具"才写入最近色，不再一碰就改记忆

![取色界面 HSV](docs/win_preview_3.png)
![取色界面 RGB 0-31](docs/win_preview_4.png)

## 功能

| 功能 | 说明 |
|---|---|
| 画布 | 160×240，RGB565 + 1bit 透明遮罩（像素画尺寸，2x 显示正好 320×480） |
| 图层 | 2 层，可切换/隐藏；上层覆盖下层 |
| 撤销/重做 | 每笔整层快照，撤销 8 步 + 重做 8 步，按笔画所属图层恢复；新笔画会清空重做 |
| 缩放 | **2x / 3x / 4x / 6x / 8x**（EXE 循环），方向键或 PAN 工具平移；4x 以上显示像素网格 |
| 工具 | 画笔、橡皮、油漆桶、取色、平移 |
| 画笔 | 大小 1–16、间距 1–16、透明度 0–100%、Flow 0–100% |
| 取色 | HSB 三滑条 / RGB 三滑条（0–31，右上角切换）+ 8 色调色板 + 8 个最近色 |
| 颜色记忆 | 当前色 + 最近 8 色 + 画笔参数 + 缩放，退出自动存 `cpaint.cfg` |
| 保存/读取 | `6` 保存 / `7` 读取，弹出**带屏幕键盘的文件名对话框**；`.cpc` 读工程，`.bmp` 直接读成图片 |
| 导出 | `8` 导出 24 位 BMP（160×240） |
| 响应 | 触摸事件合批（一批只重绘一次）；笔画只重绘受影响的屏幕矩形，不再每帧全屏重画 |

![主界面](docs/win_preview_1.png)
![半透明大笔刷](docs/win_preview_7.png)

## 操作

底部条：第一行 7 个按钮（点击切换工具 / 打开界面），第二行 16 个色框（点击选色）。
画布区域直接触摸绘制；放大的时候用方向键或 PAN 工具平移。

| 按键 | 功能 |
|---|---|
| 1 / 2 / 3 / 4 / 5 | 画笔 / 橡皮 / 填充 / 取色 / 平移 |
| + / − | 画笔大小 ±1（1–16） |
| EXE | 缩放循环 2x→3x→4x→6x→8x |
| ↑ ↓ ← → | 平移（放大时） |
| Z | 撤销 |
| Shift+Z | 重做（PC 上也可以按 `R`） |
| X | 切换当前图层（L1/L2） |
| Y | 显示/隐藏当前图层 |
| 6 / 7 / 8 | 打开文件名对话框：保存工程 / 读取（`.cpc` 或 `.bmp`）/ 导出 BMP |
| 9 | 清空当前图层（可撤销） |
| 0 | 显示/关闭按键帮助 |
| CLEAR | 退出（自动保存设置） |

**取色界面**：点右上角 `HSV` / `RGB` 切换模式。HSV 模式拖色相 / 饱和度 / 明度条；
RGB 模式三条滑条就是 R / G / B，范围 **0–31**（5 bit/通道，和 CPaint 一致）。
点下方调色板 / 最近色可以直接取色；`OK` 应用并写入最近色，`CANCEL` 放弃。
键盘：←→ / ↑↓ / +− 调三条滑条，`0` 切换模式，EXE 确定，BACKSPACE 取消。

**颜色范围**：计算器的 16 位色只有 5 bit/通道（0–31），所以取色器按 0–31 编辑；
存进画布时按 RGB565 保存（绿色复制最高位补成 6 bit），画出来的颜色与取色值一致。
调色板自带的 8 个颜色也都是标准 5 位色（白 = (31,31,31) = `0xFFDF`）。

**画笔界面**：拖 SIZE / SPACING / OPACITY / FLOW 四个滑条；`OK` 确认，`CANCEL` 放弃。
键盘：↑↓ 选滑条，←→ 调整（透明度/Flow 一次 5%），EXE 确认，BACKSPACE 取消。

![画笔界面](docs/win_preview_6.png)

## 保存 / 读取（文件名对话框）

按 `6` / `7` / `8` 会打开 `FILE` 界面，里面有一个 **40 键的屏幕键盘**和文件名输入框：

- 默认名分别是 `cpaint.cpc`（保存）、`cpaint.cpc`（读取）、`cpaint.bmp`（导出）
- 开始打字时**第一个字符会替换默认名**，不用先删；`DEL` 删一个字，`CANCEL` 取消
- `OK` 执行；读取时按扩展名分流：`.bmp` → 作为图片导入当前图层，其他 → 读 `.cpc` 工程
- PC 上也可以直接用物理键盘输入文件名（字母/数字/`.`/`_`/`-`），Enter 确定，Esc 取消

![文件名对话框](docs/win_preview_8.png)

文件格式：

| 文件 | 内容 |
|---|---|
| `cpaint.cpc` | 头 `CPC0` + 1 字节版本 + 2 字节宽高 + 2 层（每层 160×240 的 RGB565 颜色 + 1bit 遮罩），固定 230410 字节 |
| `cpaint.bmp` | 标准 24 位 BMP，160×240，自底向上，行按 4 字节对齐 |
| `cpaint.cfg` | `CPC2` + 当前色 / 8 个最近色 / 工具 / 画笔参数 / 缩放 / 图层 / 显隐，40 字节 |

读工程时会校验魔数和尺寸，尺寸不对或文件缺失直接失败（状态栏显示 `FILE FAIL`），不会写坏画布；
BMP 导入只接受 24/32 位未压缩位图，尺寸不是 160×240 时按最近邻缩放。

写入实现（设备端）：路径是 `\fls0\<name>`（**单反斜杠**，和 SDK 示例、CPBoy 的 `"\\fls0\\CPBoy\\"` 一致），
每次操作只 `File_Open` 一次、失败立即 `File_Close`，写入按块循环（短写不会中断整个保存），结束才 `File_Close`。
读取同样按块循环，短读不会误判成 `LOAD FAIL`。

保存/读取完成会弹一个**确认框**（`SAVED xxx.cpc` / `LOADED xxx.cpc` / `FILE FAIL`），点一下关闭；
写盘前先显示 `SAVING...`，避免大文件写 flash 时看起来像卡死。


## 透明度 / Flow 是怎么实现的（和 CPaint 的区别）

CPaint 里两个滑条被乘成一个 alpha（`alpha = opacity/100 * flow/100`），所以两者完全等价，
而且它混色的位运算写错了（红色通道错位、绿色被截断）。本项目的做法：

- 每一笔维护一张 **覆盖率图**（coverage，0–255）；
- 每个笔迹（stamp）把覆盖率增加 `flow`，但**不超过 `opacity`**；
- 实际混色用"覆盖率增量"做 alpha，混进 RGB565 画布（绿 6 位，不存在 CPaint 的偏色）。

效果：
- `opacity 50 / flow 100` → 一笔下去直接到 50%，再在同一处来回涂也不会更深；
- `opacity 100 / flow 20` → 一笔涂一遍是浅的，来回涂几次逐渐加深到 100%；
- 这两个参数终于有了不同含义。

铅笔/橡皮/填充不受影响（橡皮直接清遮罩，填充是满色）。

## 目录

```
cpaint-c/
├─ src/
│  ├─ cp.h          配置、颜色、事件/键位枚举
│  ├─ core.c/h      画布（2 层）、撤销栈、调色板、混色、填充
│  ├─ color.c/h     HSV <-> RGB565（整数实现，无 FPU）
│  ├─ app.c/h       状态机：工具、笔画、取色界面、画笔界面、缩放
│  ├─ ui.c/h        视口、工具栏、取色/画笔界面、3×5 字体
│  ├─ fileio.c/h    cfg / cpc / BMP
│  └─ font_data.h   3×5 点阵字体（tools/genfont.py 生成）
├─ platform/
│  ├─ hh3/          HollyHock-3 SDK（LCD/VRAM、GetInput、File_*）
│  ├─ win32/        Windows 窗口（GDI 显示、鼠标/键盘、文件）
│  └─ host/         桌面桩（内存 framebuffer + 文件 + BMP 截图）
├─ tests/test_main.c 81 项主机端场景测试
├─ tools/genfont.py  重新生成字体表
├─ tools/preview_win.py 自动驱动 PC 窗口并截图
├─ Makefile          make test / make win32 / make hh3 SDK_DIR=...
├─ build_host.ps1    Windows 一键编译并跑测试
└─ build_win32.ps1   Windows 一键编译 PC 预览（-Launch 直接启动）
```

## 构建

核心代码 `src/` 只有一份，靠三个平台层分别产出三个东西：

| 平台层 | 产物 | 用途 |
|---|---|---|
| `platform/hh3/` | `build/hh3/cpaint.hh3` | **计算器**上运行（LCD/VRAM、GetInput 触摸、Fugue 文件） |
| `platform/win32/` | `build/cpaint_win.exe` | **PC 窗口预览**（鼠标 = 触摸屏，键盘 = 计算器键） |
| `platform/host/` | `build/cpaint_tests.exe` | 自动测试（注入事件 + BMP 截图） |

### 1) 现在就试用：PC 窗口版

```powershell
cd projects\cpaint-c
powershell -ExecutionPolicy Bypass -File build_win32.ps1 -Launch
```

- 左键拖动 = 手指画；点工具栏切工具/进设置；点色框选色
- 键盘同上面的表（Enter = EXE，Esc = 退出，Backspace = 界面取消）
- 文件写在 exe 同目录：`cpaint.cpc` / `cpaint.bmp` / `cpaint.cfg`

自动演示并截图（不碰真实鼠标键盘，直接发窗口消息 + PrintWindow 抓帧）：

```powershell
python tools\preview_win.py
```

### 2) 主机测试

```powershell
.\build_host.ps1          # 或 make test
```

81 项检查：笔画 / 撤销跨层 / 撤销+重做 / 填充同色不死循环 / 图层 / 缩放 2-3-4-6-8 /
取色界面（HSV + RGB 0–31）/ 画笔界面 / 透明度混合 / Flow 上限 / 文件对话框 /
工程存取 / BMP 导入导出 / 颜色记忆重启。

### 3) 计算器（.hh3）

`.hh3` 是计算器上能执行的文件（SH4 机器码），需要 **sh4a_nofpueb-elf-gcc** 交叉编译器，
这个编译器只随官方 Docker 镜像分发：

```bash
docker pull ghcr.io/classpaddev/hollyhock-3:v2.2.2
# 在容器里先编出 SDK 的 libsdk.a，然后：
make hh3 SDK_DIR=/path/to/hollyhock-3/sdk
# -> build/hh3/cpaint.hh3
```

把 `cpaint.hh3` 复制到计算器存储根目录（`\\fls0\\`），在 HollyHock 启动器里运行。

> 注意：HH3 SDK 的头文件是 C++ 的（例如 `sdk/os/file.h` 里有 `#include <cstdint>`），
> 所以 `make hh3` 用 `g++ -x c++ -std=c++20` 编译这些 `.c` 文件，用 `sh4a_nofpueb-elf-g++` 链接。

**已经在线编译好的版本**：<https://github.com/Albert-s-library/cpaint-c>
（Actions → `build` → 最新一次 run → Artifacts → `cpaint-hh3`）

### 直接下载 `.hh3`（不需要登录）

- Release 页面：<https://github.com/Albert-s-library/cpaint-c/releases>
- 直链：<https://github.com/Albert-s-library/cpaint-c/releases/download/v1.0.0/cpaint.hh3>

> GitHub Actions 的 Artifact 即使仓库是 public 也要求登录才能下载；Release 附件是公开直链，
> 发给别人直接点就能下。以后打 `v*` tag 会自动构建并把 `cpaint.hh3` 挂到对应 Release。

## 在 GitHub 上编译（不用装任何工具链）

仓库里已经带好 `.github/workflows/build-hh3.yml` 和 `tools/build_hh3.sh`，两条路：

### A. GitHub Actions（最省事）

1. 新建一个空仓库（public / private 都行）。
2. 把 `cpaint-c-hh3.zip` 解压后的内容上传到仓库根目录（网页 “Add file → Upload files” 直接拖）。
3. push 之后进 **Actions** 页：`build` 会跑两个 job
   - `tests`：Linux 上 `make test`（81 项主机测试）
   - `hh3`：拉 `ghcr.io/classpaddev/hollyhock-3:v2.2.2`，在容器里 `make hh3`
4. 跑完在 run 页面底部 **Artifacts** 下载 `cpaint-hh3`，里面就是 `cpaint.hh3`。

### B. Codespaces

1. 仓库页 Code → Codespaces → **Create codespace on main**。
2. 终端里：

```sh
sh tools/build_hh3.sh
```

脚本会 pull 工具链镜像并在容器里编译（镜像自带 `sh4a_nofpueb-elf-gcc` 和 `/sdk`）。
3. 文件树里右键 `build/hh3/cpaint.hh3` → **Download**。

> 也可以在 `Qbos07/HHK3template` 的 Codespace 里（它的 devcontainer 已经装好 `/toolchain` 和 `/sdk`）
> 把本项目文件拷进去，直接 `make hh3`。
>
> 镜像说明：`ghcr.io/classpaddev/hollyhock-3:v2.2.2` 就是用 `ghcr.io/qbos07/cp-dockercross:v1.4.0`
> 加 `make` 打包出来的，里面带交叉编译器和预编译的 `/sdk`（`SDK_DIR` 已设成 `/sdk`），
> 所以容器里直接 `make hh3` 即可，不需要自己编 SDK。

拿到 `.hh3` 后：复制到计算器存储**根目录**，菜单 → System → HollyHock Launcher 里运行。

> **为什么这里没有 .hh3**：这台机器上没有 Docker 也没有 SH4 工具链，产不出计算器可执行文件；
> 设备相关的部分（`platform/hh3/`）照 SDK 头文件（`sdk/os/lcd.h`、`input.h`、`file.h`）写，
> 编译方式与 SDK 自带 `app_template` 一致。逻辑和界面已经在 PC 上真跑过（81 项检查 + 实时截图）。

## 内存账

| 项 | 大小 |
|---|---|
| 画布 2 层（160×240×2B + 遮罩） | ≈ 230 KB |
| 撤销 8 步 + 重做 8 步（整层快照） | ≈ 1.8 MB |
| 笔迹覆盖率图 | ≈ 38 KB |
| 工程临时缓冲（保存/载入时） | ≈ 230 KB |
| SDK 堆 | 12 MB |

## 附：CPaint 源码里的 flow / opacity 问题

`cpaint_demo.py`：

```python
alpha = (opacity / 100.0) * (flow / 100.0)   # 两者相乘 => 完全等价
alpha = max(0.01, min(1.0, alpha))           # 0% 也会落 1% 的色
```

混色（lines 181-191）还有位运算错误：红色 `>> 10`（应为 `>> 11`）、绿色掩成 5 位、
打包时 `<< 10` 且绿色截断 —— 所以只要 alpha < 98%，颜色就会偏；纯色（100%）走 fast path 才正常。
另外 `oval` 笔刷在 `stroke_stamp` 里只限制垂直方向，实际画出来是矩形（对话框预览画的是椭圆）。

本项目的实现见上面"透明度 / Flow 是怎么实现的"一节，没有沿用这个模型。

## 后续可以加

- redo
- 局部撤销（只存脏矩形）→ 更多步数
- 自定义固定调色板（8 色可改）
- 2x 导出（320×480 BMP）
- 文字工具（需要 16×16 中文字库）
