// Runs as a second executable linked with the unmodified LuaIDE entry point.
#include <Source/LUA/LUAEditorContextMessages.h>
#include <Source/LUA/LUAEditorMainWindow.hxx>
#include <Source/LUA/LUAEditorPlainTextEdit.hxx>

#include <QApplication>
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
        Context_DocumentManagement::Bus::Broadcast(
            &Context_DocumentManagement::OnLoadDocument, AZStd::string(path.toUtf8().constData()), true);
        QTest::qWait(750);
        const auto screenshot = qEnvironmentVariable("LUAIDE_SCREENSHOT");
        if (!screenshot.isEmpty() && !window->grab().save(screenshot))
        {
            fail("could not save window capture");
        }
        for (auto* candidate : window->findChildren<QPlainTextEdit*>())
        {
            fprintf(stderr, "Text widget %s %s length %lld, expected %lld, read only %d, visible %d\n",
                candidate->metaObject()->className(), qPrintable(candidate->objectName()),
                (long long)candidate->toPlainText().size(), (long long)source.size(), candidate->isReadOnly(), candidate->isVisible());
        }
        auto* editor = window->findChild<LUAEditorPlainTextEdit*>("m_luaTextEdit");
        if (!editor || editor->toPlainText() != source || editor->isReadOnly())
        {
            fail("original text control failed to open a writable document");
        }
        fprintf(stderr, "Verified original editor, docks and document\n");
        window->close();
    }

    void schedule()
    {
        QTimer::singleShot(800, QCoreApplication::instance(), verify);
        QTimer::singleShot(20000, QCoreApplication::instance(), [] { fail("timeout"); });
    }
}
Q_COREAPP_STARTUP_FUNCTION(schedule)
