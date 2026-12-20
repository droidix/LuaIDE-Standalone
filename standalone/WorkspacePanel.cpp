// SPDX-License-Identifier: Apache-2.0 OR MIT
#include "WorkspacePanel.h"

#include <AzQtComponents/Components/FilteredSearchWidget.h>
#include <AzQtComponents/Components/Widgets/ElidingLabel.h>

#include <QApplication>
#include <QClipboard>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <dirent.h>

namespace
{
    constexpr auto ActiveFolder = "workspace/projectFolder";
    constexpr auto RecentFolders = "workspace/recentFolders";

    QString ExpansionKey(const QString& root)
    {
        return "workspace/expanded/" + QUrl::toPercentEncoding(root);
    }

    QString DisplayPath(const QString& path)
    {
        static const auto home = QDir::home().canonicalPath();
        if (!home.isEmpty() && path == home)
        {
            return "~";
        }
        return !home.isEmpty() && path.startsWith(home + '/') ? "~" + path.mid(home.size()) : path;
    }

    QString FolderName(const QString& path)
    {
        return path == "/" ? path : QFileInfo(path).fileName();
    }

    QString ActionText(QString text)
    {
        return text.replace('&', "&&");
    }

    // A directory can exist but be unreadable (including macOS privacy
    // restrictions). Check that we can actually open it before switching.
    QString AccessibleRoot(const QString& path)
    {
        const QFileInfo folder(path);
        if (!folder.isDir() || !folder.isExecutable())
        {
            return {};
        }
        const auto root = folder.canonicalFilePath();
        if (root.isEmpty())
        {
            return {};
        }
        if (DIR* directory = opendir(QFile::encodeName(root).constData()))
        {
            closedir(directory);
            return root;
        }
        return {};
    }
}

namespace LUAEditor
{
    WorkspacePanel::WorkspacePanel(QDockWidget* dock, QAction* open, QMenu* recent, QAction* close)
        : QWidget(dock)
        , m_dock(dock)
        , m_close(close)
        , m_recent(recent)
        , m_header(new QWidget(this))
        , m_name(new QToolButton(m_header))
        , m_error(new QWidget(this))
        , m_errorText(new QLabel(m_error))
        , m_empty(new QScrollArea(this))
        , m_filter(new AzQtComponents::FilteredSearchWidget(this))
        , m_tree(new QTreeView(this))
    {
        dock->setWidget(this);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);
        layout->addWidget(m_header);
        layout->addWidget(m_error);
        layout->addWidget(m_empty, 1);
        layout->addWidget(m_filter);
        layout->addWidget(m_tree, 1);

        connect(open, &QAction::triggered, this, [this]
        {
            const auto start = m_model ? m_model->rootPath() : QDir::homePath();
            OpenFolder(QFileDialog::getExistingDirectory(this, tr("Open Folder"), start));
        });
        connect(close, &QAction::triggered, this, &WorkspacePanel::CloseFolder);

        SetupHeader(open);
        SetupError();
        SetupEmptyView(open);
        SetupTree();

        QSettings settings;
        m_history = settings.value(RecentFolders).toStringList();
        // Only the explicit projectFolder key is safe to migrate. A saved
        // empty history means the user cleared it, even with a folder open.
        const QString previous = settings.value(ActiveFolder).toString();
        if (!settings.contains(RecentFolders) && QDir::isAbsolutePath(previous))
        {
            m_history.append(previous);
            StoreHistory();
        }
        SetModel(nullptr);
        RefreshHistory();
    }

    void WorkspacePanel::SetupHeader(QAction* open)
    {
        auto* header = new QHBoxLayout(m_header);
        header->setContentsMargins(4, 2, 4, 0);
        m_name->setObjectName("workspaceName");
        m_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        m_name->setAutoRaise(true);
        m_name->setPopupMode(QToolButton::InstantPopup);
        header->addWidget(m_name, 1);
        auto* more = new QToolButton(m_header);
        more->setObjectName("workspaceOptions");
        more->setText("…");
        more->setToolTip(tr("Folder options"));
        more->setAutoRaise(true);
        more->setPopupMode(QToolButton::InstantPopup);
        header->addWidget(more);
        auto* menu = new QMenu(more);
        more->setMenu(menu);
        menu->addAction(open);
        // The File menu can be native on macOS. Share actions, not its submenu.
        m_switcher = menu->addMenu(m_recent->title());
        m_name->setMenu(m_switcher);
        menu->addSeparator();
        menu->addAction(tr("Reveal in Finder"), this, [this]
        {
            QProcess::startDetached("/usr/bin/open", { "-R", m_model->rootPath() });
        });
        menu->addAction(tr("Copy Folder Path"), this, [this]
        {
            QApplication::clipboard()->setText(m_model->rootPath());
        });
        menu->addAction(tr("Project Settings…"), this, &WorkspacePanel::ProjectSettingsRequested);
        menu->addSeparator();
        menu->addAction(m_close);
    }

    void WorkspacePanel::SetupError()
    {
        auto* error = new QVBoxLayout(m_error);
        m_errorText->setObjectName("workspaceError");
        m_errorText->setTextFormat(Qt::PlainText);
        m_errorText->setWordWrap(true);
        m_errorText->setAlignment(Qt::AlignCenter);
        error->addWidget(m_errorText);
        auto* buttons = new QHBoxLayout();
        auto* retry = new QPushButton(tr("Retry"));
        retry->setObjectName("retryFolder");
        auto* dismiss = new QPushButton(tr("Dismiss"));
        buttons->addStretch();
        buttons->addWidget(retry);
        buttons->addWidget(dismiss);
        buttons->addStretch();
        error->addLayout(buttons);
        connect(retry, &QPushButton::clicked, this, [this] { OpenFolder(m_failedPath); });
        connect(dismiss, &QPushButton::clicked, this, [this]
        {
            m_error->hide();
            m_help->setVisible(m_recentHeading->isHidden());
        });
        m_error->hide();
    }

    void WorkspacePanel::SetupEmptyView(QAction* open)
    {
        m_empty->setWidgetResizable(true);
        m_empty->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget();
        auto* empty = new QVBoxLayout(content);
        empty->setContentsMargins(14, 24, 14, 14);
        empty->setSpacing(6);
        auto* title = new QLabel(tr("No Folder Open"));
        title->setObjectName("noFolderOpen");
        title->setStyleSheet("font-size: 15px; font-weight: bold;");
        empty->addWidget(title, 0, Qt::AlignHCenter);
        m_help = new QLabel(tr("Open a folder to browse\nand manage your Lua files."));
        m_help->setAlignment(Qt::AlignCenter);
        m_help->setWordWrap(true);
        empty->addWidget(m_help);
        empty->addSpacing(6);
        auto* choose = new QPushButton(tr("Open Folder…"));
        choose->setObjectName("openFolderButton");
        empty->addWidget(choose);
        connect(choose, &QPushButton::clicked, open, &QAction::trigger);
        empty->addWidget(new QLabel(tr("or drag a folder here")), 0, Qt::AlignHCenter);
        empty->addSpacing(16);
        m_recentHeading = new QLabel(m_recent->title());
        m_recentHeading->setStyleSheet("font-weight: bold;");
        empty->addWidget(m_recentHeading);
        for (int i = 0; i < 5; ++i)
        {
            auto* row = new QPushButton();
            row->setObjectName("recentFolder");
            row->setFlat(true);
            row->setMinimumHeight(44);
            row->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            auto* labels = new QVBoxLayout(row);
            labels->setContentsMargins(6, 4, 6, 4);
            labels->setSpacing(2);
            auto* name = new AzQtComponents::ElidingLabel(row);
            auto* path = new AzQtComponents::ElidingLabel(row);
            path->setElideMode(Qt::ElideMiddle);
            path->setStyleSheet("font-size: 11px;");
            labels->addWidget(name);
            labels->addWidget(path);
            empty->addWidget(row);
            m_rows.append({ row, name, path });
            connect(row, &QPushButton::clicked, this, [this, i] { OpenFolder(m_history.value(i)); });
        }
        empty->addStretch();
        m_empty->setWidget(content);
    }

    void WorkspacePanel::SetupTree()
    {
        m_filter->setObjectName("m_assetBrowserSearchWidget");
        m_tree->setObjectName("m_assetBrowserTreeView");
        m_tree->setHeaderHidden(true);
        m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
        connect(m_tree, &QTreeView::doubleClicked, this, [this](const QModelIndex& index)
        {
            if (m_model && !m_model->isDir(index))
            {
                emit FileRequested(m_model->filePath(index));
            }
        });
        connect(m_filter, &AzQtComponents::FilteredSearchWidget::TextFilterChanged, this, [this](const QString& text)
        {
            if (m_model)
            {
                m_model->setNameFilters({ text.isEmpty() ? "*.lua" : "*" + text + "*.lua" });
            }
        });
        connect(m_tree, &QTreeView::expanded, this, [this](const QModelIndex& index)
        {
            m_expanded.insert(m_model->filePath(index));
        });
        connect(m_tree, &QTreeView::collapsed, this, [this](const QModelIndex& index)
        {
            m_expanded.remove(m_model->filePath(index));
        });
    }

    void WorkspacePanel::Reveal()
    {
        m_dock->show();
        m_dock->raise();
    }

    void WorkspacePanel::RestoreFolder()
    {
        QSettings settings;
        if (!m_preferences.restoreFolder)
        {
            settings.remove(ActiveFolder);
            return;
        }
        const auto previous = settings.value(ActiveFolder).toString();
        if (QDir::isAbsolutePath(previous) && SelectFolder(previous))
        {
            // A migrated path may be a symlink. Don't recreate cleared history.
            if (const auto index = m_history.indexOf(previous); index >= 0 && previous != m_model->rootPath())
            {
                m_history[index] = m_model->rootPath();
                m_history.removeDuplicates();
                StoreHistory();
                RefreshHistory();
            }
        }
    }

    void WorkspacePanel::OpenFolder(const QString& path)
    {
        if (path.isEmpty() || !SelectFolder(path))
        {
            return;
        }
        const auto root = m_model->rootPath();
        m_history.removeAll(path);
        m_history.removeAll(root);
        m_history.prepend(root);
        StoreHistory();
        RefreshHistory();
        Reveal();
    }

    bool WorkspacePanel::SelectFolder(const QString& path)
    {
        const QString root = AccessibleRoot(path);
        if (root.isEmpty())
        {
            ShowError(path);
            return false;
        }

        if (!m_model || m_model->rootPath() != root || !m_tree->rootIndex().isValid())
        {
            auto* model = new QFileSystemModel(this);
            model->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
            model->setNameFilterDisables(false);
            model->setNameFilters({ "*.lua" });
            if (!model->setRootPath(root).isValid())
            {
                delete model;
                ShowError(path);
                return false;
            }
            SetModel(model);
        }
        m_error->hide();
        QSettings().setValue(ActiveFolder, root);
        return true;
    }

    void WorkspacePanel::ShowError(const QString& path)
    {
        m_failedPath = path;
        m_errorText->setText(tr("Folder unavailable\n%1\nCheck the drive and permissions.").arg(DisplayPath(path)));
        m_errorText->setToolTip(path.toHtmlEscaped());
        m_error->show();
        m_help->hide();
        Reveal();
    }

    void WorkspacePanel::CloseFolder()
    {
        QSettings().remove(ActiveFolder);
        m_error->hide();
        SetModel(nullptr);
        RefreshHistory();
        Reveal();
    }

    void WorkspacePanel::SetModel(QFileSystemModel* model)
    {
        SaveExpansion();
        // The tree owns its selection model, but Qt leaves it alive on a
        // model change. Release both it and the old filesystem watchers.
        QPointer<QItemSelectionModel> selection = m_tree->selectionModel();
        m_tree->setModel(model);
        if (selection && selection != m_tree->selectionModel())
        {
            delete selection;
        }
        delete m_model;
        m_model = model;
        m_expanded.clear();
        m_filter->ClearTextFilter();

        const auto root = model ? model->rootPath() : QString();
        if (model)
        {
            if (m_preferences.restoreExpansion)
            {
                const auto paths = QSettings().value(ExpansionKey(root)).toStringList();
                m_expanded = QSet<QString>(paths.begin(), paths.end());
            }
            connect(model, &QFileSystemModel::directoryLoaded, this, &WorkspacePanel::RestoreExpansion);
            m_tree->setRootIndex(model->index(root));
            for (int column = 1; column < model->columnCount(); ++column)
            {
                m_tree->hideColumn(column);
            }
        }

        m_name->setText(ActionText(FolderName(root)));
        m_name->setToolTip(root.toHtmlEscaped());
        m_close->setEnabled(model != nullptr);
        m_header->setVisible(model != nullptr);
        m_filter->setVisible(model != nullptr);
        m_tree->setVisible(model != nullptr);
        m_empty->setVisible(!model);
        emit FolderChanged(root);
    }

    void WorkspacePanel::SaveExpansion() const
    {
        if (m_model && m_preferences.restoreExpansion)
        {
            const auto key = ExpansionKey(m_model->rootPath());
            if (m_expanded.isEmpty())
            {
                QSettings().remove(key);
            }
            else
            {
                QSettings().setValue(key, m_expanded.values());
            }
        }
    }

    void WorkspacePanel::RestoreExpansion(const QString& directory)
    {
        // QFileSystemModel loads lazily. Expand only children of a directory
        // that the new tree actually loaded, never arbitrary paths from disk.
        if (m_expanded.isEmpty() || !m_preferences.restoreExpansion)
        {
            return;
        }
        const auto parent = m_model->index(directory);
        for (int row = 0; row < m_model->rowCount(parent); ++row)
        {
            const auto child = m_model->index(row, 0, parent);
            if (m_expanded.contains(m_model->filePath(child)))
            {
                m_tree->expand(child);
            }
        }
    }

    void WorkspacePanel::ApplyPreferences(const WorkspacePreferences& preferences, bool save)
    {
        m_preferences = preferences;
        if (save)
        {
            StoreHistory();
        }
        RefreshHistory();
    }

    void WorkspacePanel::StoreHistory()
    {
        // A preview via Apply can be cancelled. Only a saved limit should
        // permanently discard entries.
        m_history = m_history.mid(0, WorkspacePreferences::Load().recentLimit);
        QSettings().setValue(RecentFolders, m_history);
    }

    void WorkspacePanel::RefreshHistory()
    {
        m_switcher->clear();
        m_recent->clear();
        const auto entries = m_history.mid(0, m_preferences.recentLimit);
        for (const auto& path : entries)
        {
            const auto label = tr("%1 — %2").arg(FolderName(path), DisplayPath(path));
            auto* action = m_recent->addAction(ActionText(label), this, [this, path] { OpenFolder(path); });
            action->setMenuRole(QAction::NoRole);
            action->setData(path);
        }
        m_recent->addSeparator();
        auto* clear = m_recent->addAction(tr("Clear Recent Folders"), this, [this]
        {
            m_history.clear();
            StoreHistory();
            RefreshHistory();
        });
        clear->setObjectName("actionClearRecentFolders");
        m_switcher->addActions(m_recent->actions());
        m_recent->setEnabled(!entries.isEmpty());
        m_switcher->setEnabled(!entries.isEmpty());
        m_recentHeading->setVisible(!entries.isEmpty());
        m_help->setVisible(entries.isEmpty() && m_error->isHidden());
        for (int i = 0; i < m_rows.size(); ++i)
        {
            const auto& row = m_rows.at(i);
            const auto path = entries.value(i);
            row.button->setVisible(!path.isEmpty());
            row.name->setText(FolderName(path));
            row.path->setText(DisplayPath(path));
            row.button->setAccessibleName(DisplayPath(path));
            row.button->setToolTip(path.toHtmlEscaped());
        }
    }
}
