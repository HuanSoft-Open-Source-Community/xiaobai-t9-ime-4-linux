// SPDX-License-Identifier: GPL-3.0-or-later
// 可选依赖安装入口：只构建 pkexec 提权安装命令，绝不自动执行或申请提权。
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "t9linux/environment.h"
#include "t9linux/process.h"

namespace t9 {

class DependencyInstaller {
public:
    /// 校验包名合法性（Debian 风格：小写字母/数字开头，仅含小写字母、数字、+、.、-）。
    /// 拒绝空串、以 '-' 开头（防选项注入）以及空白/控制字符。
    static bool isValidPackageName(const QString &name);

    /// 根据环境探测结果给出缺失依赖对应的软件包名建议（去重、保持顺序）。
    /// missingSchemaIds 为共享 default.yaml 中列出但实际缺文件（或文件不完整）的方案 id。
    /// 当 missingSchemaIds 为空且 environment.rime.rimeSharedDataDirs 非空时，自动调用
    /// RimeCustomPatch::analyzeSharedSchemaList 从共享目录分析缺失方案。
    /// 按发行版（osPrettyName，大小写不敏感）映射到官方源中提供对应方案的软件包名：
    /// UOS/UnionTech → librime-data-{bopomofo,cangjie5,terra-pinyin,luna-pinyin,stroke}；
    /// Deepin → rime-data-*；其它/空 osPrettyName 不产生方案包建议。
    /// 未知方案跳过；分析失败、无 sharedDirs、无 default.yaml 均不产生方案包建议。
    /// 仅生成建议，不自动安装、不提权。
    static QStringList missingPackageSuggestions(const Environment &environment,
                                                 const QStringList &missingSchemaIds = QStringList());

    /// 构建 `pkexec <apt-get> install -y --no-install-recommends <packages...>`。
    /// packageManagerName 支持 "apt-get"、"apt"、"dnf"、"yum"；默认 "apt-get"。
    /// 仅返回命令对象；调用方必须由用户显式确认后才可执行。
    /// 任何包名不合法、pkexec 或包管理器缺失时返回无效 Command 并写入 error。
    static Command buildInstallCommand(const QStringList &packages,
                                       const QString &packageManagerName,
                                       const QProcessEnvironment &environment,
                                       QString *error = nullptr);

    static Command buildInstallCommand(const QStringList &packages, QString *error = nullptr);
};

} // namespace t9
