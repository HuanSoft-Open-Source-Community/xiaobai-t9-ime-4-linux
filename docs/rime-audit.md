# 小白 T9 Rime 方案依赖、Linux 兼容与双框架路径审计

本文审计上游 `xiaobai_simp` Rime 方案在 Linux（Deepin 25、fcitx5-rime、librime 1.17.0）上的可运行性，给出缺失词典的重建决策、逐项兼容修复清单、验证方法、双框架路径结论与审计时仍未验证的阻塞项。结论来自只读源码/安装包审计与 `.tmp/` 隔离实测；未修改上游副本，未修改宿主系统，未触碰 `/usr/share/rime-data/default.yaml`。

> 版本说明：本文记录**审计时**（Deepin 25 宿主）的状态，文中 fcitx4 的“未安装/未验证/未运行验证”等结论均指审计当时。后续 UOS 20 复验已在独立工作树 `.tmp/uos-v20`（`master-uos-v20`，未提交）完成：t17 收尾（2026-12-24）干净构建 127/127 步、CTest 28/28、7056 checks，真桌面核验控制中心五页、安装器四页与单条 DTK 标题栏，`t9-onboard` 加载并拖动 32 键布局，随包 Rime Lua 运行库探针通过，真实只读 `--check` 选中 fcitx4、`selectionValid=true`；alpha1-2（2026-12-25）进一步完成真机 Rime 部署事务全链路验证（T0：缺失态 `--check` 报 4 缺失 schema + 3 缺失包、官方源 apt 仅新增 `librime-data-bopomofo/cangjie5/terra-pinyin`、`rime_deployer --build` exit 0，见 `docs/verification.md` §15；t17 记录见 §13.3、历史 §7、§12）；alpha1-3（2026-12-26）在 UOS 20 原机 172.16.83.128 进一步完成 fcitx4 运行状态判定修复与真实 DDE 拉起/重载/status0 夹具复核（28/28、7215 checks，见 `docs/verification.md` §16）；真实桌面键入/切换与真实 Onboard 弹窗仍未实机验收。 本轮审计修复最终复验（2026-12-28）主树最终字节构建 28/28 CTest / 7220 checks、UOS 20 原机 28/28 / 7329 checks（见 `docs/verification.md` §17；包版本仍冻结为 alpha1-3）。上游 `scheme/xiaobai_simp.schema.yaml` 保持 10 条 `send_sequence: "{N}{Return}"` 不改；librime 1.4.0/未知版本由共享判据 `rimeSupportsSendSequence` 驱动两处适配：安装器写入用户目录 `xiaobai_simp.schema.yaml` 时仅将 `key_binder/bindings` 内 10 条替换为 `{accept: N, send: N, when: always}`，SettingsStore 生成的受管 `xiaobai_simp.custom.yaml` 同样用 10 条 `send:N`、0 条 `send_sequence`（≥1.5 保持上游绑定）。UOS 20 librime 1.4.0 真实产品链路零 invalid key binding、数字键 handled=1，但不自动附带 Return（按裁决的已确认降级限制，建议使用小键盘数字键或 Onboard 九宫格输入 T9 编码）；已有用户 schema 模板随安装器按版本覆写适配，已有用户 custom.yaml 在应用设置时按版本重写受管绑定并保留其它 patch 键。

> 临时路径说明：本文审计期间的临时目录（`.tmp/probe`、`.tmp/wiki`、`.tmp/release`、`.tmp/upstreams` 等）已在审计结束后清理；下文出现的此类路径为**历史审计记录位置**，仅作复核线索，不表示当前存在；当前证据见 `docs/verification.md` §16 与 `.tmp/fcitx4-fix/`（历史 alpha1-2 证据见 §15 与 `.tmp/t0-uos-rime/`，alpha1-1 证据见 §14 与 `.tmp/package-alpha1/`）。

## 1. 审计范围、依据与环境

### 1.1 输入材料

- 上游只读副本：历史临时路径 `.tmp/upstreams/xiaobai-t9`（`xiaobait9-2025.11.24` 源码包；审计结束后已清理，仅保留 `.tmp/upstream-xiaobai-t9-LICENSE.txt`、`.tmp/upstream-xiaobai-t9-README.md` 供核对）。方案资产位于 `output/data/`。
- 上游 release 安装包：`.tmp/release/xiaobait9-2025.11.24-installer.exe`（NSISBI，约 21.7 MB）。
  - `.tmp/probe/installer/` 是从安装包解出的负载（131 个文件）；提取过程与探针位于 `.tmp/probe/nsisext`、`.tmp/probe/installer-manifest.json`。
- Rime 官方 wiki 副本：`.tmp/wiki/`（用户文件夹、方案、部署与词典说明）。
- 宿主实测只在 `.tmp/probe/t1-rime/` 的隔离用户目录与 `.tmp/probe/rimehost/` 的私有 librime 副本中进行；`/run/host/rootfs` 仅作为只读运行库与共享数据来源。

### 1.2 宿主环境（Deepin 25，rootfs 内实测）

| 组件 | 版本/状态 | 本方案用途 |
| --- | --- | --- |
| Deepin | 25 | 唯一已实测发行版 |
| `librime1` / `librime-bin` | `1.17.0+dfsg1-1deepin2` | 引擎、`rime_deployer`、`rime_patch` 等 |
| `librime-plugin-lua` | `1.17.0+dfsg1~git20260502-1deepin2` | `lua_translator` / `lua_filter` 插件 |
| `librime-plugin-charcode` / `librime-plugin-octagram` | `1.17.0+dfsg1~git20240319-1deepin2` / `1.17.0+dfsg1~git20241118-1deepin2` | 宿主已有插件；本方案不直接引用 |
| `fcitx5` | `5.1.12-2deepin14` | 输入法框架 |
| `fcitx5-rime` | `5.1.10-2deepin1` | Rime 前端；提供 `fcitx5.yaml`、D-Bus 与部署入口 |
| `rime-prelude` | `0.0~git20211023.4001edf-1` | `/usr/share/rime-data/default.yaml`、`key_bindings.yaml` 等预设 |
| `rime-essay` | `0.0~git20210805.8882482-2` | `/usr/share/rime-data/essay.txt` 预设词频 |
| `rime-data-luna-pinyin` | `0.0~git20210805.6e67742-3` | 宿主共享方案；本方案自带 `dicts/luna_pinyin.dict.yaml` |
| `rime-data-stroke` | `0.0~git20191221.ea8576d-3` | 方案 `dependencies: stroke` 的部署依赖 |
| `libopencc1.1` / `libopencc-data` | `1.1.9+ds1-1deepin1` | `simplifier` 所需的 `/usr/share/opencc/t2s.json` 与 `.ocd2` 数据 |
| fcitx4 / fcitx4-rime | 审计时宿主未安装 | 审计时仅路径与设计适配，见第 6 节；后续 UOS 20 最终复验已完成，见第 8 节与 `docs/verification.md` §7、§12 |

宿主共享数据目录为 `/usr/share/rime-data`；`default.yaml` 属于 `rime-prelude`，项目不得修改该文件。

### 1.3 已确认约束

- 方案负载独立交付，目标目录为 `scheme/`（不打包、不编译、不分发 librime / fcitx5-rime / Rime 引擎或插件；后来为 UOS 20 fcitx4 栈随包预编译的 Rime Lua 运行库见 `docs/packaging.md`，仅部署到当前用户目录，不替换系统 Rime 引擎）。
- 只通过用户目录的 `default.custom.yaml`、`xiaobai_simp.custom.yaml` 打补丁；不写 `/usr/share/rime-data`，不写宿主系统配置。
- 不拦截、不模拟、不合成系统键盘事件；物理小键盘映射只由 Rime `key_binder` 声明式配置承担，屏幕键盘由 onboard 用户布局承担。
- 审计时只验证 Deepin 25 / fcitx5；fcitx4 当时只做路径与接口适配设计（后续 UOS 20 最终复验已完成，见第 8 节与 `docs/verification.md` §7、§12）。

## 2. 结论摘要

1. 上游 release 源码包缺少 `xiaobai_simp.dict.yaml` 的根因是上游 `.gitignore` 第 29 行忽略 `/output/data/*.yaml`（同处还忽略 `/output/data/opencc/` 与 `/output/data/essay.txt`），构建产物没有随源码包提交。
2. 缺失主词典从 release 安装包的 `data/xiaobai.dict.yaml` 重建：仅需改文件名为 `xiaobai_simp.dict.yaml`、`name: xiaobai` 改为 `name: xiaobai_simp`、`vocabulary: essay-zh-hans` 改为 `vocabulary: essay`；13 个 `dicts/*` 引用在上游源码包中齐全。已用宿主 librime 1.17.0 完整部署验证。
3. 核心兼容修复有三项：
   - `t9_code_comment.lua` 的 `%APPDATA%\Rime\bmzs.txt` 路径改用 `rime_api.get_user_data_dir() .. '/bmzs.txt'`；已用 `bmzs.txt` 内容 `1`/`0`/缺失三种情况验证。
   - `simplifier` 的 OpenCC 配置通过 `xiaobai_simp.custom.yaml` 指向系统 `/usr/share/opencc/t2s.json`；不复制安装包里的旧 `.ocd` 数据（旧数据在 librime 1.17.0/libopencc 1.1.9 下实测导致段错误）。
   - 方案依赖 `librime-plugin-lua` 与宿主 `rime-data-stroke`；环境检查必须显式检查插件目录、`stroke` 方案与 OpenCC 文件是否存在。
4. NumPad T9 语义成立：`KP_1`–`KP_9`/`KP_0` 等按键通过 `key_binder` 映射后正常组词、翻页、确认；普通大键盘数字因方案第 302–311 行的 `send_sequence "{N}{Return}"` 会直接上屏原始数字，这是上游设计，不是 Linux 缺陷。onboard 布局必须发送 `KP_*` keysym，不能发送普通数字或依赖外层改键。
5. 方案在隔离用户目录对真实 `/usr/share/rime-data` 部署成功（2 个 schema 成功、0 失败）；部署前后共享 `default.yaml` 的 SHA-256 与 mtime 不变；`default.custom.yaml` 与 `xiaobai_simp.custom.yaml` 的补丁均反映在 `build/` 产物中。
6. 阻塞项不在方案本身：审计时 fcitx4 未在本宿主运行验证（后续 UOS 20 最终复验已在独立工作树完成 `T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` 构建 127/127 步、CTest 28/28、7056 checks、真桌面标题栏/页面核验、`t9-onboard` 布局加载拖动与随包 Rime Lua 运行库探针，并完成真实只读 `--check`：选中 fcitx4、`selectionValid=true`、仅缺失 `librime-data-stroke`，见 `docs/verification.md` §13.3、历史 §7、§12）；真实 fcitx5 守护进程/图形界面下的完整按键与候选窗验证在审计时尚未执行，留给后续集成任务。
7. 上游 `t9configui` 的全部用户可见设置已逐项映射为 Linux 用户目录 custom patch（全文见 §5.7 与 `docs/tool-mapping.md` §5.2）：模糊音 19 组、多一码、7 键分隔/筛选、方向键光标/翻页通过“整表替换 `speller/algebra` / `key_binder/bindings` + `speller/delimiter`”实现；emoji 与颜文字分别由 `xiaobai/emoji`（默认开）与 `xiaobai/kaomoji`（默认关）开关控制；全部已用隔离部署 + keysym 探针验证。外观类（输入码提示、候选大小/方向）与联想提示在 Linux 无对应补丁目标，不写无效键，只做界面说明。

## 3. 方案资产与依赖清单

### 3.1 `output/data/` 资产

| 路径 | 内容 | Linux 运行时结论 |
| --- | --- | --- |
| `xiaobai_simp.schema.yaml` | 方案主配置，`schema_id: xiaobai_simp`（第 5 行），`dependencies: [stroke]`（第 13–14 行） | 必带；Linux 只在 `engine.translators` 增挂 `lua_translator@*xiaobai_kaomoji` 及注释（其余与上游一致；交付文件 SHA-256 `75a441f5…30f536a4`，上游原文件 `b39af0db…f0e767`） |
| `lua/xiaobai_emoji.lua` | `7` 前缀表情候选生成器（147 行，纯 Lua，无 OS/路径 API） | 必带；依赖 Lua 插件；Linux 增加 `xiaobai/emoji` 开关 guard（默认开启，`c98efe16…2325ca46`） |
| `lua/xiaobai_learning.lua` | 选词记忆与短语组合（203 行）；用户目录读写在 `rime_api.get_user_data_dir()` 下（第 29 行 `xiaobai_learned.tsv`） | 必带；依赖 Lua 插件 |
| `lua/xiaobai_kaomoji.lua` | **Linux 新增**：读取用户目录 `dicts/ywz.dict.yaml`，把 `7+分类拼音` 码生成 `[分类]` 颜文字候选（`429ed89c…d793fd`） | 必带；依赖 Lua 插件；由 `xiaobai/kaomoji` 开关控制（默认关） |
| `lua/t9_code_comment.lua` | 候选编码显示（51 行）；第 18–21 行读取 `%APPDATA%\Rime\bmzs.txt` | 必带；**需路径兼容修复** |
| `lua/t9_preedit.lua` | 旧 Lua 拼音注释过滤器（59 行）；schema 第 55 行引用已注释 | 首版不启用；不随运行负载部署 |
| `dicts/*.dict.yaml` | 27 个词典 YAML 加 1 个 `chengyu.txt`，共约 107 MB | 仅 13 个被主词典 `import_tables` 引用，约 31 MB，随负载部署；**另携带 `dicts/ywz.dict.yaml`**（644 行/16,828 字节、约 628 条可解析的 `7+拼音` 颜文字、8 分类；不并入 `import_tables`，只由 `xiaobai_kaomoji.lua` 按需读取）；其余 13 个未引用词库不部署 |
| `weasel.yaml` | Weasel 前端配置：`app_options: cmd.exe/conhost.exe`、微软雅黑、配色等（第 1 行起） | **Linux 不使用**；不复制到 Rime 用户目录 |
| `numkeyboard.txt` / `t9keyboard*.txt` | Windows 配套键盘程序数据 | Linux 不使用；由 onboard 用户布局替代 |
| `preview/` | 截图等静态素材 | 非运行时依赖 |
| `xiaobai_simp.dict.yaml` | **源码包缺失** | 从 release 安装包重建，见第 4 节 |
| `opencc/` | 源码包缺失（被 `.gitignore` 第 28 行忽略）；安装包含旧 `.ocd` 格式 | 不复制旧数据；使用系统 OpenCC 数据，见 5.2 节 |

### 3.2 引擎、翻译器与过滤器依赖

- `engine.processors`（schema 第 29–37 行）：`ascii_composer`、`recognizer`、`key_binder`、`speller`、`punctuator`、`selector`、`navigator`、`express_editor`，全部是 librime 内置组件。
- `engine.translators`（第 44–50 行）：
  - `lua_translator@*xiaobai_emoji`、`lua_translator@*xiaobai_learning`：必须加载 `librime-plugin-lua`，并从用户目录 `lua/` 加载同名 `.lua` 文件。
  - `lua_translator@*xiaobai_kaomoji`（Linux 新增，schema 第 50 行）：同样依赖 Lua 插件并从用户目录 `lua/` 加载；受 `xiaobai/kaomoji` 开关控制（默认关），关闭时不产生任何候选。
  - `punct_translator`、`table_translator@custom_phrase`、`script_translator`：内置；`custom_phrase` 使用用户词典 `custom_phrase`（可选，缺省不影响启动）。
  - `script_translator` 使用 `dictionary: xiaobai_simp`、`prism: xiaobai_simp`（schema 第 240–241 行）。
- `engine.filters`（第 51–57 行）：
  - `simplifier`：使用 `option_name: zh_simp`（switch 默认 `reset: 1`），需要一个可访问的 OpenCC `t2s.json` 配置。
  - `uniquifier`：内置。
  - `lua_filter@*t9_code_comment`：依赖 Lua 插件与修复后的 `bmzs.txt` 路径。
  - `t9_preedit` 与 `single_char_first_filter` 等均为注释，不生效。
- `key_binder`（第 274–323 行）默认 `import_preset: default`，依赖共享 `/usr/share/rime-data/key_bindings.yaml` 与 `default.yaml`。`punctuator` 同样 `import_preset: default`，依赖共享 `punctuation.yaml`。
- 方案 `dependencies: stroke` 依赖共享 `stroke` 方案（宿主由 `rime-data-stroke` 提供）。

### 3.3 共享数据/外部文件依赖

| 依赖 | 路径 | 缺失后果 | 处理 |
| --- | --- | --- | --- |
| Rime 共享默认配置 | `/usr/share/rime-data/{default,key_bindings,punctuation}.yaml` | `import_preset: default` 无预设；`default.custom.yaml` 无补丁目标 | 由系统包提供；环境检查只读探测 |
| `stroke` 方案 | `/usr/share/rime-data/stroke.{schema,dict}.yaml` 及 `build/stroke.*` | 部署依赖缺失，`stroke` 不更新；方案可能仍可编译但依赖缺失 | 要求 `rime-data-stroke`；不得写入共享目录 |
| 预设词频 | `/usr/share/rime-data/essay.txt`（`rime-essay`） | 词频加载失败，候选排序退化 | 主词典 `vocabulary: essay`；见 5.4 节 |
| OpenCC 配置与数据 | `/usr/share/opencc/t2s.json`、`/usr/share/opencc/*.ocd2`（`libopencc-data`） | `simplifier` 报 `opencc config not found` 或无法转换；普通输入仍可工作但简繁转换失效 | 通过 `xiaobai_simp.custom.yaml` 指向系统绝对路径；见 5.2 节 |
| Lua 插件 | `/usr/lib/x86_64-linux-gnu/rime-plugins/librime-lua.so`（`librime-plugin-lua`） | `lua_translator` / `lua_filter` 无法创建；表情与选词记忆失效 | 环境检查必须命中等价路径并做加载验证 |
| 引擎程序 | `rime_deployer`、`lib/librime.so.1.17.0` | 无法部署/运行 | 用系统已安装版本；不随项目分发 |

## 4. 缺失主词典 `xiaobai_simp.dict.yaml` 重建决策

### 4.1 来源与证据

- 重建源：release 安装包负载 `.tmp/probe/installer/data/xiaobai.dict.yaml`（从 `.tmp/release/xiaobait9-2025.11.24-installer.exe` 解出；解出文件 SHA-256 `512ac5a68e2e968880826d674344a04f0d7a38ea48455808a22f0b39ef6e8073`）。
- 该文件只有 1.5 KB，是纯 `import_tables` 聚合头，不含词条；词条全部来自源码包已有的 13 个 `dicts/*.dict.yaml`。
- 根因证据：历史临时副本 `.tmp/upstreams/xiaobai-t9/.gitignore`（已清理）第 27–29 行分别忽略 `/output/data/essay.txt`、`/output/data/opencc/`、`/output/data/*.yaml`，所以源码包没有提交 `xiaobai.dict.yaml`、`default.custom.yaml`、`opencc/` 等生成物；release 安装包内保留了构建时生成的数据文件。
- 13 个被引用文件在源码包中全部存在且路径前缀为 `dicts/`：
  `luna_pinyin`、`sys`、`d_av`、`d_pokemon`、`d_wow`、`punctuation`、`abc`、`word`、`sogou_chengyusuyu`、`sogou_yaoming`、`sogou_shici`、`sogou_wow`、`sogou_one_piece`。

### 4.2 重建内容（可直接落为 `scheme/xiaobai_simp.dict.yaml`）

在安装包原文件基础上只做三处最小修改：

1. 文件重命名为 `xiaobai_simp.dict.yaml`；
2. `name: xiaobai` 改为 `name: xiaobai_simp`（与 schema 的 `dictionary`/`prism` 代号一致）；
3. `vocabulary: essay-zh-hans` 改为 `vocabulary: essay`（使用宿主 `rime-essay` 的共享 `essay.txt`；原值在宿主会产生 `E text_db.cc: Error opening db 'essay-zh-hans' read-only`）。

等价的最小头部如下（注释与原文件版本保持一致）：

```yaml
---
name: xiaobai_simp
version: "2023.6.14"
sort: by_weight
vocabulary: essay

import_tables:
  - dicts/luna_pinyin
  - dicts/sys
  - dicts/d_av
  - dicts/d_pokemon
  - dicts/d_wow
  - dicts/punctuation
  - dicts/abc
  - dicts/word
  - dicts/sogou_chengyusuyu
  - dicts/sogou_yaoming
  - dicts/sogou_shici
  - dicts/sogou_wow
  - dicts/sogou_one_piece
...
```

### 4.3 重建后的部署验证

- 主词典所需为上述 13 个 `dicts/*.dict.yaml`；部署日志确认主词典读取 14 个文件（主头文件 + 13 个导入文件）。另需把 `dicts/ywz.dict.yaml` 一并复制到用户目录 `dicts/` 供 `xiaobai_kaomoji.lua` 读取（不参与主词典构建，见 C13）。
- 生成产物：`build/xiaobai_simp.table.bin`、`build/xiaobai_simp.prism.bin`、`build/xiaobai_simp.reverse.bin`、`build/xiaobai_simp.schema.yaml`。
- 日志出现 `loading preset vocabulary: essay` 与 `reading tsv file: .../essay.txt`，不再出现 `Error opening db 'essay-zh-hans'`；最终部署结果 `finished updating schemas: 2 success, 0 failure`。

### 4.4 不应臆造或误用的字典

- 源码包中另外 14 个未被 `import_tables` 引用的词典（`cn&en`、`cuoyin`、`d`、`diming`、`duoyin`、`en`、`jichu`、`lianxiang`、`pinyin_simp_8105`、`shici`、`wuzhong`、`wxzi`、`ywz`、`zi`）与 `chengyu.txt` 中，**仅 `ywz` 以独立数据文件 `dicts/ywz.dict.yaml` 随负载分发**（供 `xiaobai_kaomoji.lua` 读取，不并入 `import_tables`，见 C13）；其余 13 个与 `chengyu.txt` 不属于首版运行负载，不凭文件名推定为有效词库。
- `dicts/word.dict.yaml` 头部 `name: abc` 与 `dicts/abc.dict.yaml` 同名（上游原样）。部署日志产生 512 条 `duplicate word definition`（多为两者重叠的英文词）但不失败；首版保留上游文件，不擅自修改词条或删除导入，除非后续有词频回归测试证明必须处理。
- 部署仍会有 42 条 `Encode failure` 日志（如 `3D龙`、`多边兽Ⅱ`、`卡璞・鸣鸣` 等旧词条在 UTF-8 新编码下无法编码）；不影响方案构建与输入，不阻断部署，但部署 GUI 的失败判定不能把 `E` 日志一律视为致命错误。

## 5. Linux 不兼容点与修复清单

| 编号 | 位置/证据 | 问题 | 首版决策/修复 | 验证状态 |
| --- | --- | --- | --- | --- |
| C1 | `output/data/` 无主词典；`.gitignore:27-29` | 源码包缺少由构建生成的 YAML/opencc/essay | 按第 4 节从安装包重建 `xiaobai_simp.dict.yaml`，并携带被引用的 13 个词典 + `dicts/ywz.dict.yaml`（kaomoji 数据） | 已部署验证 |
| C2 | `lua/t9_code_comment.lua:18-21` | 写死 `%APPDATA%\Rime\bmzs.txt`；Linux 无 `APPDATA`，功能永远关闭（无崩溃） | 改用 `rime_api.get_user_data_dir() .. '/bmzs.txt'`，保留 Windows `APPDATA` 回退；见 5.1 | 已用 `bmzs.txt` `1`/`0`/缺失验证 |
| C3 | schema `simplifier` 无 `opencc_config`；`/usr/share/rime-data/opencc` 不存在；安装包旧 `opencc/*.ocd` | `simplifier` 报 `opencc config not found: t2s.json`；把安装包旧 opencc 放进用户目录会在 librime 1.17.0/libopencc 1.1.9 下段错误 | 不携带/不复制旧 opencc；在 `xiaobai_simp.custom.yaml` 配置 `simplifier/opencc_config: /usr/share/opencc/t2s.json`；部署前检查文件存在 | 已用同源 `.ocd2` 数据的 `t2s.json` 绝对路径验证，无 OpenCC 错误 |
| C4 | schema 第 45、47、54 行 | 三个 Lua 组件依赖 `librime-plugin-lua`；宿主缺失时组件无法创建 | 环境检查要求 `rime-plugins/librime-lua.so` 可加载；不随项目分发插件 | 宿主包存在且已实测加载 |
| C5 | schema 第 13–14 行 | `dependencies: stroke` 依赖共享 `stroke` 方案 | 环境检查要求 `rime-data-stroke`；部署 `--build` 时验证 `stroke` 可加载 | 已实测部署 `stroke` 成功 |
| C6 | 主词典 `vocabulary: essay-zh-hans` | 宿主共享数据只有 `essay.txt`，日志报 `Error opening db 'essay-zh-hans' read-only` | 重建主词典时改为 `vocabulary: essay`；不伪造 `essay-zh-hans` 文件 | 已验证消除该错误并加载 `essay.txt` |
| C7 | schema 第 279–323 行 `key_binder.bindings` | 物理 NumPad 与普通数字语义不同；普通数字行 302–311 会 `{N}{Return}` 直出数字；onboard 若发送普通数字则无法 T9 组词 | 不自造全局改键、不模拟按键；onboard 布局必须产出 `KP_1`–`KP_9`/`KP_0` 等 keysym；物理小键盘须 NumLock 开启下由 Rime `KP_*` 绑定处理；不自动切换 NumLock | 已用原始 keysym 序列测试 NumPad 组词/表情/确认/直出语义 |
| C8 | `weasel.yaml`、`install.nsi`、`rime-install-config.bat`、`output/rime.lua` | Windows 前端样式（`cmd.exe`/`conhost.exe`、微软雅黑）、NSIS 安装脚本、Windows 批处理、日期时间 Lua 样例均非 Linux 运行依赖 | 不部署 `weasel.yaml`、`rime.lua`、`t9_preedit.lua`、旧安装包的 schema/配置；Linux 外观由 fcitx5 主题管理 | 静态核对 schema 无引用；未部署不相关文件 |
| C9 | `lua/t9_preedit.lua`、schema 第 55 行 | 旧预编辑 Lua 过滤器已注释，且源码包内有两份不同大小副本（`output/t9_preedit.lua`、`output/data/lua/t9_preedit.lua`） | 首版不启用、不部署，避免误挂接 | 静态核对 |
| C10 | 共享默认配置（`rime-prelude`） | 不能用修改 `/usr/share/rime-data/default.yaml` 的方式让方案出现在方案列表 | 写入用户目录 `default.custom.yaml`，用 `schema_list` 补丁启用 `xiaobai_simp`；不写共享目录 | 已验证 `build/default.yaml` 的 `schema_list` 为 `xiaobai_simp`，共享 `default.yaml` 哈希/mtime 未变 |
| C11 | 用户目录 `build/stroke.*` 与共享 `stroke` 旧 prism 格式 3 | librime 1.17.0 在部署时把 `stroke` prism 升级为格式 4 并写入**用户 build 目录** | 这是正常的用户缓存重建；不得回写共享 `/usr/share/rime-data/build` | 已实测只写用户 `build/` |
| C12 | `Form1.cs:2117-2161`（emoji 开关）；`scheme/xiaobai_simp.schema.yaml` translators | 上游 emoji 开关改的是 `xiaobai_simp.custom.yaml` 里的 `#simplifier@emoji_suggestion`，但 Linux 方案中不存在该组件（emoji 来自 `lua_translator@*xiaobai_emoji`，原本常开），上游开关在本方案上是空操作 | 在 `lua/xiaobai_emoji.lua` 增加 `xiaobai/emoji` 开关（未设置或非 `false` 视为开启，保持上游默认行为）；用户补丁写 `xiaobai/emoji: false` 关闭，不写 `simplifier@emoji_suggestion` | 已验证：默认 `71496414` 出 😠/😡/🤬；`xiaobai/emoji: false` 时 `71496414` 不出 emoji、`7426` 无 🔥 |
| C13 | `Form1.cs:2071-2115`（颜文字开关）；`xiaobai.dict.yaml` 的 `#- dicts/ywz` | 上游通过编辑主词典的 `import_tables` 启停 `ywz`。Linux 用户目录的 schema/dict 是部署产物、共享目录不可写，且不能为一次开关重建/改写主词典 | 不把 `ywz` 并入主词典；新增 `lua/xiaobai_kaomoji.lua` 读取随负载分发的 `dicts/ywz.dict.yaml`（纯数据），`xiaobai/kaomoji: true` 开启（默认关），码形 `7+分类拼音` 与上游一致；不写主词典、不需要重建词典 | 已验证：`kaomoji: true` 时 `71496414` 出 5 个 `[生气]` 颜文字；默认关时同输入只出 emoji/普通词 |
| C14 | `Form1.cs:118-136`、`1930-2056`、`2163-2224`（模糊音、7 键、多一码、方向键） | 上游直接改 `data/xiaobai_simp.schema.yaml` 文本删除/恢复注释；Linux 不能改共享数据或交付方案文件，且 Rime custom patch 对列表是整键替换、无原位/`@before` 插入（`RimeCustomPatch::validatePatchKey` 拒绝 `@`；`speller/algebra`、`key_binder/bindings` 顺序敏感） | 协议化整表替换：`speller/algebra`（68 条基础规则 + 定位插入的模糊音/多一码/筛选 `xform`）、`key_binder/bindings`（38 条，仅替换 `Left`/`Right` 的 `send`）、`speller/delimiter`；完整规则见 §5.7 | 已验证：`n_to_l`、19 组全开、多一码、分隔、筛选、光标/翻页两模式均可部署并生效（§7.4） |
| C15 | `Form1.cs:191-260`（输入码提示）、`1930-1945`（候选大小）、`978-1002`（候选方向）、`495-583`（联想提示） | 这些项分别写 Weasel 注册表/`weasel.yaml`、`build/weasel.yaml` 的 `font_point`、`weasel.custom.yaml` 的 `style/horizontal`，或在 `xiaobai_simp.custom.yaml` 注入 `predictor`/`predict_translator` 并依赖 `predict.db`；Linux 宿主没有 Weasel 配置与 predict 插件/数据 | 不写无效 Rime patch：输入码提示/候选大小/候选方向由 fcitx5-rime、classicui 管理，控制中心说明并引导 `fcitx5-configtool`；联想提示在无 predict 插件与 `predict.db` 时只显示不可用说明，不伪造 | 已核对宿主无 `predictor`/`predict_translator` 符号与 `predict.db`；控制中心首版已按此实现说明项 |

### 5.1 `t9_code_comment.lua` 路径修复（已验证）

- 上游逻辑：`flagPath = os.getenv("APPDATA") .. "\\Rime\\bmzs.txt"`；`APPDATA` 为空时 `digitsEnabled()` 直接返回 `false`，不报错。
- 修复建议（保留 Windows 回退，Linux 走 Rime 用户目录 API）：

```lua
local home = rime_api and rime_api.get_user_data_dir()
if not home or home == "" then
  local appdata = os.getenv("APPDATA")
  if not appdata then return false end
  home = appdata .. "\\Rime"
end
flagPath = home .. "/bmzs.txt"
```

- 该修复不放宽安全约束：文件只位于当前 Rime 用户目录；`bmzs.txt` 内容 `1` 时显示候选编码数字，`0` 或文件不存在时显示拼音。内容清空/缺失不阻塞输入。
- 实测：按 `KP_6`、`KP_4` 输入编码 `64` 时，`bmzs.txt=1` 候选注释为 `[64]`/`[64]`…，`bmzs.txt=0` 为 `[ni]`/`[ni]`…；修复后的 Lua 以 `lua_filter@*t9_code_comment` 正常加载。
- 后续控制中心若提供“编码显示”开关，写入 `<当前 Rime 用户目录>/bmzs.txt`，不得硬编码 fcitx5 目录。

### 5.2 OpenCC 与 `simplifier`（已验证）

- 源码包无 `opencc/`（上游 `.gitignore:28`）；安装包内 `opencc/` 是旧版 `.ocd` 数据，直接放进用户目录会导致 librime/libopencc 崩溃（已实测段错误）。
- 宿主 `/usr/share/opencc/`（`libopencc-data`）提供 `t2s.json` 及 `.ocd2` 数据；共享 `/usr/share/rime-data/` 下不存在 `opencc` 子目录。
- 决策：在 `xiaobai_simp.custom.yaml` 打补丁，不修改 schema 源文件，也不修改共享 `default.yaml`：

```yaml
patch:
  simplifier/opencc_config: /usr/share/opencc/t2s.json
```

- 沙箱验证使用 `/run/host/rootfs/usr/share/opencc/t2s.json`（对应真实系统中的 `/usr/share/opencc/t2s.json`）；部署日志确认 `auto-patch xiaobai_simp.schema` 与 `patching simplifier/opencc_config`，`build/xiaobai_simp.schema.yaml` 中 `simplifier.opencc_config` 为绝对路径，运行无 OpenCC 错误。
- 如果 `t2s.json` 缺失：不要伪造文件，部署前预检报告“缺少 libopencc-data/OpenCC 配置”，输入仍可运行但 `zh_simp` 转换不可用；不得回退到旧 `.ocd` 数据。

### 5.3 Lua 插件加载（已验证）

- Debian/Deepin 的 librime 1.17.0 内置 `plugins` 模块；插件目录由 `librime` 所在目录旁的 `rime-plugins/` 决定，实测插件目录为 `/usr/lib/x86_64-linux-gnu/rime-plugins/`，加载 `librime-lua.so` 后注册 `lua_translator`、`lua_filter`、`lua_segmentor`、`lua_processor`。
- 无插件时 `lua_translator@*...` 创建失败；部署/启动环境检查应验证 `lua` 插件加载成功（不能只检查 `librime.so` 存在）。
- 日志中的 `rime.lua info: rime.lua should be either in the rime user data directory or in the rime shared data directory` 在本方案不构成错误：`lua_translator@*name`/`lua_filter@*name` 会直接加载 `lua/<name>.lua`；首版不携带 `output/rime.lua`（其中仅示例 `date_translator`/`time_translator`，schema 未引用）。
- `xiaobai_learning.lua` 与 `xiaobai_emoji.lua` 依赖的接口（`rime_api.get_user_data_dir`、`Component.Translator`、`commit_notifier`）在宿主 librime-plugin-lua 1.17.0 下实测可用：提交 `64` 选“你”后生成 `<用户目录>/xiaobai_learned.tsv`，内容为 `64<TAB>你`；`7+248614` 产生 ☀️/☁️/☂️/⛄/☔ 等 `[天气]` 候选。

### 5.4 预设词频 `essay-zh-hans`（已验证）

- 上游主词典与多个导入词典写 `vocabulary: essay-zh-hans`；宿主共享数据只有 `/usr/share/rime-data/essay.txt`（`rime-essay`），因此出现 `E text_db.cc:132] Error opening db 'essay-zh-hans' read-only.`，但不阻断部署。
- 主词典改为 `vocabulary: essay` 后，部署日志显示加载共享 `essay.txt`，无 `Error opening db`；无需改动导入词典各自的 `vocabulary` 行（以主词典配置为准）。
- 不允许把任意来源的 `essay-zh-hans.txt` 臆造为方案资产。

### 5.5 按键绑定与按键语义（已验证）

- 方案第 279–311 行定义 NumPad 与普通数字两套行为：
  - `KP_1`–`KP_9` → `send: 1..9, when: always`，`KP_0` → `space, when: has_menu`；NumPad 符号键用于翻页/上下/退格/确认（第 314–323 行）。
  - 普通数字 `1`–`9` 在 `has_menu` 时先映射到 `KP_N`；同时第 302–311 行 `send_sequence: "{N}{Return}"` 在 `always` 直接上屏原始数字（第 311 行含 `0`）。
- 实测原始密钥序列（keysym）：
  - `KP_6, KP_4` → preedit `64`，候选 `你/呢/日/米/儿`；
  - `KP_6, KP_4, KP_4, KP_2, KP_6` → preedit `64'426`，候选 `迷惑/米国/迷魂/米果/你滚`；
  - `KP_6, KP_4, KP_0` → commit `你`；
  - `KP_6, KP_4, KP_Enter` → commit `64`（直接上屏数字，符合上游 README）；
  - `KP_7, KP_2, KP_4, KP_8, KP_6, KP_1, KP_4`（`7+248614`）→ 表情候选；
  - 普通数字 `6,4`（`0x36,0x34`）→ commit `64`（直出数字）。
- 结论：
  - 这是上游有意的双模设计，不应把普通数字直出误报为 Linux 缺陷；
  - 首版 onboard 九宫格布局的编码/功能键必须发送 NumPad keysym（`KP_1`–`KP_9`、`KP_0`、`KP_Decimal`、`KP_Enter`、`KP_Divide`、`KP_Multiply`、`KP_Subtract`、`KP_Add`），不能用普通数字替代九宫格编码键；工具栏下新增的候选行 `1`–`9` 是唯一例外，使用主键盘数字 `0x31`–`0x39`，专用于 `has_menu` 时选择候选、无候选时提交数字，不参与 T9 编码（见 [`docs/tool-mapping.md`](tool-mapping.md) §3.3）；
  - 物理小键盘在 NumLock 关闭时通常产生 `KP_End`/`KP_Down` 等导航 keysym，方案只绑定 `KP_1`–`KP_9` 等；项目不自动切换 NumLock，文档和 onboard 布局应明确提示；
  - 不通过 `xdotool`/XTest/evdev/uinput/全局钩子将普通数字转成 `KP_*`；这与用户确认的安全合规约束一致。
- 测试方法提醒：`RimeApi::simulate_key_sequence` 只按字符串模拟普通字符，不能区分 NumPad；验证 NumPad 必须使用 `process_key` 传 X11 keysym（见第 7 节）。

### 5.6 不兼容的 Windows 资产与命令

- `weasel.yaml` 顶部就是 Weasel 设置（`app_options` 的 `cmd.exe`/`conhost.exe`、`Microsoft YaHei` 字体与皮肤）；它由 Weasel 前端读取，fcitx5-rime 不读取。Linux 首版不复制，不尝试把 `style/color_scheme` 等键塞进 `default.custom.yaml`。
- `install.nsi`、`output/rime-install-config.bat`、`build.bat`、`*.bat`、`WeaselDeployer` 都是 Windows 构建/安装/部署路径，Linux 由公共核心库调用系统 `rime_deployer` 与 fcitx5 配置完成；不执行任何上游批处理。
- 上游 `output/rime.lua` 只定义示例日期时间翻译器，未被 `xiaobai_simp.schema.yaml` 引用；不部署可避免额外 Lua 全局副作用。
- 安装包里的 `default.custom.yaml` / `xiaobai_simp.custom.yaml` 带 Weasel `customization` 元数据和 `style/*`、`ascii_composer/switch_key`（`Shift_L: commit_code`）等 Windows 习惯；Linux 不照搬，使用第 6.3 节的最小补丁，视觉与快捷键由 fcitx5 配置承担。

### 5.7 T9 设置项的受管键与用户补丁协议（已验证）

上游 `t9configui` 的完整设置项、控件证据与默认状态见 `docs/tool-mapping.md` §5.2。本节是 Linux 下的唯一落盘协议，控制中心（t4）与集成测试必须遵守；**不得修改 `scheme/` 交付方案、用户目录中的 schema/dict 或 `/usr/share/rime-data`**。

#### 5.7.1 受管键清单

“恢复 T9 默认”只处理下表受管键；除 `bmzs.txt` 外都写在用户 Rime 目录的 `*.custom.yaml` 的 `patch:` 下：

| 设置 | 写入位置 / patch 键 | YAML 类型 | 默认值 | 备注 |
| --- | --- | --- | --- | --- |
| 选词记忆 | `xiaobai_simp.custom.yaml`: `xiaobai/learning` | bool | `true` | `xiaobai_learning.lua:90`（`~= false` 开启） |
| 短语组合 | `xiaobai_simp.custom.yaml`: `xiaobai/combine` | bool | `true` | `xiaobai_learning.lua:177`（`== false` 关闭） |
| 编码提示 | `xiaobai_simp.custom.yaml`: `translator/spelling_hints` | int `99` / `0` | `99` | 上游 `bmts1` 开启=`99`、`bmts2` 关闭=`0` |
| 超四字联想 | `xiaobai_simp.custom.yaml`: `custom_phrase/enable_completion` | bool | `false` | `table_translator@custom_phrase` |
| emoji | `xiaobai_simp.custom.yaml`: `xiaobai/emoji` | bool | `true` | `xiaobai_emoji.lua` 开关（t1 新增）；`false` 关闭 |
| 颜文字 | `xiaobai_simp.custom.yaml`: `xiaobai/kaomoji` | bool | `false` | `xiaobai_kaomoji.lua` 开关（t1 新增）；`true` 开启 |
| 模糊音（19 组） | `xiaobai_simp.custom.yaml`: `speller/algebra`（整表） | string list | 全部关闭（schema 基线） | 规则与顺序见 5.7.2 |
| 多一码 | `xiaobai_simp.custom.yaml`: `speller/algebra`（整表） | string list | 关闭 | `derive/^([a-z]{1})([a-z])$/$1/` |
| 7 键功能 | `xiaobai_simp.custom.yaml`: `speller/delimiter` + `speller/algebra` | string + list | 分隔 | 见 5.7.3 |
| 方向键功能 | `xiaobai_simp.custom.yaml`: `key_binder/bindings`（整表） | map list | 控制光标 | `Left`/`Right` 的 `send` 见 5.7.4 |
| 候选数量 | `default.custom.yaml`: `menu/page_size` | int 1–9 | `9` | 全局；写入 `patch:`，不覆盖 `schema_list` |
| 编码展示 | `<rime_user_dir>/bmzs.txt` | 文本 `1` / `0` | `0` | 非 patch；`1`=数字编码，`0`=拼音 |
| 联想提示 | **不写** | — | — | 无 predict 插件与 `predict.db`；仅说明 |
| 输入码提示 / 候选大小 / 候选方向 | **不写** | — | — | 属 fcitx5/classicui 外观（`PreeditMode`、`classicui.conf` 的 `Font`/`Vertical Candidate List`），见 tool-mapping §5.2 |

**反模糊音**：上游 schema 第 134–166 行只有注释示例（尖团音 `ji→zi` 等），`t9configui` 没有对应控件，不属用户可见设置；不纳入受管键，也不写入用户补丁。

#### 5.7.2 `speller/algebra` 整表生成（模糊音 + 多一码）

- 基础规则固定 68 条，来自上游 schema `speller/algebra`（现文件第 77–145 行）：
  1. 前 16 条：`erase/^xx$/`、`abbrev/^([a-z]).+$/$1/`、`abbrev/^([zcs]h).+$/$1/`、`derive/^([nl])ve$/$1ue/`、`derive/^([jqxy])u/$1v/`、`derive/un$/uen/`、`derive/ui$/uei/`、`derive/iu$/iou/`、`derive/([aeiou])ng$/$1gn/`、`derive/([dtngkhrzcs])o(u|ng)$/$1o/`、`derive/ong$/on/`、`derive/ao$/oa/`、`derive/([iu])a(o|ng?)$/a$1$2/`、`derive/^(\w+);(\w+)$/$1$2/`、`derive/^(\w+);\w+$/$1/`、`erase/^;.*$/`；
  2. 后 52 条是两组各 26 条 `xform`：`xform/^a/8/` … `xform/^z/3/` 与不带 `^` 的 `xform/a/8/` … `xform/z/3/`，字母→数字映射固定为：a,b,c→8；d,e,f→9；g,h,i→4；j,k,l→5；m,n,o→6；p,q,r,s→1；t,u,v→2；w,x,y,z→3（按字母序）。实现应按映射生成，避免手抄错。
- 可选规则插入位置（顺序不可变）：
  1. 在 `erase/^;.*$/` 之后、第一条 `xform/^a/8/` 之前：先放多一码（若开启）`derive/^([a-z]{1})([a-z])$/$1/`，再按固定顺序放已开启的模糊音 `derive` 行（见 5.7.3 表）；
  2. 仅筛选模式在第一条 `xform` 段末（`xform/z/3/` 之后）插入 `xform/^;/7/`，在列表最末（第二条段末 `xform/z/3/` 之后）插入 `xform/;/7/`；分隔模式不插入这两条。
- 不能使用 `speller/algebra/+` 追加，也不能依赖 `@before` 插入：规则顺序决定语义，且 `RimeCustomPatch::validatePatchKey` 不接受 `@`。整表替换已验证可部署（`RimeCustomPatch::merge` 支持多行列表），用户手写的 `speller/algebra/+` 不会被合并管理，控制中心不负责。

#### 5.7.3 7 键分隔/筛选与 19 组模糊音

- **分隔模式（默认）**：`speller/delimiter: "7"`；algebra 不含 `xform/^;/7/`、`xform/;/7/`。验证：`1867` → preedit `186'`，候选与 `186` 相同（三/跑/盤/泡/板）。
- **筛选模式**：`speller/delimiter: ""`；algebra 含上述两条 `xform`。验证：`186` → 三/跑/盤/泡/板；`1867` → 候选首项 `三a`（7 不再分隔）；`18678` → 盤/板/般/潘/判；`18678888` → 繞/饒/遶/撓/擾。与上游 README 的筛选语义一致。读取用户补丁时，`speller/delimiter` 缺失或非空=分隔；为空且 algebra 含两条 `xform`=筛选；处于不一致状态时按分隔展示并给 warning。
- **19 组模糊音**（固定顺序 = 上游 UI 行序；仅开启时加入；括号内为上游按钮编号 开/关）：

| UI 标签（上游） | 规则 | 按钮（开/关） |
| --- | --- | --- |
| zh, ch, sh => z, c, s | `derive/^([zcs])h/$1/` | button8 / button7 |
| z, c, s => zh, ch, sh | `derive/^([zcs])([^h])/$1h$2/` | button10 / button9 |
| n => l | `derive/^n/l/` | button14 / button13 |
| l => n | `derive/^l/n/` | button12 / button11 |
| r => l | `derive/^r/l/` | button22 / button21 |
| ren => yin, reng => ying | `derive/^ren/yin/` | button20 / button19 |
| r => y | `derive/^r/y/` | button18 / button17 |
| hu => fu | `derive/^hu$/fu/` | button16 / button15 |
| hong => feng | `derive/^hong$/feng/` | button28 / button27 |
| hui => fei, hun => fen | `derive/^hu([in])$/fe$1/` | button26 / button25 |
| hua => fa（上游标签；实际规则为 fa => hua） | `derive/^f([ao])/hu$1/` | button24 / button23 |
| meng = mong | `derive/^([bpmf])eng$/$1ong/` | button50 / button49 |
| en => eng, in => ing | `derive/([ei])n$/$1ng/` | button48 / button47 |
| eng => en, ing => in | `derive/([ei])ng$/$1n/` | button46 / button45 |
| un => iong | `derive/^un/iong/` | button44 / button43 |
| iong => un | `derive/^iong/un/` | button42 / button41 |
| an => ang | `derive/^an/ang/` | button40 / button39 |
| ian => iang | `derive/^ian/iang/` | button38 / button37 |
| uan => uang | `derive/^uan/uang/` | button36 / button35 |

注：上游第 11 项控件标签写的是 `hua => fa`，但 `button24/23` 实际切换的规则是 `derive/^f([ao])/hu$1/`（即 `fa => hua`）；Linux 保持与上游实际写入的规则一致，不臆造 `derive/^hu([ao])/f$1/` 等其他规则。t4 的 UI 文案须如实（建议写 `fa => hua`，并在交付说明中标注与上游标签的差异）或沿用上游标签并在 tooltip 说明，二选一保持与本文档同步。上游 UI 的“开启/关闭”按钮分别对应：把对应 `#` 注释去掉/加上；`#- derive/...` 行的空白前缀不影响规则本身。

#### 5.7.4 `key_binder/bindings` 整表生成（方向键功能）

- 完整 38 条（上游 schema `key_binder.bindings` 第 278–322 行的有效条目顺序：`KP_0`…`KP_9` 10 条、大键盘数字映射 `1`…`9` 的 9 条、数字键直接上屏 10 条（`1`…`9`、`0`）、`KP_Divide`/`KP_Multiply`/`KP_Subtract`/`KP_Add` 4 条、`Left`/`Right` 2 条、`KP_Decimal` 2 条、`KP_Enter` 1 条；不含注释掉的 Control+Shift 行）。上游第 304–313 行这 10 条为 `send_sequence: "{N}{Return}"`（librime ≥1.5）；librime 1.4.0/未知版本在安装器复制到用户目录或 SettingsStore 生成受管 `xiaobai_simp.custom.yaml` 时按共享判据转为 `{accept: N, send: N, when: always}`（不自动附带 Return），其余 28 条与上游一致。
- 仅替换 `Left`/`Right` 两条：
  - 控制光标（默认）：`{accept: Left, send: Left, when: has_menu}`、`{accept: Right, send: Right, when: has_menu}`；
  - 翻页：`{accept: Left, send: Page_Up, when: has_menu}`、`{accept: Right, send: Page_Down, when: has_menu}`。
- 列表必须渲染为 YAML 映射（`- {accept: Left, send: Left, when: has_menu}`）；**不要**把整个映射包成单引号字符串——实测会导致全部 38 条绑定失效。读取用户补丁时，若 `accept: Left` 条目的 `send` 为 `Page_Up` 判为翻页，否则判为控制光标。
- 验证：默认/光标模式 `64`+`Left` → `cursor=1`、`pageno=0`，候选 啊/哦/噢/呵/喔；翻页模式 `64`+`Right` → `pageno=1`、候选 迷/擬/尼/密/妳；整表替换后所有既有 `KP_*` 绑定仍生效（`64` 正常组词）。

#### 5.7.5 写入、保留与冲突规则

1. **显式写全量**：每次“应用”把全部受管键写成当前值（bool 写 `true`/`false`，int 写数字，列表写完整顺序），不要“只写非默认值”，避免旧值残留与读取歧义。
2. **合并不覆盖**：通过公共核心库 `RimeCustomPatch::merge(recheck, "xiaobai_simp.custom.yaml", patch)`（以及 `default.custom.yaml`）只替换/插入受管键；**保留**用户已有的其他 patch 键（如 `scheme/xiaobai_simp.custom.yaml` 自带注释中的 `simplifier/opencc_config`、用户自加的键）和 `default.custom.yaml` 的 `schema_list` 及其他键；不整文件重写（上游 `Form1.cs:1029-1053` 的 `WriteAllText` 方式不复用）。
3. **恢复 T9 默认**：仅删除受管键并恢复默认（删除后 schema 基线生效：模糊音关、多一码关、分隔、光标、emoji 开、颜文字关；`menu/page_size` 写 `9` 或移除；`bmzs.txt` 写 `0` 或移除）；保留 `simplifier/opencc_config` 与用户其他键。当前 `linux/settings/src/settings_store.cpp` 的受管键只有 `xiaobai/learning`、`xiaobai/combine`、`translator/spelling_hints`、`custom_phrase/enable_completion`，t4 需扩到本节清单并同步“恢复 T9 默认”与“重新读取”。
4. **文件/路径边界**：只写 `recheck` 返回的当前 Rime 用户目录；不写 `/usr/share/rime-data`、不写 `scheme/`、不写用户目录中部署生成的 `xiaobai_simp.schema.yaml`/`*_simp.dict.yaml`（它们是快照而非配置入口）。`bmzs.txt` 由 `t9_code_comment.lua` 每次读取，写它无需部署；其余受管键需要 Rime 部署后生效。
5. **读取容错**：缺失文件/键 = 默认值；`speller/algebra` 若非按本节模板生成（缺基础规则、顺序错误、可选规则混入末尾），不得静默清空用户数据：返回 warning，按“全部模糊音关、多一码关、分隔”保守展示，下一次“应用”时按本节模板整表重写。`key_binder/bindings` 缺 `Left`/`Right` 或非映射条目时同理按控制光标展示。
6. **开关语义**：`xiaobai/emoji` 缺省视为开（`~= false`）；`xiaobai/kaomoji` 缺省视为关（`== true` 才开）。读取时 bool 以外的值（字符串/数字）按缺省并给 warning。

## 6. 用户目录、共享数据与双框架路径

### 6.1 路径证据

| 项 | 路径 | 证据 |
| --- | --- | --- |
| fcitx5-rime 用户目录 | `~/.local/share/fcitx5/rime/` | `.tmp/wiki/UserData.md:16-17`、`.tmp/wiki/RimeWithSchemata.md:132`；宿主存在 `~/.local/share/fcitx5/rime/` |
| fcitx4-rime 用户目录 | `~/.config/fcitx/rime` | `.tmp/wiki/UserData.md:16`；审计时宿主未安装 fcitx4-rime，目录不存在，未运行验证（后续 UOS 20 最终复验已完成，见 `docs/verification.md` §7、§10.4） |
| 共享数据目录 | `/usr/share/rime-data/` | 宿主 `rime-prelude`/`rime-essay`/`rime-data-stroke` 文件位置；`fcitx5-rime` 库中存在 `/usr/share/rime-data` 常量 |

### 6.2 双框架适配原则

- 公共核心库必须接受“框架/用户目录”作为参数或探测结果：
  - 检测到 fcitx5-rime 时使用 `$XDG_DATA_HOME/fcitx5/rime`（默认 `~/.local/share/fcitx5/rime`）；
  - 检测到 fcitx4-rime 时使用 `~/.config/fcitx/rime`；
  - 二者共存时由用户在部署 GUI 中选择目标，逐目录事务写入/备份/回滚，不能硬编码 fcitx5 路径。
- 部署目标始终是所选用户目录；`/usr/share/rime-data` 只读引用。`rime_deployer` 的 `user_data_dir` 与 `shared_data_dir` 分别指向所选用户目录与系统共享目录，构建输出落在用户目录的 `build/`。
- 物理输入法启用、候选窗与配置文件位置属于前端差异：
  - fcitx5：宿主当前 `~/.config/fcitx5/profile` 已包含 `rime` 条目，具体启用/重载由后续 fcitx5 适配实现负责；本审计不修改宿主 fcitx5 profile。
  - fcitx4：审计时 fcitx4-rime 未安装，`~/.config/fcitx/rime` 部署路径只做代码级兼容；审计当时无法验证其启用/重载与 GUI 交互，因此不作已支持结论。后续 UOS 20 最终复验已在独立工作树 `.tmp/uos-v20`（`master-uos-v20`）完成 `T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` 构建 127/127 步、CTest 28/28、7056 checks、真桌面标题栏/页面核验、`t9-onboard` 布局加载拖动与随包 Rime Lua 运行库探针，并完成真实只读 `--check`（选中 fcitx4、`selectionValid=true`、仅缺失 `librime-data-stroke`，见 `docs/verification.md` §13.3、历史 §7、§12）；真实桌面输入/切换与 GUI 交互仍未实机验收。

### 6.3 推荐写入用户目录的方案文件清单（供实现任务使用）

```text
<rime_user_dir>/
├── default.custom.yaml          # 最小 Linux 补丁：schema_list 启用 xiaobai_simp
├── xiaobai_simp.schema.yaml     # 上游 + 仅在 translators 增挂 lua_translator@*xiaobai_kaomoji
├── xiaobai_simp.dict.yaml       # 按第 4 节重建
├── xiaobai_simp.custom.yaml     # simplifier/opencc_config 指向 /usr/share/opencc/t2s.json；T9 设置受管键见 5.7.1
├── lua/
│   ├── t9_code_comment.lua      # 已修复用户目录路径
│   ├── xiaobai_emoji.lua        # 上游 + xiaobai/emoji 开关 guard（默认开）
│   ├── xiaobai_kaomoji.lua      # Linux 新增：读取 dicts/ywz.dict.yaml 生成颜文字候选
│   └── xiaobai_learning.lua     # 上游原样
└── dicts/                       # 13 个被 import_tables 引用的词典 + ywz.dict.yaml
    └── <13 个 *.dict.yaml + ywz.dict.yaml>
```

最小补丁内容（均已验证可被 librime 部署器读取并合并）：

```yaml
# default.custom.yaml
patch:
  schema_list:
    - schema: xiaobai_simp
```

```yaml
# xiaobai_simp.custom.yaml
patch:
  simplifier/opencc_config: /usr/share/opencc/t2s.json
```

- 不复制 `weasel.yaml`、`opencc/`（旧 `.ocd`）、`rime.lua`、`t9_preedit.lua`、`preview/`、`*.txt` 键位辅助文件。
- `dicts/ywz.dict.yaml` 不加入主词典 `import_tables`，只作为 `xiaobai_kaomoji.lua` 的数据文件；不部署 `ywz` 不影响普通输入。`scheme/` 中已包含全部上述文件，安装器直接复制即可。
- 运行时控制的键与默认值见第 5.7 节；`scheme/xiaobai_simp.custom.yaml`/`scheme/default.custom.yaml` 是交付的初始最小补丁（运行时由安装器/控制中心按 `RimeCustomPatch::merge` 合并到用户目录，保留用户已有键）。
- 可选运行时文件：
  - `<rime_user_dir>/bmzs.txt`：编码显示开关，由控制中心设置；缺省按拼音显示。
  - `<rime_user_dir>/xiaobai_learned.tsv`、`userdb/`、`build/`、`user.yaml`：Rime 运行时生成，由事务备份策略决定是否保留。

## 7. 验证方法（可复现）与实测记录

### 7.1 隔离部署

在沙箱中通过 rootfs 动态加载器运行宿主 `rime_deployer`，`shared_data_dir` 直接指向真实的只读 `/run/host/rootfs/usr/share/rime-data`，`user_data_dir` 与 `build` 均在最终完整夹具 `.tmp/probe/t1-rime/user-vocab`（主词典已改 `vocabulary: essay`、含重建词典、修复 Lua、OpenCC 与方案列表补丁；`bmzs.txt` 为 `0`）：

```bash
L=/run/host/rootfs/lib64/ld-linux-x86-64.so.2
LP=$PWD/.tmp/probe/rimehost/lib:/run/host/rootfs/usr/lib/x86_64-linux-gnu:/run/host/rootfs/lib/x86_64-linux-gnu
GLOG_logtostderr=1 "$L" --library-path "$LP" /run/host/rootfs/usr/bin/rime_deployer \
  --build "$PWD/.tmp/probe/t1-rime/user-vocab" \
  "/run/host/rootfs/usr/share/rime-data" \
  "$PWD/.tmp/probe/t1-rime/user-vocab/build"
```

说明：`.tmp/probe/rimehost/lib/rime-plugins` 是指向宿主 `rime-plugins` 的符号链接；正式运行环境直接使用系统 `librime` 即可。真实 Deepin 25 系统中等价命令为 `rime_deployer --build "$RIME_USER_DIR" /usr/share/rime-data "$RIME_USER_DIR/build"`。

验收日志/产物检查：

```text
finished updating schemas: 2 success, 0 failure.
auto-patch xiaobai_simp.schema: ...
patching simplifier/opencc_config
loading preset vocabulary: essay
reading tsv file: /.../usr/share/rime-data/essay.txt
```

并确认：

- `build/default.yaml` 的 `schema_list` 为 `xiaobai_simp`，`build/xiaobai_simp.schema.yaml` 的 `simplifier/opencc_config` 为绝对路径；
- `build/xiaobai_simp.{table,prism,reverse}.bin` 存在；
- 共享 `/usr/share/rime-data/default.yaml` 前后 SHA-256 均为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`、mtime 未变（只读共享目录没有被写入）；
- 致命 `E` 日志为 0；仅有 512 条 `duplicate word definition` 与 42 条词条 `Encode failure`（C1/C4 中说明的非致命警告）。

### 7.2 输入行为探针

探针源码 `.tmp/probe/rime_probe.c`（已编译为 `.tmp/probe/rime_probe`）用 `RimeApi` 在隔离用户目录中创建会话、选 `xiaobai_simp`，并通过 `api->process_key(session, keysym, 0)` 注入 X11 keysym（而非仅用 `simulate_key_sequence`）：

```bash
L=/run/host/rootfs/lib64/ld-linux-x86-64.so.2
LP=$PWD/.tmp/probe/rimehost/lib:/run/host/rootfs/usr/lib/x86_64-linux-gnu:/run/host/rootfs/lib/x86_64-linux-gnu
"$L" --library-path "$LP" "$PWD/.tmp/probe/rime_probe" \
  "$PWD/.tmp/probe/t1-rime/user-vocab" "/run/host/rootfs/usr/share/rime-data" \
  xiaobai_simp '@0xffb6,0xffb4,0xffb0'
```

已实测结果（原始 keysym）：

| 输入 | 结果 |
| --- | --- |
| `KP_6` (`0xffb6`)、`KP_4` (`0xffb4`) | preedit `64`，候选 `你[ni]/你[ni]/呢[ni]/日[mi]/米[mi]` |
| `KP_6 KP_4 KP_4 KP_2 KP_6` | preedit `64'426`，候选 `迷惑/米国/迷魂/米果/你滚` |
| `KP_6 KP_4 KP_0` (`0xffb0`) | commit `你` |
| `KP_6 KP_4 KP_Enter` (`0xff8d`) | commit `64`（Enter 直出数字） |
| `KP_7 KP_2 KP_4 KP_8 KP_6 KP_1 KP_4` | preedit `7248614`，候选 ☀️/☁️/☂️/⛄/☔（`[天气]`） |
| `0x36`、`0x34`（普通数字 6、4） | commit `64`（直出） |
| `KP_6 KP_4 KP_0` 后再查 | `xiaobai_learned.tsv` 内容 `64<TAB>你`，证明选词记忆工作 |
| `bmzs.txt=1` 时输入 `64` | 候选注释显示 `[64]`；`bmzs.txt=0` 时为 `[ni]/[mi]`；文件缺失时不报错并回退拼音 |

上述测试产物仅写入 `.tmp/probe/`；未启动宿主 fcitx5、未修改用户真实 Rime 目录。

### 7.3 审计时尚未完成的验证

- 真实 fcitx5 会话中的按键事件、候选窗显示、重载部署与图形界面截图尚未执行（需在隔离 XDG 环境的后续集成任务验证）。
- fcitx4-rime 在审计时未安装、未运行验证；后续 UOS 20 最终复验已完成构建、CTest、真桌面页面核验与真实只读检查（127/127 步、28/28、7056 checks，选中 fcitx4、`selectionValid=true`、仅缺失 `librime-data-stroke`，见 `docs/verification.md` §13.3、历史 §7、§12）；真实桌面输入/切换与 GUI 交互仍未实机验收。
- onboard 布局实际发出的 keysym 需要在 onboard 测试中核对；本审计只确认了 Rime 侧对 `KP_*` keysym 的行为。

### 7.4 T9 设置项探针验证（2026-12-22，t1）

方法：为每个用户补丁建独立夹具于 `.tmp/probe/t1-settings/<case>/`（复制 `scheme/` 负载，附加对应 `xiaobai_simp.custom.yaml`），用 7.1 的 rootfs 加载器调用宿主 `rime_deployer --build`，再用 7.2 的 `rime_probe` 注入 `KP_*` keysym；所有临时文件只写 `.tmp/`，未接触真实用户 Rime 目录与宿主 fcitx5。部署完成后均检查 `build/` 产物；含“全部组合”的用例为 2 个 schema 成功、0 失败。探针输出（`<case>.out`）与补丁保存在 `.tmp/probe/t1-settings/`（临时证据，交付不依赖）。

| 场景 | 用户补丁/输入（无特殊说明时 `bmzs.txt=0`） | 观察结果 |
| --- | --- | --- |
| 基线 | 无 T9 受管键；输入 `64` | preedit `64`，候选 你/呢/日/米/儿（注释 `[ni]/[mi]`） |
| 编码提示关 | `translator/spelling_hints: 0`；输入 `64` | 候选编码注释为空（`[]`），候选仍为 你/呢/日/米/兒 |
| 模糊音 n=>l | `speller/algebra` 基础规则 + `derive/^n/l/`；输入 `58` | 候选 那/啦/哈/內/拿（基线 `58` 为 啦/哈/卡/拉/蓝） |
| 模糊音 19 组全开 | `speller/algebra` 基础规则 + 全部 19 条 `derive`；输入 `58` | 部署 2 success / 0 failure；`58` 与单开 n=>l 一致（那/啦/哈/內/拿） |
| 多一码开 | `speller/algebra` 基础规则 + `derive/^([a-z]{1})([a-z])$/$1/`；输入 `6` | 候选 你/沒/那/呢/嗎（基线 `6` 为 啊/哦/噢/呵/喔） |
| 7 键-分隔 | 基础规则（无筛选 xform）+ `speller/delimiter: "7"`；输入 `1867` | preedit `186'`，候选与 `186` 相同：三/跑/盤/泡/板 |
| 7 键-筛选 | 基础规则 + 两条 `xform` + `speller/delimiter: ""`；输入 `186`、`1867`、`18678`、`18678888` | `186` → 三/跑/盤/泡/板；`1867` → 候选首项 `三a`（7 变为码前缀，不再分隔）；`18678` → 盤/板/般/潘/判；`18678888` → 繞/饒/遶/撓/擾（与上游 README 的筛选示例一致） |
| 方向键-控制光标（默认） | 完整 `key_binder/bindings`（Left/Right 保持 `send: Left/Right`）；`64` 后按 `Left` | preedit `64`，`cursor=1`，`pageno=0`，候选 啊/哦/噢/呵/喔；按 `Right` 回 `cursor=2`、`pageno=0` |
| 方向键-翻页 | 同上但 Left→`Page_Up`、Right→`Page_Down`；`64` 后按 `Right` | `pageno=1`，候选 迷/擬/尼/密/妳；原有 `KP_*` 组词仍正常（`64` preedit 正常） |
| emoji 开关 | 默认（`xiaobai/emoji` 未设置）；`71496414`、`7426` | `71496414` → 😠/😡/🤬（`[生气]`）+ 生日/生气；`7426` → 🔥/🚂/🚆/🚀/和（`[huo]`） |
| emoji 关 + 颜文字开 | `xiaobai/emoji: false`、`xiaobai/kaomoji: true`；`71496414`、`7426` | `71496414` → 5 个颜文字（`(╯°□°）╯︵ ┻━┻` 等，注释 `[生气]`），无 emoji；`7426` 无 🔥，回普通候选 和/過 等 |
| 全部组合 | 19 组模糊音 + 多一码 + 筛选 + 翻页 + emoji 开 + kaomoji 开 + 其余受管键默认；`71496414`、`64+Right` | emoji 与颜文字共存（`71496414` 候选前 3 个 emoji + 其后颜文字）；`64+Right` → `pageno=1`；部署 2 success / 0 failure |
| 共享数据保护 | 所有上述用例部署前后 | `/run/host/rootfs/usr/share/rime-data/default.yaml` SHA-256 恒为 `dd55653a…45382`（1365 字节，mtime 未变） |

未在真实 fcitx5 会话中验证的部分仍归 §7.3；上述探针只证明 librime 部署、补丁合并、Lua 开关与 Rime 引擎行为。

## 8. 阻塞项、风险与交付建议

| 项目 | 级别 | 说明与处理 |
| --- | --- | --- |
| 缺失主词典 | 已解除 | 已从 release 安装包重建并用 librime 1.17.0 部署验证；实现任务应把第 4.2 节内容落为 `scheme/xiaobai_simp.dict.yaml`，不要凭上游源码包再次寻找不存在的文件 |
| OpenCC 旧数据兼容性 | 已规避 | 不复制安装包 `opencc/`；使用系统 `t2s.json` 绝对路径补丁；若目标机缺少 `libopencc-data`，按环境检查阻断并给出安装提示 |
| Lua 插件缺失 | 环境依赖 | 首版方案强依赖 `librime-plugin-lua`；部署前检查并在界面显示明确诊断，不把系统 librime 插件打包进方案负载（UOS 20 fcitx4 栈另随包提供预编译 Rime Lua 运行库，仅部署到用户目录，见 `docs/packaging.md`） |
| `stroke` 缺失 | 环境依赖 | 依赖 `rime-data-stroke`；共享数据只读，不能把 stroke 写入 `/usr/share/rime-data` |
| NumLock 关闭时的物理小键盘 | 设计限制 | 方案只绑定 `KP_1`–`KP_9`；不允许项目自动修改 NumLock，也不允许全局钩子改键；onboard 布局与帮助文档告知用户保持 NumLock 开启或用 onboard 九宫格；屏幕键盘候选行 `1`–`9` 使用主键盘数字选择候选（`has_menu` 时经 `key_binder` 映射为 `KP_1`–`KP_9`），不受 NumLock 影响 |
| fcitx4 范围限制（审计时用户已确认） | 范围限制 | 审计时只保留 `~/.config/fcitx/rime` 路径/事务设计；后续 UOS 20 最终复验工作树已完成全量构建、CTest（28/28、7056 checks）、真桌面标题栏/页面核验与真实只读检查（见 `docs/verification.md` §13.3、历史 §7、§12），主树 Deepin 25 未运行 fcitx4 |
| 真实 fcitx5 进程/图形验收 | 待后续任务 | 本审计只验证 librime 引擎层与路径/补丁；部署 GUI 与 fcitx5 配置需在临时 XDG 目录完成端到端验证并截图 |

### 8.1 对后续实现任务的直接结论

1. `scheme/` 负载应包含：`xiaobai_simp.schema.yaml`（仅增挂 `lua_translator@*xiaobai_kaomoji`）、重建并修正 `name`/`vocabulary` 的 `xiaobai_simp.dict.yaml`、13 个被引用 `dicts/*.dict.yaml` + `dicts/ywz.dict.yaml`、修复路径的 `lua/t9_code_comment.lua`、带 `xiaobai/emoji` 开关的 `xiaobai_emoji.lua`、原样 `xiaobai_learning.lua`、新增 `lua/xiaobai_kaomoji.lua`；另在部署时生成/合并用户目录补丁 `default.custom.yaml` 与 `xiaobai_simp.custom.yaml`。
2. 不把 Weasel 配置、旧 opencc、`rime.lua`、`t9_preedit.lua`、未引用词库（除 `ywz.dict.yaml` 外）和 Windows 批处理放进 Linux 运行负载；不修改 `/usr/share/rime-data/default.yaml`。
3. 部署工具必须把目标用户目录作为参数/探测结果，支持 fcitx5（默认）与 fcitx4（路径设计）双目录，采用事务/备份/回滚；回滚不得删除用户已有词库、配置或输入法状态。
4. 部署前检查：`rime_deployer`、`librime` 版本、`rime-plugins` Lua 插件、`/usr/share/rime-data/stroke.schema.yaml`、`/usr/share/opencc/t2s.json`；部署后检查用户 `build/xiaobai_simp.*` 与 `finished updating schemas`，并注意区分非致命 `E`（`Encode failure`、旧词条编码）与真正部署失败。
5. T9 设置项由控制中心按 §5.7 的受管键协议写入用户补丁：`speller/algebra` 与 `key_binder/bindings` 整表替换并保留用户其他 patch 键；不得改 `scheme/`、用户目录中生成的 schema/dict 或共享数据；上游 `hua => fa` 标签与实际规则（`derive/^f([ao])/hu$1/`）相反，实现须按 §5.7.3 的说明处理并在界面/文档中保持一致。
