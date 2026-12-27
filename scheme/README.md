# 小白 T9 Linux Rime 方案负载（`scheme/`）

本目录是小白 T9 输入法在 Linux 上交付的**纯 Rime 方案负载**，由 Linux 部署/安装器复制到当前输入法框架的用户 Rime 目录后，由系统 `rime_deployer` 编译生效。这里不包含 Weasel、Rime 引擎、词典编译器二进制或任何平台运行库；也不复制或修改系统共享目录 `/usr/share/rime-data/default.yaml`。

- 方案标识：`xiaobai_simp`
- 负载版本：`2025.11.24-linux1`
- 已验证环境：Deepin 25 沙箱 + 宿主 rootfs 中的 fcitx5-rime / librime 1.17.0 / librime-plugin-lua 1.17.0（见“隔离验证记录”）
- 支持设计：fcitx5-rime 用户目录 `~/.local/share/fcitx5/rime`（`XDG_DATA_HOME` 下 `fcitx5/rime`）与 fcitx4-rime 用户目录 `~/.config/fcitx/rime`（`XDG_CONFIG_HOME` 下 `fcitx/rime`）由安装器按框架选择；本负载本身不含硬编码用户目录路径。本轮仅运行验证 Deepin 25 + fcitx5，fcitx4 只做路径与设计适配。

## 1. 目录内容

`manifest.json` 是部署工具（`linux/` 公共核心库 `InstallService`）读取的方案清单，`files` 中每一项均为相对本目录的 POSIX 路径，且与实际负载文件一一对应：

| 文件 | 说明 |
| --- | --- |
| `manifest.json` | 方案清单：`name=xiaobai_simp`、`version=2025.11.24-linux1`、`schema=xiaobai_simp`、22 个 `files`（不含清单自身与 README） |
| `xiaobai_simp.schema.yaml` | 主方案；在 `engine.translators` 增挂 `lua_translator@*xiaobai_kaomoji`（其余与上游 `output/data/xiaobai_simp.schema.yaml` 一致；SHA-256 `75a441f5…30f536a4`） |
| `xiaobai_simp.dict.yaml` | 主词典配置（从上游发布安装包重建，见 §2） |
| `xiaobai_simp.custom.yaml` | 用户级补丁初始内容：指定 `simplifier/opencc_config: /usr/share/opencc/t2s.json`；T9 设置受管键由控制中心/安装器按 `docs/rime-audit.md` §5.7 合并写入，不在此预置 |
| `default.custom.yaml` | 用户级启用补丁参考（手工直接复制场景）：`schema_list/+` 追加 `xiaobai_simp`；**安装器路径不再使用该追加语义**——安装时按共享目录实际可用 schema 生成/合并显式 `schema_list`（见 §3.3 与 `docs/installer.md` §5），且安装器跳过复制本文件 |
| `dicts/`（14 个） | 13 个 `xiaobai_simp.dict.yaml` 启用导入词典（均与上游 `output/data/dicts/` 字节一致）+ `dicts/ywz.dict.yaml`（上游颜文字词库，644 行/16,828 B，含 628 条可解析 `7+拼音` 码、8 分类；**不并入** `import_tables`，仅由 `xiaobai_kaomoji.lua` 读取） |
| `lua/t9_code_comment.lua` | 候选编码显示过滤器；修复了用户目录路径（见 §3） |
| `lua/xiaobai_emoji.lua` | 颜文字/emoji 翻译器；增加 `xiaobai/emoji` 开关 guard（默认开启，见 §3） |
| `lua/xiaobai_learning.lua` | 学习记忆翻译器；与上游字节一致，使用 `rime_api.get_user_data_dir()` |
| `lua/xiaobai_kaomoji.lua` | Linux 新增：读取用户目录 `dicts/ywz.dict.yaml`，把 `7+分类拼音` 码生成 `[分类]` 颜文字候选；受 `xiaobai/kaomoji` 开关控制（默认关，见 §3） |
| `README.md` | 本说明；部署清单显式列出文件，因此 README 不会被安装器复制 |

启用的 13 个导入词典：`luna_pinyin`、`sys`、`d_av`、`d_pokemon`、`d_wow`、`punctuation`、`abc`、`word`、`sogou_chengyusuyu`、`sogou_yaoming`、`sogou_shici`、`sogou_wow`、`sogou_one_piece`。

`build/` 下的 `*.prism.bin`、`*.reverse.bin`、`*.table.bin`、`build/default.yaml`、`user.yaml` 均由系统 `rime_deployer` 在部署时生成，**不预置、不随负载分发**；`essay.txt` 使用系统共享数据。上游 `output/data/` 里的 Weasel 主题（`weasel.yaml`、预览图）、Windows 批处理与上游 `output/rime.lua` 不纳入本方案（`rime.lua` 不被任何已启用组件引用；`numkeyboard`/`t9keyboard` 的 Linux 适配属于 `linux/` 工具范围）。

## 2. 来源、缺失词典重建与版本决策

上游参考副本只读目录 `.tmp/upstreams/xiaobai-t9/` 的 `output/data/` 不含 `xiaobai_simp.dict.yaml`（原仓库 `.gitignore` 忽略 `output/data/*.yaml`），且上游 tarball 未携带可直接部署的主词典与构建/索引产物。重建来源是上游发布安装包 `xiaobait9-2025.11.24-installer.exe` 内的 NSIS 数据文件 `data/xiaobai.dict.yaml`：

- 载体：`.tmp/release/xiaobait9-2025.11.24-installer.exe`（21,656,644 字节；PE 覆盖层 NSISBI-LZMA，偏移 `0x35000`，长度 `0x1472444`）。
- 安装包内 `data/xiaobai.dict.yaml` 为 1499 字节、CRLF、`name: xiaobai`、`vocabulary: essay-zh-hans`；发布安装包还带有较旧的 `data/xiaobai_simp.schema.yaml`（9533 B）及 `opencc` 等数据。本负载的 schema 与 Lua 以较新的上游源码包 `output/data/` 为准，安装包仅用于取回缺失的主词典。
- 重建操作（仅两处必须修正，其余内容与导入顺序保持发布包原样）：
  1. `name: xiaobai` → `name: xiaobai_simp`，使主词典文件名、`schema_id`、`translator.dictionary/prism` 一致；
  2. `vocabulary: essay-zh-hans` → `vocabulary: essay`，对应系统共享词频文件 `essay.txt`（`rime_deployer` 日志 `reading tsv file: .../essay.txt` 证实）。
  3. CRLF 转 LF；不增删词条、不编造词典。
- 生成文件 49 行、1447 字节，SHA-256 `c6aa75d8f8cbec2fa7f0595409590aa66763a670f04ec0eb67e00651bf849bc2`。
- **不交付**重建前的原始 `xiaobai.dict.yaml`；导入表引用保持 `dicts/...`，与上游 `schema`、`lua` 的目录布局一致。
- 完整性：`xiaobai_learning.lua` 与全部 13 个启用导入 `dicts/*.dict.yaml` 和上游逐字节一致；`t9_code_comment.lua` 修复路径、`xiaobai_emoji.lua` 增加开关 guard、`xiaobai_simp.schema.yaml` 增挂 kaomoji 翻译器；新增 `lua/xiaobai_kaomoji.lua`、`dicts/ywz.dict.yaml` 与两个用户补丁/Linux 说明文件。

## 3. Linux 兼容修复与设计

1. **`APPDATA` 硬编码（`lua/t9_code_comment.lua`）**
   - 上游：`os.getenv("APPDATA") .. "\\Rime\\bmzs.txt"`，仅 Windows，且依赖 Lua 环境变量。
   - Linux：优先 `rime_api.get_user_data_dir() .. "/bmzs.txt"`；仅在缺少 `rime_api` 时回退 `APPDATA` 兼容路径。`bmzs.txt` 内容仍为 `1` 显示数字编码、`0`/不存在显示拼音注释；文件位于当前用户 Rime 目录，不写共享目录。已验证 `64` 在 `bmzs.txt=1` 时注释显示 `[64]`，`=0` 或文件缺失时显示 `[ni]/[mi]` 且无错误。
2. **OpenCC 配置路径（`xiaobai_simp.custom.yaml`）**
   - 上游 schema 的 `simplifier/opencc_config` 指向随 Weasel 分发的相对/Windows 数据；Linux 改用用户目录补丁指向系统 `/usr/share/opencc/t2s.json`（Deepin 25 由 `libopencc-data` 提供），不修改 `/usr/share/rime-data/default.yaml` 或共享 schema。
   - 若目标发行版路径不同，只需改用户目录的 `xiaobai_simp.custom.yaml`，或重装时提供自己的补丁。
   - 沙箱内 `/usr/share/opencc` 不存在，验证时在临时用户目录把该路径映射为宿主 rootfs 等价文件 `/run/host/rootfs/usr/share/opencc/t2s.json`；负载中仍保留标准 `/usr/share/opencc/t2s.json`。
3. **启用方案（`default.custom.yaml`）**
   - **安装器路径（alpha1-2，T0 修复）**：安装器通过公共核心库 `RimeCustomPatch` 按共享目录实际存在的 `<id>.schema.yaml` 在用户目录 `default.custom.yaml` 生成/合并**显式 `schema_list`**——`analyzeSharedSchemaList()` 分析共享 `default.yaml` 的 `schema_list` 中实际可用的方案，`effectiveSchemaList()` 保留可用共享项与用户可用项并在末尾确保 `xiaobai_simp`，`mergeEffectiveSchemaList()` 写入显式 `schema_list`、移除旧 `schema_list/+`、保留其它 patch 键/注释/换行且幂等；不覆盖系统 `/usr/share/rime-data/default.yaml` 或该目录下任何文件（见 `docs/installer.md` §5 与 `docs/verification.md` §15）。旧的 `enableSchema()` `schema_list/+` 追加语义仅在共享 `default.yaml` 不可解析时作为回退。安装器读取本目录的 `default.custom.yaml` 时会**跳过复制**并按当前用户目录合并，避免覆盖用户已有配置（与 `tst_install_service.cpp` 的 `writePayload` 约定一致）。
   - **手工直接复制场景（本文件模板语义，未变）**：手工直接复制本目录做临时验证时，`default.custom.yaml` 的 `schema_list/+` 是 Rime 原生追加语义，会在共享默认方案列表（luna_pinyin 等）后追加 `xiaobai_simp`，实测部署出 9 个方案、0 失败（§6、§7 记录）；注意该模板文件内注释仍描述旧安装器行为，以本说明为准（文件本身不在 alpha1-2 变更范围内）。
4. **Lua 依赖**
   - `t9_code_comment.lua`、`xiaobai_emoji.lua`、`xiaobai_learning.lua` 均需系统 `librime-plugin-lua`；上游 schema 的 3 个 Lua 组件和 `lua_filter@*t9_code_comment` 保持启用。普通 librime 会报无法创建 Lua 组件，这不是负载缺文件。
   - `xiaobai_learning.lua` 使用 `rime_api.get_user_data_dir()` 写 `xiaobai_learned.tsv`，适配 fcitx4/fcitx5 两种用户目录，不依赖 Windows 路径。
5. **输入与按键语义（不修改按键事件）**
   - 上游 `schema` 的 `key_binder` 用 `KP_*` 键位触发 T9 组合，数字键 `1`–`9` 的 `send_sequence "{N}{Return}"` 在无候选菜单时发送数字与回车（用于实体小键盘/数字键行为）。在 Linux 上需由 Rime schema / fcitx5-rime 或 onboard 布局提供 `KP_*` keysym；本项目不监听、不合成、不重写系统键盘事件，不通过 root 做按键映射。隔离测试直接向 Rime 发送 `KP_*` keysym（`@0xffb6,0xffb4` 等），验证 `64` 组合候选与选词。
   - `KP_Enter` 保留为提交原始编码（实测提交 `64`）；ASCII `0x36,0x34` 也提交 `64`；数字解码/中文选词通过 `KP_*` 组合完成。这是上游 schema 行为，本负载未改动 schema 键盘绑定。
6. **平台排除项**
   - 不包含 `weasel.yaml`、Weasel 预览图、`*.bat`、`install.nsi`、Windows 的 `numkeyboard.txt`/`t9keyboard*.txt` 运行脚本；`rime-install-config.bat` 的部署职责由 `linux/` 的安装器与核心库替代。
   - `word.dict.yaml` 内部 `name: abc` 与 `abc.dict.yaml` 同名，且部分扩展词典存在重复词条；这是上游数据现状，部署日志有 512 条 `duplicate word definition` 警告但无失败，未擅自改名词典。
7. **T9 设置项（用户补丁，不改造方案锚点）**
   - 上游 `t9configui` 直接改安装目录 schema/dict 文本；Linux 不改 `scheme/` 或共享数据，全部设置通过用户 Rime 目录的 `xiaobai_simp.custom.yaml` / `default.custom.yaml` / `bmzs.txt` 实现。受管键、取值、默认值、写入位置、保留用户已有键与整表替换规则见 `docs/rime-audit.md` §5.7（控制中心实现必须遵守）。
   - `speller/algebra` 与 `key_binder/bindings` 顺序敏感，Rime custom patch 不支持原位/`@before` 插入（`RimeCustomPatch::validatePatchKey` 拒绝 `@`），因此模糊音 19 组、多一码、7 键筛选、方向键翻页均以**整表替换**写入；`speller/delimiter` 单独控制 7 键分隔/筛选。`scheme/xiaobai_simp.schema.yaml` 保持上游结构，无需为该功能增加锚点。
8. **emoji 开关（`xiaobai/emoji`）**
   - 上游开关改 `simplifier@emoji_suggestion`，但本方案没有该组件（emoji 由 `lua_translator@*xiaobai_emoji` 提供）。Linux 在 `xiaobai_emoji.lua` 入口判断 `xiaobai/emoji ~= false`：未设置/`true`=开启（与上游默认一致），`false`=不产生 emoji 候选；不写 `simplifier@emoji_suggestion`。已验证默认 `7426` 出 🔥，关闭后无 emoji 且不影响普通候选。
9. **颜文字（`xiaobai/kaomoji` + `ywz.dict.yaml`）**
   - 上游通过主词典 `import_tables` 启停 `ywz`；Linux 不编辑主词典（用户目录 dict 是部署产物，重建代价高且不能改共享数据），改为随负载分发 `dicts/ywz.dict.yaml`（纯数据，不被 import），由新增 `lua/xiaobai_kaomoji.lua` 在输入以 `7` 开头且长度 ≥4 时按 `7+分类拼音` 的九键码查 `ywz` 词条，生成 `[分类]` 候选（quality 100/90）；`xiaobai/kaomoji: true` 开启（默认关），关闭或未设置时不产生任何候选。仅 `7+分类拼音` 码参与；`7` 单独、`7+短码` 与普通标点行为不变。已验证 `71496414` 输出 5 个 `[生气]` 颜文字（`(╯°□°）╯︵ ┻━┻` 等），与 emoji 可共存（同时开启时 emoji 在前、颜文字在后）。

## 4. 依赖清单

构建/重建期（不需要随负载分发）：

- 上游参考副本 `.tmp/upstreams/xiaobai-t9/output/data/`（只读；方案、词典、Lua 来源）。
- 上游发布安装包 `.tmp/release/xiaobait9-2025.11.24-installer.exe`（仅用于取回发布词典；本仓库不提交该安装包）；或已安装环境中等价的 `xiaobai.dict.yaml` 发布资产。
- `python3`（隔离验证脚本与清单校验；非运行时依赖）。

部署/运行期（由目标系统提供）：

- `rime_deployer`（Deepin 25：`librime-bin` / `librime1` 1.17.0）。
- Rime 共享数据 `/usr/share/rime-data/`，至少包含共享 `default.yaml`、`essay.txt`（词频）、`stroke.schema.yaml`（主方案 `dependencies: stroke`）及系统现有默认方案；不需要 `rime-data-*` 中的小白方案包。
- `librime-plugin-lua`（Deepin 25 提供 `librime-lua.so`；本负载的 3 个 Lua 组件需要它）。
- OpenCC 简体转换数据 `/usr/share/opencc/t2s.json`（Deepin 25 `libopencc-data`）。
- 输入法框架：`fcitx5-rime` 5.1.10（Deepin 25 验证）或设计适配的 fcitx4-rime；fcitx 负责加载 Rime 插件并按框架用户目录加载本负载。
- 字体/图形界面（`xiaobai_emoji.lua` 输出 emoji/符号）：由桌面字体提供；本负载不分发字体。

## 5. 部署方式

- **推荐**：使用后续 `linux/` 的一键部署安装工具（DTK6/Qt6）。它由 `InstallService` 根据所选框架解析用户目录（fcitx5：`$XDG_DATA_HOME/fcitx5/rime`，默认 `~/.local/share/fcitx5/rime`；fcitx4：`$XDG_CONFIG_HOME/fcitx/rime`，默认 `~/.config/fcitx/rime`），校验 `manifest.json` 后按事务复制负载、合并 `default.custom.yaml`、调用 `rime_deployer --build <用户Rime目录> /usr/share/rime-data <用户Rime目录>/build`，并在启用框架时重载 fcitx。安装器不写 `/usr/share/rime-data/`。
- 本目录的 `xiaobai_simp.custom.yaml` 属于用户补丁负载：如果目标用户已有同名自定义补丁，安装器应有备份/回滚与冲突保护；请先备份再覆盖，或手工合并 OpenCC 路径设置。
- 手工验证可按 §6 复制；实际长期使用应通过安装器完成，避免额外覆盖用户已有 `default.custom.yaml`。

## 6. 可复现隔离验证

以下均在项目根执行，临时文件只写 `.tmp/scheme-verify/`；不运行 git 写操作，不修改宿主共享数据。宿主有系统命令时可直接用 `rime_deployer`；本沙箱通过 `/run/host/rootfs` 调用宿主二进制（`.tmp/probe/rimehost` 是前序探测阶段放置的临时库目录，不属于 `scheme/` 交付物）。

```bash
ROOT=$PWD
DEST=$ROOT/.tmp/scheme-verify/user
rm -rf "$DEST" && mkdir -p "$DEST" "$ROOT/.tmp/scheme-verify/home"

# 按 manifest 复制 20 个负载文件到隔离用户目录
python3 - "$ROOT/scheme" "$DEST" <<'PY'
import json, shutil, sys
from pathlib import Path
src, dst = Path(sys.argv[1]), Path(sys.argv[2])
manifest = json.loads((src / "manifest.json").read_text(encoding="utf-8"))
for rel in manifest["files"]:
    target = dst / rel
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src / rel, target)
PY

# 仅本沙箱：目标 rootfs 的 OpenCC 数据位于 /run/host/rootfs，等价映射到标准路径；真实宿主不执行此行
sed -i 's#/usr/share/opencc/t2s.json#/run/host/rootfs/usr/share/opencc/t2s.json#' \
  "$DEST/xiaobai_simp.custom.yaml"

# 部署（真实宿主直接运行 rime_deployer；沙箱经加载器调用宿主 rootfs）
mkdir -p "$DEST/build"
L=/run/host/rootfs/lib64/ld-linux-x86-64.so.2
LP=$ROOT/.tmp/probe/rimehost/lib:/run/host/rootfs/usr/lib/x86_64-linux-gnu:/run/host/rootfs/lib/x86_64-linux-gnu
HOME="$ROOT/.tmp/scheme-verify/home" GLOG_logtostderr=1 \
  "$L" --library-path "$LP" /run/host/rootfs/usr/bin/rime_deployer \
  --build "$DEST" /run/host/rootfs/usr/share/rime-data "$DEST/build" \
  > "$ROOT/.tmp/scheme-verify/deploy.log" 2>&1
echo "deploy exit=$?"
grep -E 'patching simplifier/opencc_config|finished updating schemas|loading preset vocabulary|Error opening db|^E ' \
  "$ROOT/.tmp/scheme-verify/deploy.log" | grep -v 'Encode failure' || true

# 可选：用本仓库探测工具向已部署夹具发送 KP_* keysym（非交付工具）
HOME="$ROOT/.tmp/scheme-verify/home" \
  "$L" --library-path "$LP" "$ROOT/.tmp/probe/rime_probe" \
  "$DEST" /run/host/rootfs/usr/share/rime-data xiaobai_simp '@0xffb6,0xffb4'
# 期望：current_schema=xiaobai_simp；preedit=[64]；候选首位“你”，含“呢/日/米/儿”
```

校验点：`DEST/default.custom.yaml` 含 `schema_list/+`；`DEST/build/xiaobai_simp.table.bin`、`prism.bin`、`reverse.bin` 存在；`DEST/build/default.yaml` 的 `schema_list` 含 `xiaobai_simp`；部署前后对 `/run/host/rootfs/usr/share/rime-data/default.yaml` 做 `sha256sum` 对比应不变。真实宿主上把 OpenCC 路径映射行去掉即可，其余命令相同（`rime_deployer` 需在系统 `PATH`）。

## 7. 隔离验证记录（2026-12-21，Deepin 25 沙箱）

环境证据：宿主 rootfs 的 `rime_deployer` / `librime` 1.17.0、`librime-plugin-lua` 1.17.0、`fcitx5-rime` 5.1.10 与共享 `/usr/share/rime-data/default.yaml` 存在；本沙箱无 Xvfb/Weston，为不干扰宿主显示 `:0`，未启动真实 fcitx5 会话/图形界面，本轮验证为 Rime 核心部署与 keysym 探针，完整 GUI/安装器与 fcitx5 交互留待后续集成验收。审计当时 fcitx4 仅路径设计；后续 UOS 20 最终复验已完成 fcitx4 构建、全量 CTest 与真实只读检查（`docs/verification.md` §7、§10.2）。

1. **按 `manifest.json` 的发布负载夹具**（`.tmp/scheme-verify/shipped-user`，将 OpenCC 路径仅映射到 rootfs 等价文件）：
   - `rime_deployer --build` 退出码 `0`；日志 `patching simplifier/opencc_config`、`loading preset vocabulary: essay`、`finished updating schemas: 9 success, 0 failure.`；无 `Error opening db`，11 条 `Encode failure`（稀有 emoji 字符）与 512 条重复词条警告均为上游数据固有，不影响部署。
   - `build/default.yaml` 的 `schema_list`：`luna_pinyin`、`luna_pinyin_simp`、`luna_pinyin_fluency`、`bopomofo`、`bopomofo_tw`、`cangjie5`、`stroke`、`terra_pinyin`、`xiaobai_simp`（追加语义生效）。
   - `build/xiaobai_simp.prism.bin` 264,464 B、`xiaobai_simp.reverse.bin` 292,912 B、`xiaobai_simp.table.bin` 43,873,444 B，`xiaobai_simp.schema.yaml` 9,147 B。
   - 探针 `@0xffb6,0xffb4`（KP_6、KP_4）：`preedit=[64] cursor=2`，候选 `0: 你 [ni]`、`1: 呢 [ni]`、`2: 日 [mi]`、`3: 米 [mi]`、`4: 儿 [ni]`；`current_schema=xiaobai_simp`。
   - 共享 `/run/host/rootfs/usr/share/rime-data/default.yaml` 前后 SHA-256 均为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`，mtime 未变。
2. **组合/选词/学习/编码显示/emoji/Lua 行为**（早期隔离夹具 `.tmp/scheme-verify/user`，同样使用 manifest 负载与映射后的 OpenCC 路径）：
   - `KP_6 KP_4 KP_0`：提交并自动学习 `你`，生成 `user/xiaobai_learned.tsv` 行 `64	你`（学习路径落到用户目录，不写共享数据）。
   - `KP_6 KP_4 KP_Enter`：提交 `64`；ASCII `0x36,0x34` 提交 `64`（上游 `KP_Enter`/原始数字行为）。
   - `KP_7 KP_2 KP_4 KP_8 KP_6 KP_1 KP_4`（7248614）：候选 `☀️/☁️/☂️/⛄/☔`，注释 `[天气]`（`xiaobai_emoji.lua` 工作）。
   - `user/bmzs.txt=1`：`64` 候选注释显示 `[64]`；`bmzs.txt=0` 或文件不存在：注释显示 `[ni]/[mi]`，无 Lua 报错（修复后的 `t9_code_comment.lua` 工作，缺失文件安全回退）。
   - 部署日志显示 `librime-lua.so` 被加载并注册，3 个 Lua 组件无 `error creating translator/filter` 报错。
3. **未映射的原始路径夹具**（`.tmp/scheme-verify/literal-user`，完整保留负载中的 `/usr/share/opencc/t2s.json`）：
   - `rime_deployer --build` 仍退出 `0`、`2 success, 0 failure`（只部署 `xiaobai_simp` 时），但沙箱缺少字面量 `/usr/share/opencc/t2s.json`，运行探针出现 `E simplifier.cc:50] opencc config not found: /usr/share/opencc/t2s.json`，候选显示繁体 `兒`。
   - 宿主 rootfs 中该等价文件存在：`/run/host/rootfs/usr/share/opencc/t2s.json`；因此真实 Deepin 25 上路径成立，简体候选应为 `儿`（映射夹具已验证）。若目标系统无此路径，需修改 `xiaobai_simp.custom.yaml` 的 `simplifier/opencc_config`。
4. **清单与完整性校验**：
   - `scheme/manifest.json` 的 22 个 `files` 与目录内负载文件完全一致；所有负载文本为 UTF-8、LF，无符号链接、无 ELF/二进制可执行文件，无绝对用户目录硬编码（仅 `/usr/share/opencc/t2s.json` 为系统数据路径）。
   - 关键哈希（SHA-256）：
     - `xiaobai_simp.schema.yaml`: `75a441f528896f73c1dbe8667a5f50fbbda772fb2fc07be34e64957830f536a4`
     - `xiaobai_simp.dict.yaml`: `c6aa75d8f8cbec2fa7f0595409590aa66763a670f04ec0eb67e00651bf849bc2`
     - `xiaobai_simp.custom.yaml`: `c6b8596ba7115e0956f4c9a1fa88ed530ebedb0e5deb3e77419b944db6096170`
     - `default.custom.yaml`: `65a3dc05190a405a6f2b5147fa4eb0d21d49b60692d2cab84b3a49445a7ef573`
     - `lua/t9_code_comment.lua`: `2c0c2a376cea1c39709eb862e8b6356dd69d0dd00f82430201bb40b9cd14a347`
     - `lua/xiaobai_emoji.lua`: `c98efe1621f57d5e8c1262696cec59189346e9c3df128315ff4827a92325ca46`
     - `lua/xiaobai_learning.lua`: `f1a7a0ec276587d3e82f91763a84b0b01f2e95cddd61ed2439b559550e6c3c3e`
     - `lua/xiaobai_kaomoji.lua`: `429ed89cf27509c4f3ad5e4481b4cf2bb77aaa93f8b975606b06279e78d793fd`
     - `dicts/ywz.dict.yaml`: `a6badc8b4bfda75e00ddd514f6985cb2765ebbcdf308b0d8e8628fe9741ae41e`
5. **T9 设置项与开关的隔离验证（2026-12-22，t1）**：在 `.tmp/probe/t1-settings/` 为每个补丁建独立用户目录夹具，经宿主 rootfs `rime_deployer --build` 部署（含 19 组模糊音全开、多一码、筛选、翻页、emoji/颜文字全部组合的用例均 `2 success, 0 failure`），用 `rime_probe` 注入 `KP_*` keysym 验证：模糊音 n=>l、多一码、7 键分隔/筛选、方向键光标/翻页、emoji 开/关、颜文字开、emoji+颜文字共存；共享 `/run/host/rootfs/usr/share/rime-data/default.yaml` SHA-256 恒为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382` 且 mtime 未变。完整用例与输出见 `docs/rime-audit.md` §7.4；临时夹具不属交付物。

## 8. 已知限制与未验证项

- fcitx5 守护进程/图形输入法实际选词未在本轮启动验证（仅 Rime 部署核心与 keysym 探针）；审计时 fcitx4 无宿主二进制、仅路径设计，后续已在 UOS 20 最终复验中完成 fcitx4 构建、全量 CTest 与真实只读检查（真实桌面输入仍未实机验收）。后续一键工具/控制中心/集成任务需在真实会话中验证框架加载、`reload`、Wayland/X11 下 `KP_*` 与 onboard 布局是否发送正确 keysym。
- `/usr/share/opencc/t2s.json` 是发行版路径假设；非 Deepin/Debian 或 OpenCC 数据装在别处时须调整用户补丁，且当前负载不会自动探测路径。
- 上游词典数据问题 `word.dict.yaml` 的 `name: abc` 重名、512 条重复词条、11 条 emoji 编码失败未在上游数据层修改；不影响部署成功，但个别外文/emoji 词条覆盖行为以 librime 实际加载结果为准。
- 沙箱验证使用了临时 `.tmp/probe/` 探针和 `.tmp/probe/rimehost` 库路径；这些不是交付物，真实宿主应直接使用系统 `rime_deployer`/fcitx5-rime。
- 本方案需要系统安装 `librime-plugin-lua`、`librime1` 及共享 `essay.txt`/`stroke` 数据；安装工具的环境检查需在后续任务中覆盖这些依赖。
- T9 设置的写入与回读（整表替换 `speller/algebra`/`key_binder/bindings`、Lua 开关、保留用户其他键）目前只经隔离部署 + keysym 探针验证，真实 fcitx5 会话与新版控制中心 UI 的端到端验证待 t4/集成任务完成；协议以 `docs/rime-audit.md` §5.7 为准。
- 上游模糊音控件“hua => fa”实际写入 `derive/^f([ao])/hu$1/`（fa => hua），`scheme/` 保持上游规则不变；控制中心应按 §5.7.3 如实展示/说明，不新增其他反向规则。
