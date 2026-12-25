// Runs as a second executable linked with the unmodified LuaIDE entry point.
#include <AzCore/Debug/TraceMessageBus.h>
#include <AzToolsFramework/UI/LegacyFramework/Core/EditorFrameworkAPI.h>
#include <Source/LUA/LUAEditorContextMessages.h>
#include <Source/LUA/LUAEditorBreakpointWidget.hxx>
#include <Source/LUA/LUAEditorFindResults.hxx>
#include <Source/LUA/LUAEditorMainWindow.hxx>
#include <Source/LUA/LUAEditorPlainTextEdit.hxx>
#include <Source/LUA/LUAEditorStyleMessages.h>

#include <Source/LUA/LUAEditorSettingsDialog.hxx>
#include <Source/LUA/DebugAttachmentButton.hxx>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDropEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTableWidget>
#include <QTreeView>
#include <QTextBlock>
#include <QTextOption>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHelpEvent>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QWidgetAction>
#include <algorithm>

void openNativeMenu(QMenu* menu);
void pressNativeCommandW(QWidget* window);
void verifyWorkspace(LUAEditor::LUAEditorMainWindow* window);

namespace
{
    [[noreturn]] void fail(const char* reason)
    {
        fprintf(stderr, "GUI test failed: %s\n", reason);
        fflush(nullptr);
        std::_Exit(1);
    }

    void verifyDebug(LUAEditor::LUAEditorMainWindow* window);

    void verifyCompletions(LUAEditor::LUAEditorPlainTextEdit* editor)
    {
        auto* completer = editor ? editor->findChild<QCompleter*>() : nullptr;
        if (!completer)
        {
            fail("editor completer missing");
        }
        const auto previous = completer->completionPrefix();
        for (const auto& name : QStringList{ "function", "print", "math.sqrt", "utf8.len" })
        {
            completer->setCompletionPrefix(name.chopped(1));
            if (completer->currentCompletion() != name.section('.', -1))
            {
                fail(qPrintable("missing completion for " + name));
            }
        }
        completer->setCompletionPrefix(previous);
    }

    struct AssertHandler : AZ::Debug::TraceMessageBus::Handler
    {
        bool OnPreAssert(const char*, int, const char*, const char* message) override
        {
            fail(message);
        }
    };

    // The IPC listener polls every 10 ms. Leave a main-thread application
    // request open across several polls to catch off-thread use of this bus.
    void verifyApplicationBus()
    {
        AssertHandler handler;
        handler.BusConnect();
        LegacyFramework::FrameworkApplicationMessages::Bus::Broadcast(
            [](LegacyFramework::FrameworkApplicationMessages* app)
            {
                if (!app->IsPrimary())
                {
                    fail("expected an isolated primary LuaIDE instance");
                }
                QTest::qSleep(60);
            });
        handler.BusDisconnect();
    }

    void verifyDebugMenu(QMenu* menu, bool connected)
    {
        if (!menu)
        {
            fail("Debug menu missing");
        }
        QSignalSpy shown(menu, &QMenu::aboutToShow);
        QSignalSpy hidden(menu, &QMenu::aboutToHide);
        for (int i = 0; i < 2; ++i)
        {
            if (QApplication::platformName() == "cocoa")
            {
                openNativeMenu(menu);
            }
            else
            {
                // The offscreen plugin cannot grab the keyboard for a popup.
                menu->setAttribute(Qt::WA_DontShowOnScreen);
                menu->popup(QPoint(100, 100));
                menu->close();
                menu->setAttribute(Qt::WA_DontShowOnScreen, false);
            }
        }
        if (shown.count() != 2 || hidden.count() != 2)
        {
            fail("Debug menu did not open and close twice");
        }
        auto checkCommand = [menu](const char* name, bool enabled)
        {
            auto* item = menu->findChild<QAction*>(name);
            if (!item || !menu->actions().contains(item) || qobject_cast<QWidgetAction*>(item) ||
                item->text().isEmpty() || item->isEnabled() != enabled)
            {
                fail(name);
            }
        };
        checkCommand("actionDebugTarget", true);
        checkCommand("actionDebugContext", connected);
        checkCommand("actionDebugAttachment", connected);
    }

    QAction* checkWhitespace(LUAEditor::LUAEditorMainWindow* window, bool visible)
    {
        auto* menu = window->findChild<QMenu*>("menuView");
        auto* action = window->findChild<QAction*>("actionShowWhitespace");
        if (!menu || !action || !menu->actions().contains(action) || !action->isCheckable() ||
            action->isChecked() != visible)
        {
            fail("View > Show Whitespace is missing or has the wrong check state");
        }
        for (auto* view : window->GetAllViews())
        {
            auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
            if (!editor || editor->document()->defaultTextOption().flags().testFlag(QTextOption::ShowTabsAndSpaces) != visible ||
                view->IsModified())
            {
                fail("whitespace display is out of sync or marked a clean tab as modified");
            }
        }
        return action;
    }

    void chooseFile(QFileDialog* dialog, const QString& path)
    {
        const QFileInfo file(path);
        dialog->setDirectory(file.absolutePath());
        auto* fileName = dialog->findChild<QLineEdit*>("fileNameEdit");
        if (!fileName)
        {
            fail("file dialog filename field missing");
        }
        fileName->setText(file.fileName());
        static_cast<QDialog*>(dialog)->accept();
    }

    void verifyOpenDialog(LUAEditor::LUAEditorMainWindow* window)
    {
        const auto project = qEnvironmentVariable("LUAIDE_TEST_PROJECT");
        auto checkProject = [&]
        {
            auto* tree = window->findChild<QTreeView*>("m_assetBrowserTreeView");
            auto* model = qobject_cast<QFileSystemModel*>(tree->model());
            if (project.isEmpty() ? model != nullptr : !model || model->rootPath() != QDir(project).canonicalPath())
            {
                fail("unexpected workspace before or after opening a file");
            }
            auto* history = window->findChild<QMenu*>("menuRecentFolders");
            if (project.isEmpty() ? history->isEnabled() :
                !history->isEnabled() || history->actions().first()->data().toString() != QDir(project).canonicalPath())
            {
                fail("unexpected project history after migration or opening a file");
            }
        };
        checkProject();
        const auto recent = qEnvironmentVariable("LUAIDE_TEST_RECENT");
        if (!recent.isEmpty())
        {
            const auto actions = window->findChild<QMenu*>("menuOpenRecent")->actions();
            auto entry = std::ranges::find(actions, QFileInfo(recent).canonicalFilePath(), &QAction::text);
            if (entry == actions.end())
            {
                fail("script missing from Recent Files");
            }
            (*entry)->trigger();
        }

        // Use the Qt dialog so the same test can drive it on Cocoa and offscreen.
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        const auto script = qEnvironmentVariable("LUAIDE_TEST_SCRIPT");
        const auto expected = qEnvironmentVariable("LUAIDE_TEST_OPEN_DIR");
        QTimer::singleShot(0, window, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!dialog)
            {
                fail("Open Lua Script dialog missing");
            }
            const auto folder = dialog->directory().canonicalPath();
            if (folder != QDir(expected).canonicalPath())
            {
                fail(qPrintable("File > Open started in " + folder + ", expected " + expected));
            }
            if (script.isEmpty())
            {
                dialog->reject();
                return;
            }
            chooseFile(dialog, script);
        });
        window->OnFileMenuOpen();
        if (!script.isEmpty() && !QTest::qWaitFor([&] {
            auto* view = window->GetCurrentView();
            return view && QString::fromUtf8(view->m_Info.m_assetId.c_str()) == QFileInfo(script).canonicalFilePath();
        }, 2000))
        {
            fail("File > Open did not open the selected script");
        }
        checkProject();
    }

    void respondToSavePrompt(QTimer& timer, QWidget* window, const char* button)
    {
        QObject::connect(&timer, &QTimer::timeout, &timer, [&timer, window, button] {
            auto* dialog = window->findChild<QDialog*>("SaveChangesDialog");
            if (dialog && dialog->isVisible())
            {
                timer.stop();
                dialog->findChild<QPushButton*>(button)->click();
            }
        });
        timer.start(10);
    }

    void verifyReadOnlySaveAs(LUAEditor::LUAEditorMainWindow* window, const QString& path)
    {
        auto* view = window->GetCurrentView();
        auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
        auto* save = window->findChild<QAction*>("actionSave");
        auto changePermissions = [&](QFileDevice::Permissions permissions) {
            if (!QFile::setPermissions(path, permissions))
            {
                fail("cannot change fixture permissions");
            }
            LegacyFramework::CoreMessageBus::Broadcast(&LegacyFramework::CoreMessageBus::Events::ApplicationActivated);
        };

        const QByteArray original = editor->toPlainText().toUtf8();
        changePermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        if (view->IsReadOnly() || !save->isEnabled() || view->IsModified())
        {
            fail("returning to the IDE did not refresh local file permissions");
        }
        editor->moveCursor(QTextCursor::Start);
        QTest::keyClicks(editor, "-- unsaved ");
        changePermissions(QFileDevice::ReadOwner);
        if (!view->IsReadOnly() || save->isEnabled() || !view->IsModified())
        {
            fail("read-only transition lost unsaved edits");
        }

        QTimer cancelSave;
        respondToSavePrompt(cancelSave, window, "CancelButton");
        const bool closed = view->luaDockWidget()->close();
        if (cancelSave.isActive())
        {
            fail("closing a modified read-only file skipped the save prompt");
        }
        if (closed || window->GetCurrentView() != view || !view->luaDockWidget()->isVisible() || !view->IsModified())
        {
            fail("Cancel did not keep the modified read-only tab open");
        }

        QApplication::setActiveWindow(window->window());
        editor->setFocus();
        cancelSave.start();
        QTest::keyClick(editor, Qt::Key_W, Qt::ControlModifier);
        if (cancelSave.isActive() || window->GetCurrentView() != view || !view->IsModified() ||
            !editor->toPlainText().startsWith("-- unsaved "))
        {
            fail("Command+W skipped the save prompt or lost edits on Cancel");
        }

        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        QFile copy(QFileInfo(path).absolutePath() + "/editable.lua");
        QTimer::singleShot(0, window, [&] {
            auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!dialog || dialog->acceptMode() != QFileDialog::AcceptSave)
            {
                fail("Save As dialog missing for read-only script");
            }
            chooseFile(dialog, copy.fileName());
        });
        window->findChild<QAction*>("actionSaveAs")->trigger();
        QFile source(path);
        if (!QTest::qWaitFor([&] {
            auto* current = window->GetCurrentView();
            return current && QString::fromUtf8(current->m_Info.m_assetId.c_str()) == copy.fileName() &&
                !current->IsReadOnly() && save->isEnabled();
        }, 2000))
        {
            fail("Save As did not activate the editable copy");
        }
        if (!copy.open(QFile::ReadOnly) || copy.readAll() != "-- unsaved " + original)
        {
            fail("Save As did not preserve edits in the copy");
        }
        if (!source.open(QFile::ReadOnly) || source.readAll() != original || QFileInfo(path).isWritable())
        {
            fail("Save As changed the original script or its permissions");
        }

        // A local change on disk should still honor Auto Reload Unmodified Files.
        auto* reload = window->findChild<QAction*>("actionAutoReloadUnmodifiedFiles");
        if (!reload->isChecked())
        {
            reload->trigger();
        }
        copy.close();
        const QByteArray external = "-- changed on disk\n";
        if (!copy.open(QFile::WriteOnly) || copy.write(external) != external.size() || !copy.flush() ||
            !copy.setFileTime(QDateTime::currentDateTime().addSecs(-60), QFileDevice::FileModificationTime))
        {
            fail("unable to update the copy on disk");
        }
        copy.close();
        LegacyFramework::CoreMessageBus::Broadcast(&LegacyFramework::CoreMessageBus::Events::ApplicationActivated);
        auto* current = window->GetCurrentView();
        if (!QTest::qWaitFor([&] { return current->GetText().toUtf8() == external; }, 2000) || current->IsModified())
        {
            fail("auto reload did not refresh the unmodified copy");
        }
    }

    void verifyCloseTabs(LUAEditor::LUAEditorMainWindow* window, const QString& path)
    {
        using namespace LUAEditor;
        AssertHandler handler;
        handler.BusConnect();
        QApplication::setActiveWindow(window->window());
        auto* first = window->GetCurrentView();
        window->OpenFile(QFileInfo(path).absolutePath() + "/scripts/hello.lua");
        if (!QTest::qWaitFor([&] { return window->GetAllViews().size() == 2 &&
                window->GetCurrentView() && window->GetCurrentView() != first; }, 2000))
        {
            fail("second writable tab missing");
        }

        auto* close = window->findChild<QAction*>("actionClose");
        auto closeFocusedTab = [&](bool shortcut)
        {
            QPointer<LUAViewWidget> closing = window->GetCurrentView();
            auto* text = closing ? closing->findChild<LUAEditorPlainTextEdit*>() : nullptr;
            if (!text || text->isReadOnly() || !text->hasFocus() || !close || !close->isEnabled())
            {
                fail("expected a focused writable editor before close");
            }

            // Normal keyboard input initializes the completion popup. Its
            // destruction can cause a final focus change during tab deletion.
            QTest::keyClick(text, Qt::Key_Right);
            if (!shortcut)
            {
                close->trigger();
            }
            else if (QApplication::platformName() == "cocoa")
            {
                pressNativeCommandW(window->window());
            }
            else
            {
                QTest::keyClick(text, Qt::Key_W, Qt::ControlModifier);
            }

            // Removing the tab from the document map precedes Qt's deleteLater.
            if (!QTest::qWaitFor([&] { return closing.isNull(); }, 2000) || !window->isVisible())
            {
                fail("expected only the closing tab to be destroyed");
            }
        };

        closeFocusedTab(true);
        if (!QTest::qWaitFor([&] { return window->GetCurrentView() == first && window->GetAllViews().size() == 1; }, 2000))
        {
            fail("Command+W did not return to the remaining editor");
        }

        QTest::keyClicks(first->findChild<LUAEditorPlainTextEdit*>(), "-- edited ");
        const QString edited = first->GetText();
        QTimer save;
        respondToSavePrompt(save, window, "SaveButton");
        closeFocusedTab(true);
        if (save.isActive() || close->isEnabled() || window->GetCurrentView() || !window->GetAllViews().empty())
        {
            fail("closing the last tab did not prompt for changes and leave an empty editor window");
        }
        window->OpenFile(path);
        if (!QTest::qWaitFor([&] { return window->GetCurrentView() && window->GetCurrentView()->GetText() == edited; }, 2000))
        {
            fail("reopening the script after Command+W and Save did not restore its edits");
        }
        closeFocusedTab(false);
        handler.BusDisconnect();
    }

    void verify()
    {
        using namespace LUAEditor;
        LUAEditor::LUAEditorMainWindow* window = nullptr;
        for (auto* widget : QApplication::allWidgets())
        {
            if (widget->isVisible() && qobject_cast<LUAEditor::LUAEditorMainWindow*>(widget))
            {
                fprintf(stderr, "Visible: %s %s\n", widget->metaObject()->className(), qPrintable(widget->windowTitle()));
                if (auto* main = qobject_cast<LUAEditor::LUAEditorMainWindow*>(widget))
                {
                    window = main;
                }
            }
        }
        if (!window || window->findChildren<QDockWidget*>().size() < 5)
        {
            fail("main window or docks missing");
        }
        auto* viewMenu = window->findChild<QMenu*>("menuView");
        auto* browser = window->findChild<QDockWidget*>("luaFilesDockWidget");
        if (!viewMenu || !browser || !viewMenu->actions().contains(browser->toggleViewAction()))
        {
            fail("Lua Files is missing from the View menu");
        }
        if (window->findChild<QDockWidget*>("classReferenceDockWidget") ||
            std::ranges::any_of(viewMenu->actions(), [](const QAction* action) { return action->text() == "Classes Reference"; }))
        {
            fail("standalone editor still exposes the O3DE class reference");
        }
        if (window->findChild<QMenu*>("menuSource_Control") || window->findChild<QToolBar*>("sourceControlToolBar") ||
            window->findChild<QAction*>("actionCheckOut") || QFile::exists(":/general/edit_checkout"))
        {
            fail("standalone editor still exposes file checkout controls");
        }
        if (!QFile::exists(":/general/hex_lua_icon") || !QFile::exists(":/styles/style_dark.qss"))
        {
            fail("resource collection missing");
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "workspace")
        {
            verifyWorkspace(window);
            window->close();
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "folders")
        {
            verifyOpenDialog(window);
            window->close();
            return;
        }
        const QString path = qEnvironmentVariable("LUAIDE_TEST_SCRIPT");
        QFile script(path);
        if (!script.open(QFile::ReadOnly))
        {
            fail("cannot open test fixture");
        }
        const auto source = QString::fromUtf8(script.readAll());
        const auto screenshot = qEnvironmentVariable("LUAIDE_SCREENSHOT");
        if (!screenshot.isEmpty() && !window->grab().save(screenshot))
        {
            fail("could not save window capture");
        }
        auto* editor = window->findChild<LUAEditorPlainTextEdit*>("m_luaTextEdit");
        if (!editor || editor->toPlainText() != source || editor->isReadOnly())
        {
            fail("original text control failed to open a writable document");
        }
        auto* view = window->GetCurrentView();
        if (!view || !view->isVisible() || !view->findChild<QWidget*>("m_breakpoints") ||
            !view->findChild<QWidget*>("m_folding"))
        {
            fail("active document or gutters missing");
        }

        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "close")
        {
            verifyCloseTabs(window, path);
            window->close();
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") != "editor")
        {
            verifyDebug(window);
            window->close();
            return;
        }
        verifyApplicationBus();
        // The test process can launch in the background. Set Qt's active
        // window before opening the menu so the test starts with editor focus.
        if (!window->isActiveWindow())
        {
            QApplication::setActiveWindow(window->window());
        }
        editor->setFocus();
        verifyDebugMenu(window->findChild<QMenu*>("menuDebug"), false);
        if (!editor->hasFocus())
        {
            fail("Debug menu took keyboard focus from the editor");
        }
        if (editor->palette().text().color().rgb() != SyntaxStyleSettings{}.GetTextColor().rgb())
        {
            fail("text caret does not use the Lua editor's default text color");
        }
        if (editor->cursorRect().width() < 2)
        {
            fail("text caret is narrower than two logical pixels");
        }
        auto* doc = editor->document();
        auto* whitespace = checkWhitespace(window, false);
        whitespace->trigger();
        checkWhitespace(window, true);
        if (editor->toPlainText() != source || doc->isUndoAvailable())
        {
            fail("showing whitespace changed the text or added an undo step");
        }
        if (doc->findBlockByNumber(1).layout()->formats().size() < 2)
        {
            fail("syntax highlighting missing");
        }
        verifyCompletions(editor);

        window->OnEditMenuFoldAll();
        if (doc->findBlockByNumber(2).isVisible())
        {
            fail("fold did not hide function body");
        }
        window->OnEditMenuUnfoldAll();
        if (!doc->findBlockByNumber(2).isVisible())
        {
            fail("unfold failed");
        }
        view->SetCursorPosition(3, 0);
        const BreakpointMap* points = nullptr;
        LUABreakpointRequestMessages::Bus::BroadcastResult(points, &LUABreakpointRequestMessages::RequestBreakpoints);
        window->OnDebugToggleBreakpoint();
        auto* gutter = view->findChild<LUAEditorBreakpointWidget*>();
        if (!points || points->size() != 1 || points->begin()->second.m_documentLine != 3 ||
            !gutter || !QTest::qWaitFor([gutter] { return gutter->HasBreakpoint(3); }, 1000))
        {
            fail("breakpoint location mismatch");
        }
        window->OnDebugToggleBreakpoint();
        if (!points->empty() || !QTest::qWaitFor([gutter] { return !gutter->HasBreakpoint(3); }, 1000))
        {
            fail("breakpoint removal failed");
        }

        auto cursor = editor->textCursor();
        cursor.movePosition(QTextCursor::Start);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        editor->setTextCursor(cursor);
        QTest::keyClick(editor, Qt::Key_Tab);
        if (!doc->firstBlock().text().startsWith('\t'))
        {
            fail("tab indentation failed");
        }
        QTest::keyClick(editor, Qt::Key_Backtab);
        if (editor->toPlainText() != source)
        {
            fail("unindent failed");
        }
        editor->moveCursor(QTextCursor::End);
        editor->insertPlainText("-- edited");
        window->OnEditMenuUndo();
        if (editor->toPlainText() != source)
        {
            fail("undo failed");
        }
        window->OnEditMenuRedo();
        if (!editor->toPlainText().endsWith("-- edited"))
        {
            fail("redo failed");
        }
        window->OnEditMenuUndo();

        editor->moveCursor(QTextCursor::Start);
        window->OnEditMenuReplace();
        auto* find = window->findChild<QLineEdit*>("txtFind");
        auto* replace = window->findChild<QLineEdit*>("txtReplaceWith");
        if (!find || !replace)
        {
            fail("replace dialog missing");
        }
        find->setText("message");
        replace->setText("greeting");
        window->findChild<QPushButton*>("findNextButton")->click();
        if (editor->textCursor().selectedText() != "message")
        {
            fail("find failed");
        }
        window->findChild<QPushButton*>("replaceButton")->click();
        find->window()->hide();
        if (!editor->toPlainText().contains("greeting"))
        {
            fail("replace failed");
        }
        window->OnFileMenuSave();
        script.seek(0);
        if (!script.readAll().contains("greeting") || view->IsModified())
        {
            fail("save failed");
        }

        window->OnSettings();
        auto* preferences = window->findChild<LUAEditor::LUAEditorSettingsDialog*>();
        if (!preferences || !preferences->isVisible() || preferences->findChildren<QLineEdit*>().empty())
        {
            fail("reflected preferences missing");
        }
        preferences->findChild<QPushButton*>("cancelButton")->click();
        QString second = path + ".second.lua";
        if (!QFile::copy(path, second) || !QFile::setPermissions(second, QFileDevice::ReadOwner))
        {
            fail("unable to create read-only fixture");
        }
        auto* tree = window->findChild<QTreeView*>("m_assetBrowserTreeView");
        auto* model = tree ? qobject_cast<QFileSystemModel*>(tree->model()) : nullptr;
        if (!model || !window->findChild<QAction*>("actionOpenFolder"))
        {
            fail("folder browser missing");
        }
        const auto folder = QFileInfo(path).canonicalPath();
        if (model->rootPath() != folder + "/scripts" || window->GetAllViews().size() != 1)
        {
            fail("command-line project folder");
        }
        browser->hide();
        QMimeData data;
        data.setUrls({ QUrl::fromLocalFile(folder) });
        QDropEvent drop(QPointF(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QPointer<QFileSystemModel> previousModel(model);
        window->dropEvent(&drop);
        model = qobject_cast<QFileSystemModel*>(tree->model());
        if (!drop.isAccepted() || previousModel || !model || model->rootPath() != folder ||
            !browser->isVisible() || window->GetAllViews().size() != 1)
        {
            fail("dropped folder did not reveal the Lua browser");
        }
        QModelIndex entry;
        const auto expected = QFileInfo(second).canonicalFilePath();
        if (!QTest::qWaitFor([&] {
            for (int i = 0; i < model->rowCount(tree->rootIndex()); ++i)
            {
                auto child = model->index(i, 0, tree->rootIndex());
                if (model->fileInfo(child).canonicalFilePath() == expected)
                {
                    entry = child;
                    return true;
                }
            }
            return false;
        }, 4000))
        {
            fail("new Lua file missing from folder browser");
        }
        tree->doubleClicked(entry);
        if (!QTest::qWaitFor([&] {
            auto* current = window->GetCurrentView();
            return window->GetAllViews().size() == 2 && current && current != view &&
                QString::fromUtf8(current->m_Info.m_assetId.c_str()) == expected;
        }, 2000))
        {
            fail("multiple documents or focus failed");
        }
        checkWhitespace(window, true);
        whitespace->trigger();
        checkWhitespace(window, false);
        auto* locked = window->GetCurrentView();
        auto* lockedEditor = locked->findChild<LUAEditorPlainTextEdit*>();
        auto* save = window->findChild<QAction*>("actionSave");
        auto* saveAs = window->findChild<QAction*>("actionSaveAs");
        if (!lockedEditor->isReadOnly() || !locked->luaDockWidget()->windowTitle().contains("Read only") ||
            save->isEnabled() || !saveAs->isEnabled())
        {
            fail("read-only script has incorrect edit or save permissions");
        }
        const QString original = lockedEditor->toPlainText();
        lockedEditor->selectAll();
        QTest::keyClick(lockedEditor, Qt::Key_Tab);
        QTest::keyClick(lockedEditor, Qt::Key_X);
        window->OnCommentSelectedBlock();
        window->OnEditMenuCut();
        if (locked->IsModified() || lockedEditor->toPlainText() != original || QFileInfo(second).isWritable())
        {
            fail("editing a read-only script changed its text or permissions");
        }
        // Replace All must skip the locked tab and still update the writable one.
        window->OnEditMenuReplaceInAllOpen();
        auto* scope = window->findChild<QComboBox*>("searchWhereComboBox");
        scope->setCurrentIndex(1);
        find->setText("greeting");
        replace->setText("welcome");
        window->findChild<QPushButton*>("replaceAllButton")->click();
        auto* cancel = find->window()->findChild<QPushButton*>("cancelButton");
        if (!QTest::qWaitFor([&] { return !cancel->isEnabled(); }, 2000) ||
            !editor->toPlainText().contains("welcome") || lockedEditor->toPlainText() != original ||
            locked->IsModified() || QFileInfo(second).isWritable())
        {
            fail("Replace All did not respect read-only files");
        }
        editor->undo();
        find->window()->hide();

        // Both tabs have one matching line. Results use the full document
        // path and must still navigate correctly if its tab was closed.
        window->OnEditMenuFind();
        auto* search = window->findChild<QPushButton*>("findAllButton");
        auto* results = window->GetFindResultsWidget(0);
        auto* matches = results->Document();
        auto findAll = [&](int index, int files) {
            scope->setCurrentIndex(index);
            search->click();
            if (!QTest::qWaitFor([&] { return matches->blockCount() > 1; }, 2500)
                || matches->blockCount() != 1 + 2 * files || !matches->toPlainText().contains(expected + "\""))
            {
                fprintf(stderr, "Results: %s\n", qPrintable(matches->toPlainText()));
                fail("Find All scope or document names");
            }
        };
        find->setText("greeting");
        findAll(0, 1);
        findAll(1, 2);
        window->findChild<QCheckBox*>("regularExpressionCheckBox")->setChecked(true);
        find->setText("(?=greeting)");
        findAll(0, 1);
        find->window()->hide();
        QApplication::setActiveWindow(window->window());
        lockedEditor->setFocus();
        QTest::keyClick(lockedEditor, Qt::Key_W, Qt::ControlModifier);
        if (!QTest::qWaitFor([&] {
            const auto tabs = window->GetAllViews();
            return tabs.size() == 1 && tabs.front() == view && window->isVisible();
        }, 1500))
        {
            fail("Command+W did not close only the active editor tab");
        }
        auto* hit = static_cast<LUAEditor::FindResultsBlockInfo*>(matches->findBlockByNumber(2).userData());
        if (!hit)
        {
            fail("missing search result");
        }
        results->ResultSelected(*hit);
        if (!QTest::qWaitFor([&] {
            auto* current = window->GetCurrentView();
            int line = 0, column = 0;
            if (current)
            {
                current->GetCursorPosition(line, column);
            }
            return current && QString::fromUtf8(current->m_Info.m_assetId.c_str()) == expected
                && line == 3 && column == 10;
        }, 2500))
        {
            fail("find result did not reopen the target at the match");
        }
        verifyReadOnlySaveAs(window, expected);

        // Forward a relative file from a second real instance using the
        // original shared-memory IPC while the main event loop is active.
        QProcess sender;
        sender.setWorkingDirectory(folder + "/scripts");
        sender.start(QCoreApplication::applicationFilePath(), { "program.lua" });
        if (!QTest::qWaitFor([&] { return sender.state() == QProcess::NotRunning; }, 5000)
            || sender.exitStatus() != QProcess::NormalExit || sender.exitCode() != 0
            || !QTest::qWaitFor([&] {
                auto* current = window->GetCurrentView();
                return current && QString::fromUtf8(current->m_Info.m_assetId.c_str()) == folder + "/scripts/program.lua";
            }, 3000))
        {
            fprintf(stderr, "%s\n%s\n", sender.readAllStandardOutput().constData(), sender.readAllStandardError().constData());
            fail("opening a file from a second instance");
        }
        fprintf(stderr, "Verified IPC, original editor, docks, file IO, read-only handling, highlighting, completion, folding, "
            "breakpoints, indentation, undo, redo, find, replace, settings, folder opening and multiple documents\n");
        window->close();
    }

    void schedule()
    {
        auto* dialogs = new QTimer(QCoreApplication::instance());
        QObject::connect(dialogs, &QTimer::timeout, []{
            for (auto* widget : QApplication::topLevelWidgets())
            {
                if (auto* box = qobject_cast<QMessageBox*>(widget); box && box->isVisible())
                {
                    fail(qPrintable(box->text()));
                }
            }
        });
        dialogs->start(200);
        QTimer::singleShot(800, QCoreApplication::instance(), verify);
        QTimer::singleShot(50000, QCoreApplication::instance(), [] { fail("timeout"); });
    }
}
Q_COREAPP_STARTUP_FUNCTION(schedule)

namespace
{
    void verifyDebug(LUAEditor::LUAEditorMainWindow* window)
    {
        auto* output = window->findChild<QPlainTextEdit*>("scriptOutput");
        auto* view = window->GetCurrentView();
        auto* gutter = view->findChild<LUAEditor::LUAEditorBreakpointWidget*>();
        auto* stack = window->findChild<QTableWidget*>("stackTableView");
        if (!stack || stack->columnCount() != 3 || stack->model()->headerData(1, Qt::Horizontal) != "Function")
        {
            fail("Stack is missing the Function column between Line and Script");
        }
        auto* locals = window->findChild<QTreeView*>("localsTreeView");
        auto* watches = window->findChild<QTreeView*>("watchTreeView");
        for (auto* name : { "stackDockWidget", "localsDockWidget", "watchDockWidget" })
        {
            window->findChild<QDockWidget*>(name)->show();
        }
        auto action = [&](const char* name) {
            auto* item = window->findChild<QAction*>(name);
            if (!item)
            {
                fail(name);
            }
            return item;
        };
        auto trigger = [&](const char* name) {
            fprintf(stderr, "Trigger %s\n", name);
            if (!action(name)->isEnabled())
            {
                fail(name);
            }
            action(name)->trigger();
        };
        auto wait = [&](auto condition, const char* reason) {
            if (!QTest::qWaitFor(condition, 6000))
            {
                fprintf(stderr, "Runner output:\n%s\nCurrent line %d\n", qPrintable(output->toPlainText()), gutter->CurrentlyExecutingLine());
                fail(reason);
            }
        };
        auto script = QFileInfo(qEnvironmentVariable("LUAIDE_TEST_SCRIPT")).canonicalFilePath();
        auto findValue = [](QTreeView* tree, const QString& name, const QModelIndex& parent = {}) {
            auto* model = tree->model();
            for (int i = 0; i < model->rowCount(parent); ++i)
            {
                if (model->index(i, 0, parent).data().toString() == name)
                {
                    return model->index(i, 1, parent);
                }
            }
            return QModelIndex{};
        };
        auto expectValue = [&](QTreeView* tree, const QString& name, const QString& expected) {
            wait([&] { return findValue(tree, name).data().toString() == expected; }, qPrintable(name + " != " + expected));
        };
        auto expectNumber = [&](QTreeView* tree, const QString& name, double expected) {
            wait([&] {
                bool numeric = false;
                return findValue(tree, name).data().toDouble(&numeric) == expected && numeric;
            }, qPrintable(name + " != " + QString::number(expected)));
        };
        auto watch = [&](const QString& name) {
            auto* model = watches->model();
            if (!model->setData(findValue(watches, "<new watch>").siblingAtColumn(0), name))
            {
                fail("could not add watch");
            }
        };
        auto expectTable = [&](QTreeView* tree, const QString& name) {
            expectValue(tree, name, "{...}");
            auto index = findValue(tree, name).siblingAtColumn(0);
            tree->expand(index);
            if (!tree->isExpanded(index) || findValue(tree, "name", index).data().toString() != "LuaIDE")
            {
                fail("table expansion or name field");
            }
        };
        auto frame = [&](int row, int line, const QString& function) {
            auto* model = stack->model();
            const auto file = model->index(row, 2);
            return model->index(row, 0).data().toInt() == line &&
                (function.isEmpty() || model->index(row, 1).data() == function) &&
                file.data() == QFileInfo(script).fileName() && file.data(Qt::ToolTipRole) == script;
        };
        auto focus = [&](const QString& file) {
            script = file;
            wait([&] {
                view = window->GetCurrentView();
                return view && QString::fromUtf8(view->m_Info.m_assetId.c_str()) == script;
            }, qPrintable("could not focus " + file));
            gutter = view->findChild<LUAEditor::LUAEditorBreakpointWidget*>();
        };
        auto toggle = [&](int line) {
            view->SetCursorPosition(line, 0);
            const bool previous = gutter->HasBreakpoint(line);
            trigger("action_togglebreak");
            wait([&] { return gutter->HasBreakpoint(line) != previous; }, "breakpoint was not toggled");
        };
        auto pause = [&](int line, const QString& function = {}) {
            wait([&] { return action("action_stepin")->isEnabled() && gutter->CurrentlyExecutingLine() == line; },
                "debugger did not pause at expected line");
            wait([&] { return frame(0, line, function); }, "incorrect top stack frame");
            int cursorLine, column;
            view->GetCursorPosition(cursorLine, column);
            fprintf(stderr, "Paused at line %d cursor %d\n", line, cursorLine);
            if (cursorLine != line || view->IsModified() || !action("actionStop")->isEnabled())
            {
                fail("editor position, modified flag or stop action");
            }
        };
        auto finished = [&] {
            wait([&] { return action("action_execute")->isEnabled() && !action("actionStop")->isEnabled() &&
                !action("action_stepin")->isEnabled() && stack->rowCount() == 0 && locals->model()->rowCount() == 0 &&
                gutter->CurrentlyExecutingLine() == -1; }, "runner or debugger did not shut down cleanly");
        };
        auto configure = [&](QString entry, QString arguments = {}, QString cwd = {}) {
            QTimer::singleShot(0, window, [=] {
                auto* dialog = window->findChild<QDialog*>("runSettings");
                if (!dialog)
                {
                    fail("settings dialog missing");
                }
                dialog->findChild<QLineEdit*>("runEntry")->setText(entry);
                dialog->findChild<QLineEdit*>("runArguments")->setText(arguments);
                dialog->findChild<QLineEdit*>("runWorkingDirectory")->setText(cwd);
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            trigger("actionRunSettings");
        };
        auto openFixture = [&](const QString& name) {
            const auto file = QFileInfo(script).absolutePath() + "/scripts/" + name;
            const auto relative = "scripts/" + name;
            LUAEditor::Context_DocumentManagement::Bus::Broadcast(
                &LUAEditor::Context_DocumentManagement::OnLoadDocument, AZStd::string(relative.toUtf8().constData()), true);
            focus(file);
        };
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "versions")
        {
            auto* versions = window->statusBar()->findChild<QComboBox*>("luaVersion");
            if (!versions || !versions->isVisible() || versions->count() != 5 || versions->currentText() != "Lua 5.5")
            {
                fail("missing Lua version selector or incorrect default");
            }
            auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
            const auto saved = editor->toPlainText();
            editor->moveCursor(QTextCursor::End);
            editor->insertPlainText("local n <const> = 42\n");
            const auto unsaved = editor->toPlainText();
            view->SetCursorPosition(1, 0);
            if (!window->isActiveWindow())
            {
                QApplication::setActiveWindow(window->window());
            }
            editor->setFocus();
            QTest::mouseClick(versions, Qt::LeftButton);
            auto* choices = versions->view();
            wait([&] { return choices->isVisible(); }, "version dropdown did not open");
            if (const auto capture = qEnvironmentVariable("LUAIDE_SCREENSHOT"); !capture.isEmpty())
            {
                choices->window()->grab().save(capture + "-menu.png");
            }
            // Let the popup process the opening release before a second click.
            QTest::qWait(QApplication::doubleClickInterval() + 10);
            const auto first = versions->model()->index(versions->findText("Lua 5.1"), 0);
            const QPoint firstRow = choices->visualRect(first).center();
            auto* viewport = choices->viewport();
            if (!viewport->rect().contains(firstRow) || choices->indexAt(firstRow) != first)
            {
                fail("Lua 5.1 is outside the visible dropdown");
            }
            // QTest::mouseMove(QWidget*) moves the system pointer. Send the
            // hover directly so a real cursor movement cannot race the click.
            QMouseEvent hover(QEvent::MouseMove, firstRow, viewport->mapToGlobal(firstRow),
                Qt::NoButton, Qt::NoButton, {});
            QApplication::sendEvent(viewport, &hover);
            QTest::mouseClick(viewport, Qt::LeftButton, {}, firstRow);
            wait([&] { return !choices->isVisible() && versions->currentText() == "Lua 5.1"; },
                "clicking Lua 5.1 did not select it");
            // Offscreen can deactivate the whole window when a popup closes.
            // Qt records the widget which receives typing when it is active.
            wait([&] { return window->focusWidget() == editor && (!window->isActiveWindow() || editor->hasFocus()); },
                "choosing Lua 5.1 did not restore editing focus");
            auto* diagnostic = window->statusBar()->findChild<QToolButton*>("luaSyntaxError");
            auto marked = [&](int line) {
                return std::ranges::any_of(editor->extraSelections(), [=](const auto& selection) {
                    return selection.cursor.blockNumber() == line - 1 &&
                        selection.format.underlineStyle() == QTextCharFormat::WaveUnderline;
                });
            };
            wait([&] { return diagnostic && diagnostic->isVisible() && diagnostic->text().contains("Line 10") &&
                marked(10); }, "Lua 5.1 did not recheck the unsaved buffer");
            if (const auto capture = qEnvironmentVariable("LUAIDE_SCREENSHOT"); !capture.isEmpty())
            {
                window->grab().save(capture);
            }
            if (editor->textCursor().blockNumber() != 0 || editor->toPlainText() != unsaved || !view->IsModified())
            {
                fail("a version change altered the buffer or cursor");
            }
            diagnostic->click();
            if (editor->textCursor().blockNumber() != 9)
            {
                fail("syntax diagnostic did not navigate to its line");
            }
            versions->setCurrentText("Lua 5.4");
            wait([&] { return !diagnostic->isVisible() && !marked(10); }, "obsolete Lua 5.1 diagnostic stayed visible");
            versions->setCurrentText("Lua 5.3");
            wait([&] { return diagnostic->isVisible() && marked(10); }, "Lua 5.3 missed the invalid attribute");
            const auto originalPath = script;
            auto* original = view;
            openFixture("hello.lua");
            auto* second = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
            second->moveCursor(QTextCursor::End);
            second->insertPlainText("local value = 7 // 2\n");
            versions->setCurrentText("Lua 5.2");
            wait([&] { return diagnostic->isVisible() && view->SyntaxErrorLine() == 10 && original->SyntaxErrorLine() == 10; },
                "both unsaved buffers were not checked");
            versions->setCurrentText("Lua 5.1");
            versions->setCurrentText("Lua 5.5");
            versions->setCurrentText("Lua 5.3");
            wait([&] { return !diagnostic->isVisible() && !view->SyntaxErrorLine() && original->SyntaxErrorLine() == 10; },
                "syntax errors from a previous version or tab remained visible");
            second->undo();
            window->OnFileMenuClose();
            focus(originalPath);
            wait([&] { return diagnostic->isVisible() && marked(10); }, "inactive tab lost its diagnostic");
            editor->undo();
            wait([&] { return !diagnostic->isVisible() && !marked(10); }, "diagnostic survived undo");
            if (editor->toPlainText() != saved || view->IsModified())
            {
                fail("syntax checks changed the undo history");
            }
            editor->moveCursor(QTextCursor::End);
            editor->insertPlainText("print('running', _VERSION)\n");
            auto* completer = editor->findChild<QCompleter*>();
            auto offers = [&](const QString& name) {
                completer->setCompletionPrefix(name);
                return completer->currentCompletion() == name.section('.', -1);
            };
            for (const QString& version : QStringList{ "5.1", "5.2", "5.3", "5.4", "5.5" })
            {
                versions->setCurrentText("Lua " + version);
                if (offers("goto") != (version != "5.1") || offers("global") != (version == "5.5") ||
                    offers("setfenv") != (version == "5.1") ||
                    offers("bit32.band") != (version == "5.2") || offers("utf8.len") != (version >= "5.3") ||
                    offers("coroutine.close") != (version >= "5.4") || offers("table.create") != (version == "5.5") ||
                    !offers("math.sqrt"))
                {
                    fail(qPrintable("wrong standard library or keywords for Lua " + version));
                }
                trigger("action_execute");
                finished();
                if (!output->toPlainText().contains("running\tLua " + version + "\n"))
                {
                    fail(qPrintable("wrong Lua runtime " + output->toPlainText()));
                }
            }
            versions->setCurrentText("Lua 5.1");
            trigger("actionRestart");
            finished();
            if (!output->toPlainText().contains("running\tLua 5.1\n"))
            {
                fail("Restart did not use the selected version");
            }
            editor->moveCursor(QTextCursor::End);
            editor->insertPlainText("local bad = )");
            trigger("action_execute");
            finished();
            auto location = output->document()->find("Mixed Case (1).lua:11");
            if (location.isNull() || location.charFormat().anchorHref() != script + ":11")
            {
                fail(qPrintable("Lua 5.1 syntax error link " + output->toPlainText()));
            }
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "version_debug")
        {
            auto* versions = window->statusBar()->findChild<QComboBox*>("luaVersion");
            toggle(11);
            toggle(8);
            watch("_VERSION");
            watch("arg[0]");
            for (const QString& version : QStringList{ "Lua 5.1", "Lua 5.2", "Lua 5.3", "Lua 5.4", "Lua 5.5" })
            {
                versions->setCurrentText(version);
                trigger("action_continue");
                pause(8);
                expectValue(watches, "_VERSION", version);
                expectValue(watches, "arg[0]", script);
                if (version == "Lua 5.1")
                {
                    versions->setCurrentText("Lua 5.4");
                }
                trigger("action_stepin");
                pause(3, "greet");
                expectValue(watches, "_VERSION", version);
                expectTable(locals, "person");
                trigger("action_stepover");
                pause(4);
                expectValue(locals, "message", "Hello, LuaIDE");
                trigger("action_stepout");
                pause(9);
                trigger("action_continue");
                pause(11);
                expectNumber(locals, "change", 3);
                if (!locals->model()->setData(findValue(locals, "change"), "17"))
                {
                    fail("could not edit a numeric local");
                }
                trigger("action_continue");
                finished();
                if (!output->toPlainText().contains("Hello, LuaIDE!\n17\t" + version))
                {
                    fail(qPrintable("failed to finish debugging " + version));
                }
            }
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "persistence")
        {
            checkWhitespace(window, false)->trigger();
            window->OnSettings();
            auto* preferences = window->findChild<LUAEditor::LUAEditorSettingsDialog*>();
            auto fields = preferences->findChildren<QLineEdit*>();
            auto font = std::find_if(fields.cbegin(), fields.cend(), [](QLineEdit* edit) { return edit->text() == "Menlo"; });
            if (font == fields.cend())
            {
                fail("reflected font setting missing");
            }
            (*font)->setText("Monaco");
            (*font)->editingFinished();
            preferences->findChild<QPushButton*>("applyButton")->click();
            auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
            wait([&] { return editor->document()->defaultFont().family() == "Monaco" && !view->IsModified(); },
                "applying editor preferences changed the document or left the old font");
            preferences->findChild<QPushButton*>("saveCloseButton")->click();
            window->OnSettings();
            (*font)->setText("Menlo");
            (*font)->editingFinished();
            preferences->findChild<QPushButton*>("cancelButton")->click();
            window->OnSettings();
            if ((*font)->text() != "Monaco" || editor->document()->defaultFont().family() != "Monaco" || view->IsModified())
            {
                fail("cancel did not restore the saved font");
            }
            preferences->findChild<QPushButton*>("cancelButton")->click();
            checkWhitespace(window, true);
            toggle(8);
            configure({}, R"("saved argument")", "working dir");
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "restored")
        {
            checkWhitespace(window, true);
            auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
            if (editor->document()->defaultFont().family() != "Monaco" || view->IsModified())
            {
                fail("font not restored in new process");
            }
            wait([&] { return gutter->HasBreakpoint(8); }, "breakpoint missing after reopening the project");
            trigger("action_continue");
            pause(8);
            trigger("action_continue");
            finished();
            if (!output->toPlainText().contains("Hello, saved argument!"))
            {
                fail("run settings were not restored");
            }
            fprintf(stderr, "Verified editor font, breakpoint and project setting persistence across application restarts\n");
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "chunks")
        {
            const auto root = QFileInfo(script).absolutePath();
            openFixture("chunks.lua");
            configure("scripts/chunks.lua", {}, "working dir");
            toggle(1);
            toggle(2);
            trigger("action_continue");
            pause(1);
            trigger("action_continue");
            pause(2);
            trigger("action_stepin");
            focus(root + "/working dir/relative.lua");
            pause(1);
            toggle(2);
            trigger("action_continue");
            pause(2);
            expectNumber(locals, "answer", 41);
            trigger("action_stepout");
            focus(root + "/scripts/chunks.lua");
            pause(3);
            trigger("action_stepin");
            auto chunkLine = [&](int line) {
                wait([&] {
                    return action("action_stepin")->isEnabled() && gutter->CurrentlyExecutingLine() == -1 &&
                        window->statusBar()->currentMessage().contains(QString("Paused at line %1.").arg(line));
                }, "pause in generated code");
            };
            chunkLine(1);
            trigger("action_stepover");
            chunkLine(2);
            expectNumber(locals, "x", 4);
            trigger("action_continue");
            finished();
            if (!output->toPlainText().contains("42\t5") || window->statusBar()->currentMessage().contains("Paused at line"))
            {
                fail("relative file or generated code output");
            }
            fprintf(stderr, "Verified relative dofile, cross-file breakpoints and stepping inside generated Lua\n");
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "inspection")
        {
            openFixture("inspection.lua");
            toggle(16);
            trigger("action_continue");
            pause(16);
            expectValue(locals, "cycle", "{...}");
            expectValue(locals, "deep", "{...}");
            expectValue(locals, "wide", "{...} (truncated)");
            expectValue(locals, "large", "<150000 bytes>");
            expectValue(locals, "big", "9007199254740993");
            expectValue(locals, "change", "3");
            watch("tagged.missing");
            expectValue(watches, "tagged.missing", "<invalid>");
            watch("wide[2000]");
            expectNumber(watches, "wide[2000]", 2000);
            const auto index = findValue(locals, "change");
            if (!locals->model()->flags(index).testFlag(Qt::ItemIsEditable) || !locals->model()->setData(index, "17"))
            {
                fail("edit local variable");
            }
            trigger("action_continue");
            finished();
            if (!output->toPlainText().contains("17\t9007199254740993\t150000\t2000"))
            {
                fail(qPrintable("inspection affected execution " + output->toPlainText()));
            }
            fprintf(stderr, "Verified editing a local, exact integers, cycle handling, bounded inspection and protected watches\n");
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "busy")
        {
            trigger("action_continue");
            finished();
            if (!output->toPlainText().contains("Cannot listen on 127.0.0.1:6777"))
            {
                fail("missing port conflict diagnostic");
            }
            trigger("action_execute");
            finished();
            if (!output->toPlainText().contains("Hello, LuaIDE!"))
            {
                fail("non-debug run unavailable during port conflict");
            }
            fprintf(stderr, "Verified occupied port handling and ordinary execution\n");
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "live")
        {
            openFixture("loop.lua");
            trigger("action_continue");
            auto* attach = window->findChild<LUAEditor::DebugAttachmentButton*>();
            auto attached = [&] { return attach && attach->isEnabled() && attach->text().contains("ON"); };
            auto detached = [&] { return attach && attach->isEnabled() && attach->text().contains("OFF"); };
            wait([&] { return attached() && output->toPlainText().contains("Running until stopped"); }, "loop startup");
            toggle(6);
            pause(6);
            wait([&] { return findValue(locals, "iterations").data().toLongLong() > 0; }, "late breakpoint locals");
            auto previous = findValue(locals, "iterations").data().toLongLong();
            toggle(6);
            trigger("action_continue");
            wait([&] { return !action("action_stepin")->isEnabled(); }, "resume loop");
            attach->click();
            wait(detached, "detach while running");
            attach->click();
            wait(attached, "reattach while running");
            toggle(6);
            pause(6);
            wait([&] { return findValue(locals, "iterations").data().toLongLong() > previous; }, "loop did not advance");
            attach->click();
            wait(detached, "detach while paused");
            attach->click();
            wait(attached, "reattach to a running script with a breakpoint");
            pause(6);
            trigger("actionStop");
            finished();
            fprintf(stderr, "Verified changing breakpoints, detach and reattach during live execution\n");
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "program")
        {
            const QString directory = QFileInfo(script).absolutePath() + "/scripts/";
            const QString program = directory + "program.lua";
            openFixture("program.lua");
            configure("scripts/program.lua", {}, "working dir");
            toggle(17);
            toggle(5);
            toggle(21);
            toggle(22);
            toggle(29);
            trigger("action_continue");
            pause(17);
            expectValue(locals, "row", "{...}");
            auto row = findValue(locals, "row").siblingAtColumn(0);
            auto info = findValue(locals, "info", row).siblingAtColumn(0);
            if (!info.isValid() || findValue(locals, "active", info).data().toString() != "true")
            {
                fail("nested table contents");
            }
            watch("total");
            expectNumber(watches, "total", 0);
            watch("row.info.active");
            expectValue(watches, "row.info.active", "true");
            trigger("action_stepin");
            pause(10);
            trigger("action_stepin");
            focus(directory + "modules/counter.lua");
            pause(4, "counter");
            expectNumber(locals, "delta", 1);
            expectValue(watches, "row.info.active", "<invalid>");
            stack->doubleClicked(stack->model()->index(1, 1));
            focus(program);
            stack->doubleClicked(stack->model()->index(0, 2));
            focus(directory + "modules/counter.lua");
            trigger("action_stepout");
            focus(program);
            pause(11);
            expectNumber(locals, "nextValue", 4);
            expectValue(watches, "row.info.active", "true");
            trigger("action_continue");
            pause(5);
            expectNumber(locals, "n", 4);
            trigger("action_continue");
            pause(5);
            expectNumber(locals, "n", 3);
            wait([&] { return frame(0, 5, "factorial") && frame(1, 6, "factorial") &&
                frame(2, 11, "calculate") && frame(3, 17, "(main)"); }, "incorrect recursive call stack");
            toggle(5);
            trigger("action_continue");
            pause(21, "(anonymous, line 20)");
            trigger("action_continue");
            pause(22);
            expectNumber(locals, "current", 5);
            expectNumber(watches, "total", 24);
            trigger("action_continue");
            pause(29, "(main)");
            expectNumber(locals, "last", 7);
            trigger("action_continue");
            finished();
            if (!output->toPlainText().contains("counter\t5\t7"))
            {
                fail("unexpected coroutine output");
            }
            fprintf(stderr, "Verified cross-file stepping, recursion, globals, nested tables and coroutine locals\n");
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "output")
        {
            const auto root = QFileInfo(script).absolutePath();
            auto outputPoint = [&](const QString& text) {
                auto cursor = output->document()->find(text);
                if (cursor.isNull())
                {
                    fail(qPrintable("missing output " + text + "\n" + output->toPlainText()));
                }
                cursor.setPosition(cursor.selectionStart() + 1);
                output->setTextCursor(cursor);
                output->ensureCursorVisible();
                return output->cursorRect().center();
            };
            auto clickOutput = [&](const QString& text) {
                QTest::mouseClick(output->viewport(), Qt::LeftButton, {}, outputPoint(text));
            };
            auto follow = [&](const QString& text, const QString& file, int line) {
                clickOutput(text);
                focus(root + "/" + file);
                int actual, column;
                view->GetCursorPosition(actual, column);
                if (actual != line || column != 0)
                {
                    fail(qPrintable(QString("expected %1:%2, got line %3").arg(file).arg(line).arg(actual)));
                }
            };

            configure("scripts/syntax-error.lua");
            trigger("action_execute");
            finished();
            follow("syntax-error.lua:3:", "scripts/syntax-error.lua", 3);

            configure("scripts/trace.lua", {}, "working dir");
            trigger("action_continue");
            finished();
            if (const auto screenshot = qEnvironmentVariable("LUAIDE_SCREENSHOT"); !screenshot.isEmpty())
            {
                window->grab().save(screenshot);
            }
            const auto message = output->document()->find("module failed");
            if (message.isNull() || output->cursorRect(message).right() >= output->viewport()->width())
            {
                fail("the source path pushed the error outside the Script Output dock");
            }
            for (const auto* text : { "module failed", "stack traceback:", "[C]:", "Exited with code 1" })
            {
                if (!output->anchorAt(outputPoint(text)).isEmpty())
                {
                    fail("plain output or a native frame became clickable");
                }
            }
            auto* viewport = output->viewport();
            const auto point = outputPoint("broken.lua:6: in");
            QHelpEvent hover(QEvent::ToolTip, point, viewport->mapToGlobal(point));
            QApplication::sendEvent(viewport, &hover);
            if (!QToolTip::text().contains(root + "/" + qEnvironmentVariable("LUAIDE_TEST_MODULE") + ":6"))
            {
                fail(qPrintable("missing full source location on hover " + QToolTip::text()));
            }
            QToolTip::hideText();
            const auto end = point + QPoint(32, 0);
            QTest::mousePress(viewport, Qt::LeftButton, {}, point);
            QMouseEvent drag(QEvent::MouseMove, end, viewport->mapToGlobal(end), Qt::NoButton, Qt::LeftButton, {});
            QApplication::sendEvent(viewport, &drag);
            QTest::mouseRelease(viewport, Qt::LeftButton, {}, end);
            if (!output->textCursor().hasSelection() || window->GetCurrentView() != view)
            {
                fail("dragging over an output link should select text without opening a file");
            }
            follow("broken.lua:6: in", qEnvironmentVariable("LUAIDE_TEST_MODULE"), 6);
            auto* module = view;
            auto* editor = module->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
            editor->moveCursor(QTextCursor::End);
            editor->insertPlainText("-- keep this edit");
            module->FoldAll();
            if (editor->document()->findBlockByNumber(5).isVisible())
            {
                fail("could not fold the failing function");
            }
            follow("Caller ü.lua:4:", "working dir/Caller ü.lua", 4);
            follow("trace.lua:3: in", "scripts/trace.lua", 3);
            follow("broken.lua:6: module failed", qEnvironmentVariable("LUAIDE_TEST_MODULE"), 6);
            if (view != module || !view->IsModified() || !view->GetText().endsWith("-- keep this edit") ||
                !editor->textCursor().block().isVisible() || editor->document()->findBlockByNumber(1).isVisible())
            {
                fail("output navigation lost edits or opened the wrong folds");
            }
            editor->undo();

            configure("scripts/import.lua");
            trigger("action_execute");
            finished();
            follow("invalid.lua:2:", "scripts/modules/invalid.lua", 2);

            configure("scripts/stream.lua", {}, "working dir");
            trigger("action_execute");
            wait([&] { return output->toPlainText().endsWith("Caller "); }, "expected the first half of a frame");
            QFile resume(root + "/working dir/continue");
            if (!resume.open(QFile::WriteOnly))
            {
                fail("could not resume streamed output");
            }
            resume.close();
            finished();
            if (output->blockCount() > 5000 || !output->anchorAt(outputPoint("missing.lua:3")).isEmpty() ||
                !output->anchorAt(outputPoint("[string")).isEmpty())
            {
                fail("output was unbounded or linked a missing file or string chunk");
            }
            window->OpenFolder(root + "/scripts");
            if (!QFile::rename(root + "/working dir/gone.lua", root + "/working dir/moved.lua"))
            {
                fail("could not move the source after the run");
            }
            clickOutput("gone.lua:1:");
            if (window->GetCurrentView() != view || !window->statusBar()->currentMessage().contains("working dir/gone.lua"))
            {
                fail("a stale output link should report the original missing file");
            }
            follow("Caller ü.lua:4:", "working dir/Caller ü.lua", 4);
            follow("invalid.lua:2:", "scripts/modules/invalid.lua", 2);

            // Follow two frames in the active script with no workspace.
            trigger("actionCloseFolder");
            window->OpenFile(root + "/scripts/runtime-error.lua");
            focus(root + "/scripts/runtime-error.lua");
            trigger("action_execute");
            finished();
            follow("runtime-error.lua:2: in", "scripts/runtime-error.lua", 2);
            follow("runtime-error.lua:4: in", "scripts/runtime-error.lua", 4);
            return;
        }
        if (qEnvironmentVariable("LUAIDE_TEST_MODE") == "execution")
        {
            auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
            editor->moveCursor(QTextCursor::End);
            editor->insertPlainText("print('active file edit')\n");
            trigger("action_execute");
            finished();
            if (view->IsModified() || !output->toPlainText().contains("active file edit"))
            {
                fail("edited entry was not saved and run");
            }
            configure("scripts/arguments.lua", R"("hello world" --title)", "working dir");
            trigger("action_execute");
            finished();
            if (!output->toPlainText().contains("from working directory\thello world\t--title") ||
                !output->toPlainText().contains("stderr from Lua"))
            {
                fail(qPrintable("entry settings or stream capture " + output->toPlainText()));
            }
            configure("scripts/program.lua", {}, "working dir");
            trigger("action_continue");
            finished();
            if (!output->toPlainText().contains("first\t24\t24") || !output->toPlainText().contains("counter\t5\t7"))
            {
                fail(qPrintable("modules, recursion, closures or coroutines " + output->toPlainText()));
            }
            for (const QString& file : { QString("syntax-error.lua"), QString("runtime-error.lua") })
            {
                configure("scripts/" + file);
                trigger("action_continue");
                finished();
                if (!output->toPlainText().contains(file + ":") || !output->toPlainText().contains("Exited with code 1"))
                {
                    fail(qPrintable("script error reporting " + output->toPlainText()));
                }
            }
            configure("scripts/loop.lua");
            trigger("action_execute");
            auto running = [&] { return output->toPlainText().contains("Running until stopped"); };
            wait(running, "infinite loop did not start");
            trigger("actionRestart");
            wait([&] { return !running(); }, "restart did not reset output");
            wait(running, "infinite loop did not restart");
            trigger("actionStop");
            finished();
            trigger("action_continue");
            wait(running, "loop did not start under debugger");
            trigger("actionStop");
            finished();
            configure({}, "again");
            trigger("action_continue");
            finished();
            if (!output->toPlainText().contains("Hello, again!"))
            {
                fail("could not debug after target disconnection");
            }
            fprintf(stderr, "Verified settings, autosave, streams, errors, stop, restart and disconnection\n");
            return;
        }
        trigger("action_execute");
        wait([&] { return output->toPlainText().contains("Exited with code 0"); }, "run command failed");
        if (!output->toPlainText().contains("Hello, LuaIDE!"))
        {
            fail("runner output missing");
        }
        toggle(8);
        trigger("action_continue");
        pause(8);
        auto* editor = view->findChild<LUAEditor::LUAEditorPlainTextEdit*>();
        verifyCompletions(editor);
        expectTable(locals, "user");
        watch("user");
        expectTable(watches, "user");
        const QString screenshot = qEnvironmentVariable("LUAIDE_SCREENSHOT");
        if (!screenshot.isEmpty())
        {
            window->grab().save(screenshot);
        }
        trigger("action_stepin");
        pause(3, "greet");
        expectTable(locals, "person");
        if (!frame(1, 8, "(main)"))
        {
            fail("missing main caller frame");
        }
        stack->doubleClicked(stack->model()->index(1, 1));
        if (editor->document()->findBlock(editor->textCursor().selectionStart()).blockNumber() != 7)
        {
            fail("stack navigation with spaces in path");
        }
        trigger("action_stepover");
        pause(4);
        expectValue(locals, "message", "Hello, LuaIDE");
        trigger("action_stepout");
        pause(9);
        expectValue(locals, "text", "Hello, LuaIDE!");
        expectTable(watches, "user");
        trigger("action_continue");
        finished();
        if (!output->toPlainText().contains("Hello, LuaIDE!") || !output->toPlainText().contains("Exited with code 0"))
        {
            fail("continue to completion");
        }

        trigger("actionRestart");
        pause(8);
        trigger("action_stepover");
        pause(9);
        expectValue(locals, "text", "Hello, LuaIDE!");
        trigger("actionRestart");
        pause(8);
        auto* attach = window->findChild<LUAEditor::DebugAttachmentButton*>();
        if (!attach || !attach->isEnabled() || !attach->text().contains("ON"))
        {
            fail("target attachment");
        }
        verifyDebugMenu(window->findChild<QMenu*>("menuDebug"), true);
        if (action("actionDebugAttachment")->text() != attach->text())
        {
            fail("Debug menu did not show the current attachment state");
        }
        trigger("actionDebugAttachment");
        finished();
        if (!output->toPlainText().contains("Hello, LuaIDE!") || !attach->text().contains("OFF"))
        {
            fail("detach did not resume the script");
        }
        trigger("action_continue");
        pause(8);
        trigger("actionStop");
        finished();
        if (!output->toPlainText().contains("[Stopped]"))
        {
            fail("stop paused target");
        }
        fprintf(stderr, "Verified debugger controls, source, stack, locals, watches, detach, restart and stop\n");
    }
}
