// SPDX-License-Identifier: GPL-3.0-or-later
// fcitx 用户 profile 的安全合并（启用输入法，不破坏用户已有配置）。
#pragma once

#include <QByteArray>
#include <QString>

#include "t9linux/framework.h"

namespace t9 {

/// fcitx5 profile 为 INI 风格分组结构（Groups/N、Groups/N/Items/M、GroupOrder）；
/// fcitx4 profile 为 [Profile] 段中「输入法名=启用值」形式（已在 UOS V20 验证）。
class FcitxProfile {
public:
    /// 在 profile 中启用 imName：
    /// - fcitx5：在 GroupOrder 指定的首个分组（无分组时创建默认分组）中追加输入法项；
    ///   makeDefault=true 时把该分组 DefaultIM 设为 imName 并确保分组登记在 GroupOrder。
    /// - fcitx4：确保 [Profile] 段存在 imName=启用值（保留已有启用值风格）；makeDefault 对
    ///   fcitx4 profile 无对应键，不写入额外内容。
    /// 已有同名输入法时保持原内容不变。changed 反映输出是否与输入不同。
    static bool enableInputMethod(const QByteArray &existing,
                                  FcitxFramework framework,
                                  const QString &imName,
                                  bool makeDefault,
                                  QByteArray *merged,
                                  bool *changed = nullptr,
                                  QString *error = nullptr);

    /// 是否已在 profile 中启用（存在且为启用状态）。
    static bool containsInputMethod(const QByteArray &profile,
                                    FcitxFramework framework,
                                    const QString &imName);

    /// 是否处于启用状态（fcitx5 存在即启用；fcitx4 需值非禁用）。
    static bool isInputMethodEnabled(const QByteArray &profile,
                                     FcitxFramework framework,
                                     const QString &imName);

    /// 读取 fcitx5 首个分组的 DefaultIM；不存在或 fcitx4 返回空字符串。
    static QString defaultInputMethod(const QByteArray &profile, FcitxFramework framework);
};

} // namespace t9
