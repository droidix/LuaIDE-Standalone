// SPDX-License-Identifier: Apache-2.0 OR MIT
#pragma once

#include "WorkspacePreferences.h"

#include <QSet>
#include <QWidget>

class QDockWidget;
class QFileSystemModel;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;
class QToolButton;
class QTreeView;

namespace AzQtComponents
{
    class ElidingLabel;
    class FilteredSearchWidget;
}

namespace LUAEditor
{
    class WorkspacePanel final : public QWidget
    {
        Q_OBJECT
    public:
        WorkspacePanel(QDockWidget* dock, QAction* open, QMenu* recent, QAction* close);
        void RestoreFolder();
        void OpenFolder(const QString& path);
        void SaveExpansion() const;
        void ApplyPreferences(const WorkspacePreferences& preferences, bool save);

    signals:
        void FileRequested(const QString& path);
        void FolderChanged(const QString& root);
        void ProjectSettingsRequested();

    private:
        void SetupHeader(QAction* open);
        void SetupError();
        void SetupEmptyView(QAction* open);
        void SetupTree();
        void Reveal();
        void CloseFolder();
        bool SelectFolder(const QString& path);
        void SetModel(QFileSystemModel* model);
        void ShowError(const QString& path);
        void StoreHistory();
        void RefreshHistory();
        void RestoreExpansion(const QString& directory);

        WorkspacePreferences m_preferences = WorkspacePreferences::Load();
        QStringList m_history;
        QString m_failedPath;
        QSet<QString> m_expanded;
        QFileSystemModel* m_model = nullptr;
        QDockWidget* m_dock;
        QAction* m_close;
        QMenu* m_recent;
        QMenu* m_switcher;
        QWidget* m_header;
        QToolButton* m_name;
        QWidget* m_error;
        QLabel* m_errorText;
        QScrollArea* m_empty;
        QLabel* m_help;
        QLabel* m_recentHeading;
        struct RecentRow
        {
            QPushButton* button;
            AzQtComponents::ElidingLabel* name;
            AzQtComponents::ElidingLabel* path;
        };
        QList<RecentRow> m_rows;
        AzQtComponents::FilteredSearchWidget* m_filter;
        QTreeView* m_tree;
    };
}
