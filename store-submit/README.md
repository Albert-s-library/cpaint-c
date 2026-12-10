# CPaint-C —— 商店提交包

这个文件夹里的内容就是提交给 [ClassPad.Dev Store](https://classpaddev.github.io/store/) 的全部文件，
目录结构已经按商店仓库的路径摆好，**直接拷贝过去即可**。

```
store-submit/
├─ README.md                          ← 本文件（提交步骤）
├─ FEATURES.md                        ← 最基本的功能说明（中英），写长描述时直接用
├─ check_submit.py                    ← 本地校验：YAML 能否被商店解析器读懂 + 图片是否齐全
├─ apps/
│  └─ cpaint-c.yml                    ← 应用条目
└─ static/images/
   ├─ cover/CPaintC.png               ← 封面 320×528
   └─ cpaint-c/
      ├─ draw.png   主界面（画好的作品）  ← 也是详情页第一张
      ├─ menu.png   全屏菜单
      ├─ select.png 选框操作条
      ├─ color.png  取色界面
      ├─ brush.png  笔刷界面
      ├─ file.png   文件名对话框
      └─ zoom.png   8× 放大 + 像素网格
```

## 一、准备

- GitHub 账号：`Albert-s-library`（YAML 里的 `author` 就是它）
- 应用已经发过 Release，直链形如
  `https://github.com/Albert-s-library/cpaint-c/releases/latest/download/cpaint.hh3`
  （用 `latest` 的话，以后出新版**不用再改 YAML**）

## 二、提交步骤（约 5 分钟）

```bash
# 1. fork + clone（网页上点 Fork 也行）
gh repo fork ClasspadDev/store --clone=true
cd store

# 2. 开分支
git checkout -b app/cpaint-c

# 3. 把本文件夹里的东西按原路径拷进去
cp -r <本目录>/apps/cpaint-c.yml            apps/
cp -r <本目录>/static/images/cover/CPaintC.png static/images/cover/
cp -r <本目录>/static/images/cpaint-c       static/images/

# 4. 校验（见第三节），然后提交
git add apps/cpaint-c.yml static/images/cover/CPaintC.png static/images/cpaint-c
git commit -m "Add CPaint-C"

# 5. 推到自己 fork 并开 PR
git push -u origin app/cpaint-c
gh pr create --repo ClasspadDev/store --base main \
  --title "Add CPaint-C" \
  --body "Native C paint app for the fx-CP400 (2 alpha layers, smooth brush, selection, BMP import/export). Built with the HollyHock-3 SDK, source: https://github.com/Albert-s-library/cpaint-c"
```

维护者一般几天内 review。合并后站点 Actions 会重新部署，页面是
`https://classpaddev.github.io/store/p/cpaint-c/`。

## 三、本地校验

商店的 YAML 解析器是**自己写的极简版**（`src/lib/meta.js`），不是标准 YAML 库，所以先跑一遍：

```bash
python3 check_submit.py path/to/store      # 指向 clone 下来的商店仓库根目录
```

它会做三件事：

1. 用商店那套解析规则解析 `apps/cpaint-c.yml`（平铺 key、`|` 字面块、`- item` 列表）
2. 检查必填字段、`description` ≤160 字符、`id` 在 `apps/` 里没被占用
3. 检查 `image` / `screenshots` 指向的文件真的存在、尺寸是 320×528

也可以在商店仓库里直接：

```bash
node scripts/build-meta.js      # 生成 meta.json，顺带验证 YAML 语法
```

## 四、YAML 字段速查

| 字段 | 必填 | 说明 |
|---|---|---|
| `id` | ✓ | `apps/` 目录里**下一个空号**（当前最大 45，所以填 46；`python/` 是另一套编号，会撞，不用管） |
| `slug` | ✓ | URL 用，全小写带连字符 |
| `name` | ✓ | 显示名 |
| `author` | ✓ | 用户名/真名 |
| `description` | ✓ | 一行摘要，**≤160 字符** |
| `downloadUrl` | ✓ | 用 `releases/latest/download/cpaint.hh3` 就永远指向最新 |
| `detailsUrl` | 选 | 仓库地址 |
| `format` | ✓ | `.hh3`（或 `.hh2` / `.py`） |
| `image` | ✓ | `/store/images/cover/CPaintC.png` —— **前缀必须是 `/store`**（站点 base path 是 `/store`，文件实际在 `static/images/...`） |
| `position` | 选 | 封面裁剪位置，`center` / `top` / `0 20%` |
| `screenshots` | 选 | 最多 8 张，路径同样 `/store/images/...` |
| `tags` | ✓ | 首页可筛的有：`Game Action Puzzle Classic Strategy RPG Emulator Programming Utility Education Math AI Graphics`；其它值只显示不能筛（如 `Drawing`） |
| `longDescription` | 选 | Markdown，详情页渲染。**注意**：解析器遇到 ` #` 会当注释截断，值里别出现"空格+井号" |

图片规格：PNG，320×528（原生分辨率），封面 ≤250KB；必须是**程序真实截图**，不能拼贴 mockup、不能 AI 生成或同人图。

## 五、常见退回原因

- `image` / `screenshots` 路径少了 `/store` 前缀 → 页面图裂
- `id` 和 `apps/` 里已有条目撞号
- 图片不是 320×528 或不是真实截图
- `downloadUrl` 指向 404（先自己点一遍）
- YAML 里用了嵌套 map 或 `key:` 多行缩进的非列表内容 —— 极简解析器读不了

## 六、以后更新版本

`downloadUrl` 用的是 `latest`，所以**只发新 Release 就行**，商店条目不用动。
要改文案就再开一个 PR 改 `apps/cpaint-c.yml`。
