// SPDX-License-Identifier: Apache-2.0 OR MIT
#include <Source/LUA/LUAEditorBreakpointWidget.hxx>
#include <Source/LUA/LUAEditorMainWindow.hxx>
#include <Source/LUA/LUAEditorPlainTextEdit.hxx>
#include <Source/LUA/LUAEditorSettingsDialog.hxx>

#include <AzQtComponents/Components/FilteredSearchWidget.h>
#include <AzQtComponents/Components/WindowDecorationWrapper.h>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>
#include <QToolButton>
#include <QTreeView>

void openNativeMenu(QMenu* menu);

namespace
{
    void check(bool condition, const QString& message)
    {
        if (!condition)
        {
            fprintf(stderr, "Workspace test failed: %s\n", qPrintable(message));
            fflush(nullptr);
            std::_Exit(1);
        }
    }

    template<class T>
    T* child(QObject* parent, const char* name)
    {
        auto* result = parent->findChild<T*>(name);
        check(result, QString("Missing control %1").arg(name));
        return result;
    }

    void capture(QWidget* widget, const QString& name)
    {
        const auto path = qEnvironmentVariable("LUAIDE_SCREENSHOT");
        if (!path.isEmpty())
        {
            QApplication::processEvents();
            check(widget->grab().save(path + "-" + name + ".png"), "workspace capture");
        }
    }

    QAction* command(QMenu* menu, const QString& label)
    {
        for (auto* action : menu->actions())
        {
            if (action->text().remove('&') == label)
            {
                return action;
            }
        }
        check(false, "Missing command " + label);
        return nullptr;
    }
}

void verifyWorkspace(LUAEditor::LUAEditorMainWindow* window)
{
    const auto step = qEnvironmentVariable("LUAIDE_WORKSPACE_STEP");
    const auto home = QDir::home().canonicalPath();
    const auto loose = home + "/working dir/loose.lua";
    const auto project = home + "/one/Map";
    const auto second = home + "/two/Map";
    auto* dock = child<QDockWidget>(window, "luaFilesDockWidget");
    auto* tree = child<QTreeView>(dock, "m_assetBrowserTreeView");
    auto* filter = child<AzQtComponents::FilteredSearchWidget>(dock, "m_assetBrowserSearchWidget");
    auto* empty = child<QLabel>(dock, "noFolderOpen");
    auto* open = child<QAction>(window, "actionOpenFolder");
    auto* close = child<QAction>(window, "actionCloseFolder");
    auto* recent = child<QMenu>(window, "menuRecentFolders");
    auto* files = child<QMenu>(window, "menuOpenRecent");
    auto* name = child<QToolButton>(dock, "workspaceName");
    auto* options = child<QToolButton>(dock, "workspaceOptions")->menu();
    auto* error = child<QLabel>(dock, "workspaceError");
    auto* retry = child<QPushButton>(dock, "retryFolder");
    auto* runSettings = child<QAction>(window, "actionRunSettings");
    auto* version = child<QComboBox>(window, "luaVersion");
    // A clipped combo box still reports isVisible(). Check the real frame on
    // every launch, before any resize can cause the wrapper to repair the layout.
    auto* frame = window->window();
    if (auto* wrapper = qobject_cast<AzQtComponents::WindowDecorationWrapper*>(frame))
    {
        check(window->geometry() == wrapper->rect().marginsRemoved(wrapper->margins()),
            "editor is offset inside its title bar frame");
    }
    check(version->isVisible() && version->visibleRegion().contains(version->rect().center()) &&
        frame->rect().contains(QRect(version->mapTo(frame, QPoint()), version->size())),
        "Lua version selector is clipped on startup");
    auto model = [&] { return qobject_cast<QFileSystemModel*>(tree->model()); };
    auto history = [&]
    {
        QStringList paths;
        for (auto* item : recent->actions())
        {
            if (item->data().isValid())
            {
                paths.append(item->data().toString());
            }
        }
        check(recent->isEnabled() == !paths.isEmpty(), "Recent Folders availability");
        return paths;
    };
    auto noFolder = [&]
    {
        check(dock->isVisible() && empty->isVisible() && empty->text() == "No Folder Open", "empty panel");
        check(!tree->isVisible() && !filter->isVisible() && !name->isVisible() &&
            !tree->model() && dock->findChildren<QFileSystemModel*>().isEmpty(), "implicit folder model or filter");
        check(!close->isEnabled() && !runSettings->isEnabled(), "project commands without a project");
    };
    auto active = [&](const QString& root)
    {
        check(model() && model()->rootPath() == root && model()->filePath(tree->rootIndex()) == root,
            "wrong active folder, expected " + root);
        check(!empty->isVisible() && !error->isVisible(), "empty state or error remained visible");
        check(!filter->isHidden() && !tree->isHidden(), "browser hidden");
        check(!name->isHidden() && name->toolTip().contains(root), "workspace name or path " + name->toolTip());
        check(close->isEnabled() && runSettings->isEnabled(), "project commands disabled");
    };
    auto run = [&](const QString& expected)
    {
        auto* execute = child<QAction>(window, "action_execute");
        auto* output = child<QPlainTextEdit>(window, "scriptOutput");
        check(execute->isEnabled(), "Run disabled");
        execute->trigger();
        const bool done = QTest::qWaitFor([&] { return execute->isEnabled() && output->toPlainText().contains("Exited with code 0"); }, 4000);
        check(done && output->toPlainText().contains(expected), "unexpected script output " + output->toPlainText());
    };
    auto checkTab = [&]
    {
        auto* view = window->GetCurrentView();
        check(view && window->GetAllViews().size() == 1 && QString::fromUtf8(view->m_Info.m_assetId.c_str()) == loose,
            "loose script missing or extra tabs");
        return view;
    };
    auto expanded = [&]
    {
        check(QTest::qWaitFor([&]
        {
            return tree->isExpanded(model()->index(project + "/src")) && tree->isExpanded(model()->index(project + "/src/lib"));
        }, 2500), "nested expansion state was not restored");
    };
    auto settings = window->findChild<LUAEditor::LUAEditorSettingsDialog*>();
    auto* withoutFolder = child<QRadioButton>(settings, "startWithoutFolder");
    auto* restoreFolder = child<QRadioButton>(settings, "restoreFolder");
    auto* restoreFiles = child<QCheckBox>(settings, "restoreOpenFiles");
    auto* restoreExpansion = child<QCheckBox>(settings, "restoreExpansion");
    auto* limit = child<QSpinBox>(settings, "recentFolderLimit");

    if (step == "fresh")
    {
        noFolder();
        check(version->currentText() == "Lua 5.5", "initial version");
        check(history().isEmpty() && !files->isEnabled() && !error->isVisible(), "fresh history");
        auto* fileMenu = child<QMenu>(window, "menuFile");
        auto* openFile = child<QAction>(window, "actionOpen");
        const auto actions = fileMenu->actions();
        const auto first = actions.indexOf(openFile);
        check(first >= 0 && actions.value(first + 1) == open && actions.value(first + 2) == files->menuAction() &&
            actions.value(first + 3) == recent->menuAction() && actions.contains(close) && files->title() == "Recent Files" &&
            openFile->shortcut() == QKeySequence("Ctrl+O") && open->shortcut() == QKeySequence("Ctrl+Shift+O"), "File menu");
        capture(window, "fresh");
        QMimeData data;
        data.setUrls({ QUrl::fromLocalFile(loose) });
        QDropEvent drop(QPointF(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        window->dropEvent(&drop);
        check(QTest::qWaitFor([&] { return window->GetCurrentView() != nullptr; }, 2000), "file drop");
        checkTab();
        run("from working directory\t0");
        version->setCurrentText("Lua 5.3");
        noFolder();
        check(history().isEmpty() && !QSettings().contains("workspace/projectFolder"), "loose file adopted its parent");
    }
    else if (step == "switch")
    {
        noFolder();
        check(version->currentText() == "Lua 5.3", "loose file version was not restored");
        auto* view = checkTab();
        auto* gutter = view->findChild<LUAEditor::LUAEditorBreakpointWidget*>();
        auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
        view->SetCursorPosition(2, 0);
        child<QAction>(window, "action_togglebreak")->trigger();
        check(QTest::qWaitFor([&] { return gutter->HasBreakpoint(2); }, 2000), "breakpoint setup");
        const auto original = editor->toPlainText();
        editor->moveCursor(QTextCursor::Start);
        QTest::keyClicks(editor, "-- changed ");
        check(view->IsModified(), "modified tab setup");

        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        QTimer::singleShot(0, window, [&]
        {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            check(dialog && dialog->fileMode() == QFileDialog::Directory, "folder picker");
            dialog->setDirectory(project);
            static_cast<QDialog*>(dialog)->accept();
        });
        child<QPushButton>(dock, "openFolderButton")->click();
        active(project);
        check(version->currentText() == "Lua 5.5", "new folder inherited loose file version");
        version->setCurrentText("Lua 5.1");
        check(name->text() == "Map" && options->actions().contains(open) && options->actions().contains(close) &&
            command(options, "Recent Folders")->menu() == name->menu() && command(options, "Reveal in Finder") &&
            command(options, "Copy Folder Path"), "folder menu or title");
        QTimer::singleShot(0, window, [&]
        {
            auto* dialog = child<QDialog>(window, "runSettings");
            child<QLineEdit>(dialog, "runEntry")->setText("entry.lua");
            child<QLineEdit>(dialog, "runArguments")->setText("abc");
            child<QLineEdit>(dialog, "runWorkingDirectory")->setText("src");
            dialog->accept();
        });
        command(options, "Project Settings…")->trigger();
        run("project\tabc");
        filter->SetTextFilter("entry");
        QPointer<QFileSystemModel> previous(model());
        const auto before = history();
        QTimer::singleShot(0, window, []
        {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            check(dialog, "folder picker for cancel");
            dialog->reject();
        });
        open->trigger();
        check(model() == previous && history() == before && !error->isVisible(), "cancel changed the project");
        window->OpenFolder(second);
        capture(window, "failed-switch");
        check(error->isVisible() && retry->isVisible() && error->text().contains("~/two/Map"), "missing retry " + error->text());
        check(history() == before && model() == previous && filter->textFilter() == "entry", "failed switch displaced project");
        check(QDir().mkpath(second), "create second project");
        retry->click();
        active(second);
        check(version->currentText() == "Lua 5.5", "version leaked between folders named Map");
        version->setCurrentText("Lua 5.2");
        check(!previous && filter->textFilter().isEmpty() && !child<QAction>(window, "actionRestart")->isEnabled(),
            "old model, filter or restart survived the switch");
        check(history() == QStringList{ second, project } && recent->actions()[0]->text().contains("~/two/Map") &&
            recent->actions()[1]->text().contains("~/one/Map"), "ambiguous folder names");
        if (QApplication::platformName() == "cocoa")
        {
            QSignalSpy shown(recent, &QMenu::aboutToShow);
            openNativeMenu(child<QMenu>(window, "menuFile"));
            openNativeMenu(recent);
            check(shown.count() == 1, "native Recent Folders submenu");
        }
        name->menu()->actions()[1]->trigger();
        active(project);
        check(version->currentText() == "Lua 5.1", "folder version was not restored");
        const auto permissions = QFile::permissions(second);
        check(QFile::setPermissions(second, QFile::ExeOwner), "restrict folder permissions");
        recent->actions()[1]->trigger();
        check(QFile::setPermissions(second, permissions), "restore folder permissions");
        check(error->isVisible() && model()->rootPath() == project && history().first() == project,
            "unreadable recent folder displaced the current workspace");
        QMimeData data;
        data.setUrls({ QUrl::fromLocalFile(second), QUrl::fromLocalFile(home + "/alias") });
        QDragEnterEvent enter(QPointF(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(editor->viewport(), &enter);
        QDropEvent drop({}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(editor->viewport(), &drop);
        check(drop.isAccepted(), "folder drop on the editor");
        active(project);
        check(history() == QStringList{ project, second }, "symlink duplicate or incorrect MRU order");
        previous = model();
        close->trigger();
        noFolder();
        check(version->currentText() == "Lua 5.3", "closing the folder did not restore the loose file version");
        check(!previous && !QSettings().contains("workspace/projectFolder"), "closed workspace still active");
        check(checkTab() == view && view->IsModified() && editor->toPlainText() == "-- changed " + original &&
            gutter->HasBreakpoint(2) && editor->document()->isUndoAvailable(), "folder change damaged tab or breakpoint");
        editor->undo();
        check(editor->toPlainText() == original && !view->IsModified(), "undo after folder changes");
        run("from working directory\t0");

        for (int i = 0; i < 11; ++i)
        {
            const auto path = home + "/Maps/Project " + QString::number(i);
            check(QDir().mkpath(path), "create history fixture");
            window->OpenFolder(path);
        }
        check(history().size() == 10, "default history limit");
        window->OnSettings();
        check(restoreFolder->isChecked() && restoreFiles->isChecked() && restoreExpansion->isChecked() &&
            limit->value() == 10, "startup defaults");
        capture(settings, "settings");
        limit->setValue(2);
        child<QPushButton>(settings, "applyButton")->click();
        check(history().size() == 2, "previewing the recent folder limit");
        child<QPushButton>(settings, "cancelButton")->click();
        check(history().size() == 10 && limit->value() == 10, "cancel should undo preview");
        window->OnSettings();
        limit->setValue(0);
        child<QPushButton>(settings, "applyButton")->click();
        check(history().isEmpty(), "zero limit should hide folder history");
        settings->close();
        check(history().size() == 10 && limit->value() == 10, "closing Settings should undo preview");
        window->OnSettings();
        limit->setValue(6);
        child<QPushButton>(settings, "saveCloseButton")->click();
        window->OpenFolder(second);
        window->OpenFolder(project);
        close->trigger();
        noFolder();
        check(history().size() == 6 && history().front() == project && files->actions().first()->text() == loose,
            "configured history limit or Recent Files changed");
        QList<QPushButton*> rows;
        for (auto* row : dock->findChildren<QPushButton*>("recentFolder"))
        {
            if (row->isVisible())
            {
                rows.append(row);
            }
        }
        check(rows.size() == 5 && rows[0]->accessibleName() == "~/one/Map" && rows[1]->accessibleName() == "~/two/Map",
            "recent panel labels or row limit");
        capture(window, "recent");
        QTest::mouseClick(rows[0], Qt::LeftButton);
        active(project);
        tree->expand(model()->index(project + "/src"));
        tree->expand(model()->index(project + "/src/lib"));
        expanded();
        window->OpenFolder(second);
        check(version->currentText() == "Lua 5.2", "second folder version was not restored");
        run("from working directory\t0");
        window->OpenFolder(project);
        expanded();
        capture(window, "project");
        dock->close();
        check(dock->isHidden() && model() && close->isEnabled(), "hiding panel closed project");
        frame->setGeometry(frame->screen()->availableGeometry().adjusted(40, 80, -40, -60));
        QSettings().setValue("test/windowGeometry", frame->geometry());
    }
    else if (step == "restored")
    {
        check(frame->geometry() == QSettings().value("test/windowGeometry").toRect(),
            "window position or size was not restored");
        checkTab();
        active(project);
        check(version->currentText() == "Lua 5.1", "folder version was not restored on launch");
        version->setCurrentText("Lua 5.5");
        check(history().size() == 6 && history().first() == project, "history after launch");
        check(dock->isHidden(), "dock visibility was not preserved");
        dock->show();
        dock->raise();
        expanded();
        run("project\tabc");
        dock->hide();
    }
    else if (step == "unavailable")
    {
        noFolder();
        checkTab();
        check(error->isVisible() && error->text().contains("~/one/Map") && retry->isVisible() &&
            history().value(0) == project && QSettings().value("workspace/projectFolder").toString() == project,
            "missing folder was lost");
        capture(window, "unavailable");
        check(QDir().rename(home + "/offline", project), "reconnect fixture");
        retry->click();
        active(project);
        check(version->currentText() == "Lua 5.5", "resetting the project version was not preserved");
        expanded();
        const auto recentFiles = files->actions();
        command(recent, "Clear Recent Folders")->trigger();
        active(project);
        check(history().isEmpty() && files->actions() == recentFiles && files->isEnabled(), "clearing folder history");
    }
    else if (step == "cleared")
    {
        active(project);
        check(history().isEmpty() && files->isEnabled(), "restore repopulated cleared history");
        window->OpenFolder(second);
        close->trigger();
        noFolder();
        check(history() == QStringList{ second }, "close lost history");
    }
    else if (step == "closed")
    {
        noFolder();
        check(history() == QStringList{ second } && !error->isVisible(), "closed folder restored from history");
        window->OpenFolder(project);
        window->OnSettings();
        withoutFolder->click();
        restoreExpansion->setChecked(false);
        child<QPushButton>(settings, "saveCloseButton")->click();
    }
    else if (step == "no-restore")
    {
        noFolder();
        checkTab();
        check(!restoreFolder->isChecked() && !restoreExpansion->isChecked() && history().first() == project,
            "Start without a folder");
        window->OpenFolder(second);
        window->OnSettings();
        restoreFiles->setChecked(false);
        child<QPushButton>(settings, "saveCloseButton")->click();
    }
    else if (step == "explicit")
    {
        active(project);
        checkTab();
        check(dock->isVisible() && !restoreFolder->isChecked() && !restoreFiles->isChecked() &&
            !tree->isExpanded(model()->index(project + "/src")), "explicit launch with restoration off");
        window->OnSettings();
        restoreFolder->click();
        child<QPushButton>(settings, "saveCloseButton")->click();
    }
    else if (step == "no-tabs")
    {
        active(project);
        check(window->GetAllViews().empty() && !tree->isExpanded(model()->index(project + "/src")),
            "independent restoration preferences");
        run("project\tabc");

        // Simulate a version 5 profile that already saved a displaced editor.
        // Its geometry describes the content area, relative to the wrapper.
        const auto content = window->geometry();
        QWidget oldEditor(window);
        oldEditor.setGeometry(content.translated(0, version->height() * 2));
        auto saved = AZ::UserSettings::Find<LUAEditor::LUAEditorMainWindowSavedState>(
            AZ_CRC_CE("LUA EDITOR MAIN WINDOW STATE"), AZ::UserSettings::CT_LOCAL);
        check(saved && saved->m_hasFrameGeometry, "missing saved frame geometry");
        saved->Init(window->saveState(), oldEditor.saveGeometry());
        saved->m_hasFrameGeometry = false;
        window->RestoreWindowState();
        check(window->geometry() == content, "legacy profile displaced or resized the editor");
    }
    else
    {
        check(false, "unknown workspace step");
    }
}
