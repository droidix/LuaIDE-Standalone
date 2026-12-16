// Runs as a second executable linked with the unmodified LuaIDE entry point.
#include <Source/LUA/LUAEditorContextMessages.h>
#include <Source/LUA/LUAEditorBreakpointWidget.hxx>
#include <Source/LUA/LUAEditorMainWindow.hxx>
#include <Source/LUA/LUAEditorPlainTextEdit.hxx>

#include <Source/LUA/LUAEditorSettingsDialog.hxx>
#include <Source/LUA/CodeCompletion/LUACompletionModel.hxx>
#include <QAction>
#include <QApplication>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTextBlock>
#include <QDockWidget>
#include <QFile>
#include <QTest>
#include <QTimer>

namespace
{
    [[noreturn]] void fail(const char* reason)
    {
        fprintf(stderr, "GUI test failed: %s\n", reason);
        fflush(nullptr);
        std::_Exit(1);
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
        if (!QFile::exists(":/general/hex_lua_icon") || !QFile::exists(":/styles/style_dark.qss"))
        {
            fail("resource collection missing");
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

        auto* doc = editor->document();
        if (doc->findBlockByNumber(1).layout()->formats().size() < 2)
        {
            fail("syntax highlighting missing");
        }
        const HighlightedWords::LUAKeywordsType* words = nullptr;
        HighlightedWords::Bus::BroadcastResult(words, &HighlightedWords::GetLUALibraryFunctions);
        if (!editor->findChild<CompletionModel*>() || !words || !words->contains("print") ||
            !words->contains("math.sqrt") || !words->contains("utf8.len"))
        {
            fail("standard library completions missing");
        }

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
        if (!QFile::copy(path, second))
        {
            fail("unable to copy fixture");
        }
        Context_DocumentManagement::Bus::Broadcast(
            &Context_DocumentManagement::OnLoadDocument, AZStd::string(second.toUtf8().constData()), true);
        QTest::qWait(300);
        if (window->GetAllViews().size() != 2 || window->GetCurrentView() == view)
        {
            fail("multiple documents or focus failed");
        }
        fprintf(stderr, "Verified original editor, docks, file IO, highlighting, completion, folding, "
            "breakpoints, indentation, undo, redo, find, replace, settings and multiple documents\n");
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
        QTimer::singleShot(20000, QCoreApplication::instance(), [] { fail("timeout"); });
    }
}
Q_COREAPP_STARTUP_FUNCTION(schedule)
