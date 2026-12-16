// SPDX-License-Identifier: Apache-2.0 OR MIT
#pragma once

#include <QDir>
#include <QFileInfo>

namespace LUAEditor
{
    // The agent matches Lua's exact @filename. On macOS a native dialog and
    // the process cwd can give different names to the same directory.
    inline QString DocumentPath(const QString& path)
    {
        if (path.isEmpty())
        {
            return {};
        }
        QFileInfo file(path);
        const auto canonical = file.canonicalFilePath();
        if (!canonical.isEmpty())
        {
            return canonical;
        }
        const auto parent = file.dir().canonicalPath();
        return parent.isEmpty() ? file.absoluteFilePath() : QDir(parent).filePath(file.fileName());
    }
}
