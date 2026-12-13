// SPDX-License-Identifier: MPL-2.0
// IOViewPro — IconLoader: qlementine-first, QStyle fallback.
#include "ui/IconLoader.h"

#include <QApplication>
#include <QFile>
#include <QStyle>

namespace ioview {

namespace {
// Generic QStyle fallbacks so the UI stays usable even if assets are missing.
QStyle::StandardPixmap fallbackFor(const QString &name)
{
    if (name == QStringLiteral("connect") || name == QStringLiteral("play"))
        return QStyle::SP_MediaPlay;
    if (name == QStringLiteral("disconnect") || name == QStringLiteral("stop"))
        return QStyle::SP_MediaStop;
    if (name == QStringLiteral("pause"))
        return QStyle::SP_MediaPause;
    if (name == QStringLiteral("save"))
        return QStyle::SP_DialogSaveButton;
    if (name == QStringLiteral("clear") || name == QStringLiteral("trash"))
        return QStyle::SP_DialogResetButton;
    if (name == QStringLiteral("refresh"))
        return QStyle::SP_BrowserReload;
    if (name == QStringLiteral("search") || name == QStringLiteral("filter"))
        return QStyle::SP_FileDialogContentsView;
    if (name == QStringLiteral("folder") || name == QStringLiteral("folder-open"))
        return QStyle::SP_DirOpenIcon;
    if (name == QStringLiteral("info") || name == QStringLiteral("about"))
        return QStyle::SP_MessageBoxInformation;
    if (name == QStringLiteral("settings"))
        return QStyle::SP_FileDialogDetailedView;
    if (name == QStringLiteral("send"))
        return QStyle::SP_ArrowForward;
    return QStyle::SP_CustomBase; // none
}
} // namespace

QIcon IconLoader::icon(const QString &name)
{
    const QString path = QStringLiteral(":/icons/%1.svg").arg(name);
    if (QFile::exists(path))
        return QIcon(path);
    // QFile::exists is false for qrc pseudo-paths; try constructing directly.
    QIcon candidate(path);
    if (!candidate.isNull() && !candidate.availableSizes().isEmpty())
        return candidate;
    const auto fallback = fallbackFor(name);
    if (fallback != QStyle::SP_CustomBase)
        return QApplication::style()->standardIcon(fallback);
    return QIcon();
}

} // namespace ioview
