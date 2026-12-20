// SPDX-License-Identifier: Apache-2.0 OR MIT
#pragma once

#include <QSettings>

namespace LUAEditor
{
    struct WorkspacePreferences
    {
        bool restoreFolder = true;
        bool restoreOpenFiles = true;
        bool restoreExpansion = true;
        int recentLimit = 10;
        static constexpr int MaxRecentFolders = 100;

        static WorkspacePreferences Load()
        {
            QSettings settings;
            WorkspacePreferences prefs;
            prefs.restoreFolder = settings.value("workspace/restoreFolder", prefs.restoreFolder).toBool();
            prefs.restoreOpenFiles = settings.value("workspace/restoreOpenFiles", prefs.restoreOpenFiles).toBool();
            prefs.restoreExpansion = settings.value("workspace/restoreExpansion", prefs.restoreExpansion).toBool();
            prefs.recentLimit = qBound(0, settings.value("workspace/recentFolderLimit", prefs.recentLimit).toInt(), MaxRecentFolders);
            return prefs;
        }

        void Save() const
        {
            QSettings settings;
            settings.setValue("workspace/restoreFolder", restoreFolder);
            settings.setValue("workspace/restoreOpenFiles", restoreOpenFiles);
            settings.setValue("workspace/restoreExpansion", restoreExpansion);
            settings.setValue("workspace/recentFolderLimit", recentLimit);
        }
    };
}
