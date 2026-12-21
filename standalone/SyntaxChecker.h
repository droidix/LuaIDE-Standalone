// SPDX-License-Identifier: Apache-2.0 OR MIT
#pragma once

#include <QPointer>
#include <QProcess>
#include <QTimer>

class QToolButton;

namespace LUAEditor
{
    class LUAEditorMainWindow;
    class LUAViewWidget;
    class LuaVersion;

    class SyntaxChecker final : public QObject
    {
        Q_OBJECT
    public:
        SyntaxChecker(LUAEditorMainWindow* window, LuaVersion* version);
        ~SyntaxChecker() override;

        void Track(LUAViewWidget* view);
        void ShowCurrent();

    private:
        void Queue(LUAViewWidget* view);
        void CheckNext();
        void Finish(int line, const QString& message);

        LUAEditorMainWindow* m_window;
        LuaVersion* m_version;
        QToolButton* m_message;
        QTimer m_delay;
        QProcess m_process;
        QList<QPointer<LUAViewWidget>> m_pending;
        QPointer<LUAViewWidget> m_checking;
    };
}
