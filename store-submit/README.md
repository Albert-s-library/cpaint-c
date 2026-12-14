# PixelStudio —— 商店提交包

这个文件夹里的内容就是提交给 [ClassPad.Dev Store](https://classpaddev.github.io/store/) 的全部文件，
目录结构已经按商店仓库的路径摆好，**直接拷贝过去即可**。

```
store-submit/
├─ README.md                          ← 本文件（提交步骤）
├─ FEATURES.md                        ← 功能底稿
├─ check_submit.py                    ← 本地校验：YAML 能否被商店解析器读懂 + 图片是否齐全
├─ apps/
│  └─ pixelstudio.yml                 ← 应用条目（id 46）
└─ static/images/
   ├─ cover/PixelStudio.png           ← 封面 320×528
   └─ pixelstudio/
      ├─ draw.png   main canvas with artwork
      ├─ menu.png   full-screen layer menu
      ├─ select.png selection action bar
      ├─ color.png  colour picker
      ├─ brush.png  brush settings
      ├─ file.png   filename dialog
      ├─ zoom.png   zoomed view with pixel grid
      └─ shape.png  shape picker
```

## 一、条目里的身份信息

- 商店显示名：`pixelstudio`
- slug：`pixelstudio`
- author：`SaphriNeko`
- 简介（`description`）：≤160 字符，已在 `apps/pixelstudio.yml` 中
- 提交 PR 用的 GitHub 账号：`Albert-s-library`（fork 和 PR 作者是仓库账号，不要求和 `author` 字段同名）
- 格式：`.hh3`
- 版本号：**商店 YAML 没有 version 字段**。2.0.0 写在 `.hh3` 的元数据和 GitHub Release 的 tag 里，不要往 YAML 里加 `version:`。

## 二、提交前必须确认

`.hh3` 的最新 Release 必须是显示 **pixelstudio / SaphriNeko / 2.0.0** 的那份：

```powershell
# 在浏览器打开确认：
# https://github.com/Albert-s-library/pixelstudio/releases/latest
# https://github.com/Albert-s-library/pixelstudio/releases/latest/download/pixelstudio.hh3
```

`downloadUrl` 用的是 `releases/latest/download/pixelstudio.hh3`，所以：

- 新版本要发一个 **Release（例如 tag `v2.0.0`）**，附件名保持 `pixelstudio.hh3`；商店条目以后出新版不用再改。
- 如果 GitHub Actions 从源码重建：先把 `platform/hh3/main.c` 里的 `APP_NAME`、`APP_AUTHOR`、`APP_DESCRIPTION`、`APP_VERSION` 改成
  `pixelstudio` / `SaphriNeko` / `powerful pixel art studio` / `2.0.0`，否则 CI 会构建出旧版 1.5.0 的元数据。
- 如果直接上传已经改好元数据的 `.hh3`，发完 Release 后下载一次上面的 latest 直链核对，确认是 pixelstudio 2.0.0。
- 文件名如果从 `pixelstudio.hh3` 改成别的，YAML 的 `downloadUrl` 也要一起改。

## 三、提交步骤（约 5 分钟）

```powershell
# 1. fork（网页上点 Fork 也行）
gh repo fork ClasspadDev/store --clone=false
git clone https://github.com/Albert-s-library/store.git
cd store
git checkout -b add-pixelstudio

# 2. 把本文件夹里的东西按原路径拷进去
Copy-Item ..\pixelstudio\store-submit\apps\pixelstudio.yml apps\
Copy-Item ..\pixelstudio\store-submit\static\images\cover\PixelStudio.png static\images\cover\
Copy-Item ..\pixelstudio\store-submit\static\images\pixelstudio static\images\ -Recurse

# 3. 校验，然后提交
python ..\pixelstudio\store-submit\check_submit.py .
git add apps/pixelstudio.yml static/images/cover/PixelStudio.png static/images/pixelstudio
git commit -m "Add PixelStudio"
git push -u origin add-pixelstudio

# 4. 向 main 开 PR
gh pr create --repo ClasspadDev/store --base main --title "Add PixelStudio" `
  --body "PixelStudio: a pixel art studio for the CASIO ClassPad II (fx-CP400). Two alpha layers, smooth brushes, shapes, Bezier pen, selection, 16x zoom, BMP import/export. Source: https://github.com/Albert-s-library/pixelstudio"
```

维护者一般几天内 review。合并后站点 Actions 会重新部署，页面是
`https://classpaddev.github.io/store/p/pixelstudio/`。

## 四、本地校验

商店的 YAML 解析器是**自己写的极简版**（`src/lib/meta.js`），不是标准 YAML 库，所以先跑一遍：

```powershell
python check_submit.py                        # 校验本文件夹
python check_submit.py path\to\store          # 同时检查 id 是否和已有 apps/ 冲突
```

它会做四件事：

1. 用商店那套解析规则解析 `apps/pixelstudio.yml`（平铺 key、`|` 字面块、`  - item` 列表）
2. 检查必填字段、`description` ≤160 字符
3. 检查 `image` / `screenshots` 指向的文件存在、是 320×528 PNG、≤250 KB
4. 传了商店 clone 时检查 `id` 是否被 `apps/` 里别的条目占用（当前本地 clone 最大 id 45，46 空闲）

也可以在商店仓库里直接：

```powershell
node scripts\build-meta.js      # 生成 meta.json，顺带验证 YAML 语法
```

## 五、YAML 字段速查

| 字段 | 必填 | 说明 |
|---|---|---|
| `id` | ✓ | `apps/` 目录里**下一个空号**（本地 clone 当前最大 45，所以先填 46；提交前同步上游再确认一次） |
| `slug` | ✓ | URL 用，全小写带连字符：`pixelstudio` |
| `name` | ✓ | 显示名：`pixelstudio` |
| `author` | ✓ | 显示作者：`SaphriNeko` |
| `description` | ✓ | 一行摘要，**≤160 字符** |
| `downloadUrl` | ✓ | 用 `releases/latest/download/pixelstudio.hh3` 就永远指向最新 |
| `detailsUrl` | 选 | 仓库地址 |
| `format` | ✓ | `.hh3`（或 `.hh2` / `.py`） |
| `image` | ✓ | `/store/images/cover/PixelStudio.png` —— **前缀必须是 `/store`**（站点 base path 是 `/store`，文件实际在 `static/images/...`） |
| `position` | 选 | 封面裁剪位置，`center` / `top` / `0 20%` |
| `screenshots` | 选 | 最多 8 张，路径同样 `/store/images/...` |
| `tags` | ✓ | 首页可筛的有：`Game Action Puzzle Classic Strategy RPG Emulator Programming Utility Education Math AI Graphics` |
| `longDescription` | 选 | Markdown，详情页渲染。**注意**：解析器遇到 ` #` 会当注释截断，值里别出现“空格+井号” |

图片规格：PNG，320×528（原生分辨率），封面 ≤250KB；必须是**程序真实截图**，不能拼贴 mockup、不能 AI 生成或同人图。

## 六、常见退回原因

- `image` / `screenshots` 路径少了 `/store` 前缀 → 页面图裂
- `id` 和 `apps/` 里已有条目撞号
- 图片不是 320×528 或不是真实截图
- `downloadUrl` 指向 404（先自己点一遍）
- 下载到的 `.hh3` 还是旧名字 / 旧版本（latest 指向了旧 Release）
- YAML 里用了嵌套 map 或 `key:` 多行缩进的非列表内容 —— 极简解析器读不了

## 七、以后更新版本

`downloadUrl` 用的是 `latest`，所以**只发新 Release 就行**，商店条目不用动。
要改文案就再开一个 PR 改 `apps/pixelstudio.yml`。

> 文案维护：`apps/pixelstudio.yml` 的简介和 README 的“PixelStudio 商店简介”一节由作者本人维护，AI 不要代改。
