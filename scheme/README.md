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
| `manifest.json` | 方案清单：`name=xiaobai_simp`、`version=2025.11.24-linux1`、`schema=xiaobai_simp`、20 个 `files`（不含清单自身与 README） |
| `xiaobai_simp.schema.yaml` | 主方案；与上游 `output/data/xiaobai_simp.schema.yaml` 字节一致 |
| `xiaobai_simp.dict.yaml` | 主词典配置（从上游发布安装包重建，见 §2） |
| `xiaobai_simp.custom.yaml` | 用户级补丁：指定 `simplifier/opencc_config: /usr/share/opencc/t2s.json` |
| `default.custom.yaml` | 用户级启用补丁参考：`schema_list/+` 追加 `xiaobai_simp` |
| `dicts/`（13 个） | `xiaobai_simp.dict.yaml` 的全部启用导入词典，均与上游 `output/data/dicts/` 字节一致 |
| `lua/t9_code_comment.lua` | 候选编码显示过滤器；修复了用户目录路径（见 §3） |
| `lua/xiaobai_emoji.lua` | 颜文字/emoji 翻译器；与上游字节一致 |
| `lua/xiaobai_learning.lua` | 学习记忆翻译器；与上游字节一致，使用 `rime_api.get_user_data_dir()` |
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
- 完整性：`xiaobai_simp.schema.yaml`、`xiaobai_emoji.lua`、`xiaobai_learning.lua` 与全部 13 个 `dicts/*.dict.yaml` 和上游逐字节一致；只有 `t9_code_comment.lua` 与新增的两个用户补丁/Linux 说明文件有改动。

## 3. Linux 兼容修复与设计

1. **`APPDATA` 硬编码（`lua/t9_code_comment.lua`）**
   - 上游：`os.getenv("APPDATA") .. "\\Rime\\bmzs.txt"`，仅 Windows，且依赖 Lua 环境变量。
   - Linux：优先 `rime_api.get_user_data_dir() .. "/bmzs.txt"`；仅在缺少 `rime_api` 时回退 `APPDATA` 兼容路径。`bmzs.txt` 内容仍为 `1` 显示数字编码、`0`/不存在显示拼音注释；文件位于当前用户 Rime 目录，不写共享目录。已验证 `64` 在 `bmzs.txt=1` 时注释显示 `[64]`，`=0` 或文件缺失时显示 `[ni]/[mi]` 且无错误。
2. **OpenCC 配置路径（`xiaobai_simp.custom.yaml`）**
   - 上游 schema 的 `simplifier/opencc_config` 指向随 Weasel 分发的相对/Windows 数据；Linux 改用用户目录补丁指向系统 `/usr/share/opencc/t2s.json`（Deepin 25 由 `libopencc-data` 提供），不修改 `/usr/share/rime-data/default.yaml` 或共享 schema。
   - 若目标发行版路径不同，只需改用户目录的 `xiaobai_simp.custom.yaml`，或重装时提供自己的补丁。
   - 沙箱内 `/usr/share/opencc` 不存在，验证时在临时用户目录把该路径映射为宿主 rootfs 等价文件 `/run/host/rootfs/usr/share/opencc/t2s.json`；负载中仍保留标准 `/usr/share/opencc/t2s.json`。
3. **启用方案（`default.custom.yaml`）**
   - 安装器通过公共核心库 `RimeCustomPatch::enableSchema()` 在用户目录 `default.custom.yaml` 写 `schema_list/+`（追加 `xiaobai_simp`），保留用户已有 `schema_list`；不覆盖系统 `/usr/share/rime-data/default.yaml`。安装器读取本目录的 `default.custom.yaml` 时会**跳过复制**并按当前用户目录合并，避免覆盖用户已有配置（与 `tst_install_service.cpp` 的 `writePayload` 约定一致）。
   - 手工直接复制本目录做临时验证时，`default.custom.yaml` 的 `schema_list/+` 会在共享默认方案列表（luna_pinyin 等）后追加 `xiaobai_simp`，实测部署出 9 个方案、0 失败。
4. **Lua 依赖**
   - `t9_code_comment.lua`、`xiaobai_emoji.lua`、`xiaobai_learning.lua` 均需系统 `librime-plugin-lua`；上游 schema 的 3 个 Lua 组件和 `lua_filter@*t9_code_comment` 保持启用。普通 librime 会报无法创建 Lua 组件，这不是负载缺文件。
   - `xiaobai_learning.lua` 使用 `rime_api.get_user_data_dir()` 写 `xiaobai_learned.tsv`，适配 fcitx4/fcitx5 两种用户目录，不依赖 Windows 路径。
5. **输入与按键语义（不修改按键事件）**
   - 上游 `schema` 的 `key_binder` 用 `KP_*` 键位触发 T9 组合，数字键 `1`–`9` 的 `send_sequence "{N}{Return}"` 在无候选菜单时发送数字与回车（用于实体小键盘/数字键行为）。在 Linux 上需由 Rime schema / fcitx5-rime 或 onboard 布局提供 `KP_*` keysym；本项目不监听、不合成、不重写系统键盘事件，不通过 root 做按键映射。隔离测试直接向 Rime 发送 `KP_*` keysym（`@0xffb6,0xffb4` 等），验证 `64` 组合候选与选词。
   - `KP_Enter` 保留为提交原始编码（实测提交 `64`）；ASCII `0x36,0x34` 也提交 `64`；数字解码/中文选词通过 `KP_*` 组合完成。这是上游 schema 行为，本负载未改动 schema 键盘绑定。
6. **平台排除项**
   - 不包含 `weasel.yaml`、Weasel 预览图、`*.bat`、`install.nsi`、Windows 的 `numkeyboard.txt`/`t9keyboard*.txt` 运行脚本；`rime-install-config.bat` 的部署职责由 `linux/` 的安装器与核心库替代。
   - `word.dict.yaml` 内部 `name: abc` 与 `abc.dict.yaml` 同名，且部分扩展词典存在重复词条；这是上游数据现状，部署日志有 512 条 `duplicate word definition` 警告但无失败，未擅自改名词典。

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

环境证据：宿主 rootfs 的 `rime_deployer` / `librime` 1.17.0、`librime-plugin-lua` 1.17.0、`fcitx5-rime` 5.1.10 与共享 `/usr/share/rime-data/default.yaml` 存在；本沙箱无 Xvfb/Weston，为不干扰宿主显示 `:0`，未启动真实 fcitx5 会话/图形界面，本轮验证为 Rime 核心部署与 keysym 探针，完整 GUI/安装器与 fcitx5 交互留待后续集成验收。fcitx4 仅路径设计，未运行。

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
   - `scheme/manifest.json` 的 20 个 `files` 与目录内负载文件完全一致；所有负载文本为 UTF-8、LF，无符号链接、无 ELF/二进制可执行文件，无绝对用户目录硬编码（仅 `/usr/share/opencc/t2s.json` 为系统数据路径）。
   - 关键哈希（SHA-256）：
     - `xiaobai_simp.schema.yaml`: `b39af0db5500acf9b05d61827fc2efc9867653b7d5f55c1a204cee8a84f0e767`
     - `xiaobai_simp.dict.yaml`: `c6aa75d8f8cbec2fa7f0595409590aa66763a670f04ec0eb67e00651bf849bc2`
     - `xiaobai_simp.custom.yaml`: `c6b8596ba7115e0956f4c9a1fa88ed530ebedb0e5deb3e77419b944db6096170`
     - `default.custom.yaml`: `65a3dc05190a405a6f2b5147fa4eb0d21d49b60692d2cab84b3a49445a7ef573`
     - `lua/t9_code_comment.lua`: `2c0c2a376cea1c39709eb862e8b6356dd69d0dd00f82430201bb40b9cd14a347`
     - `lua/xiaobai_emoji.lua`: `5cecfbd38aa608fbbbe9a25344d8f990f263fdbf0447ab83937129d2041fbf38`
     - `lua/xiaobai_learning.lua`: `f1a7a0ec276587d3e82f91763a84b0b01f2e95cddd61ed2439b559550e6c3c3e`

## 8. 已知限制与未验证项

- fcitx5 守护进程/图形输入法实际选词与 fcitx4-rime 未在本轮启动验证（仅 Rime 部署核心与 keysym 探针；fcitx4 无宿主二进制，仅路径设计）。后续一键工具/控制中心/集成任务需在真实会话中验证框架加载、`reload`、Wayland/X11 下 `KP_*` 与 onboard 布局是否发送正确 keysym。
- `/usr/share/opencc/t2s.json` 是发行版路径假设；非 Deepin/Debian 或 OpenCC 数据装在别处时须调整用户补丁，且当前负载不会自动探测路径。
- 上游词典数据问题 `word.dict.yaml` 的 `name: abc` 重名、512 条重复词条、11 条 emoji 编码失败未在上游数据层修改；不影响部署成功，但个别外文/emoji 词条覆盖行为以 librime 实际加载结果为准。
- 沙箱验证使用了临时 `.tmp/probe/` 探针和 `.tmp/probe/rimehost` 库路径；这些不是交付物，真实宿主应直接使用系统 `rime_deployer`/fcitx5-rime。
- 本方案需要系统安装 `librime-plugin-lua`、`librime1` 及共享 `essay.txt`/`stroke` 数据；安装工具的环境检查需在后续任务中覆盖这些依赖。
