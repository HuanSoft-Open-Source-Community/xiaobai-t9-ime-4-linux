// SPDX-License-Identifier: GPL-3.0-or-later
// 软键盘背景图（Onboard）：路径解析、状态读取、PNG 校验与原子保存/清除。
//
// 背景图是 T9 应用级配置，固定保存在 $XDG_CONFIG_HOME/t9linux/onboard-background.png，
// 仅对经 T9 入口（t9-onboard）启动的 Onboard 生效；它与 fcitx5 classicui 皮肤相互独立，
// 因此不经过 SkinStore 的写入条件（框架/状态）与事务。
#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

#include <functional>

#include "t9linux/xdg_paths.h"

namespace t9 {

/// 软键盘背景当前状态（读取与预览均不写盘）。
struct OnboardBackgroundStatus
{
    enum class State {
        NotSet,  ///< 背景文件不存在（使用 Onboard 默认背景）
        Present, ///< 背景文件合法且可完整解码
        Unusable ///< 背景路径存在但不可用（符号链接、非常规文件、超限或损坏）
    };

    State state = State::NotSet;
    QString path;          ///< 完整背景路径；XDG 配置目录不可用时为空
    QString fileName;      ///< 背景文件名（不存在时为空）
    qint64 size = 0;       ///< 背景文件大小（字节）；仅常规文件存在时有效
    QImage preview;        ///< 缩略图（仅 Present 且解码成功时非空）
    QString error;         ///< Unusable 的原因
    bool canClear = false; ///< 背景路径上存在可清除的文件或符号链接（不含目录/非常规文件）
};

/// 软键盘（Onboard）背景图：$XDG_CONFIG_HOME/t9linux/onboard-background.png。
/// 所有写入仅限当前用户 XDG 配置目录；保存采用同目录临时文件 + 原子替换，失败保留旧文件。
class OnboardBackground
{
public:
    /// 测试可注入的原子替换处理：用 tempPath 替换 targetPath（成功返回 true）。默认使用 POSIX rename。
    using ReplaceHandler = std::function<bool(const QString &tempPath, const QString &targetPath, QString *error)>;

    explicit OnboardBackground(const XdgPaths &paths);

    /// 背景文件路径；XDG 配置目录不可用时为空。
    QString path() const;
    /// 背景文件所在目录（$XDG_CONFIG_HOME/t9linux）；不可用时为空。
    QString directory() const;

    /// 读取当前状态与缩略图（只读；不跟随符号链接）。previewSide>0 时缩略图最长边不超过该值。
    OnboardBackgroundStatus status(int previewSide = 160) const;

    /// 是否可保存/清除背景：配置目录（或最近的已存在上级目录）可写，且目标路径不是目录/非常规文件。
    /// 不受 fcitx5 框架与皮肤库状态影响；离线由调用方判断。
    bool writable(QString *reason = nullptr) const;

    /// 校验 sourcePath（复用 SkinStore::validatePngFile）并原子写入背景路径。
    /// 失败时保留旧背景文件且不残留临时文件。
    bool save(const QString &sourcePath, QString *error = nullptr);

    /// 校验已编码 PNG 字节并原子写入背景路径（供 UI 将常见图片经 ffmpeg 转换后复用）。
    /// 失败时保留旧背景文件且不残留临时文件。
    bool savePngBytes(const QByteArray &pngBytes, QString *error = nullptr);

    /// 仅删除背景文件本身（不递归删除目录；符号链接只删除链接；文件不存在视为成功）。
    bool clear(QString *error = nullptr);

    void setReplaceHandler(ReplaceHandler handler) { replaceHandler_ = std::move(handler); }

private:
    bool ensureDirectory(QString *error) const;

    XdgPaths paths_;
    ReplaceHandler replaceHandler_;
};

} // namespace t9
