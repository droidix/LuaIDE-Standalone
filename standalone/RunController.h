// SPDX-License-Identifier: Apache-2.0 OR MIT
#pragma once

#include <QProcess>
#include <QStringDecoder>
#include <QTimer>

class QDockWidget;
class QMainWindow;

namespace LUAEditor
{
    class LuaVersion;
    class ScriptOutput;

    class RunController final : public QObject
    {
        Q_OBJECT
    public:
        explicit RunController(QMainWindow* window, QDockWidget* log);
        ~RunController() override;
        void SetFolder(const QString& path);
        void Configure();
        QString Entry(const QString& active) const;
        bool HasEntry() const { return !m_entry.isEmpty(); }
        bool IsBusy() const { return m_process.state() != QProcess::NotRunning || m_restart; }
        bool CanRestart() const { return !m_lastScript.isEmpty() && !m_stopping; }
        void Start(const QString& path, bool debug, const LuaVersion& version);
        void Stop();
        void Restart();
        void SetConnected(bool connected);
        QDockWidget* OutputDock() const { return m_dock; }

    signals:
        void Changed();
        void RestartRequested(const QString& script, bool debug);
        void SourceRequested(const QString& path, int line);

    private:
        void StopProcess();
        void Finish(const QString& status);
        void CheckRestart();

        QMainWindow* m_window;
        QDockWidget* m_dock;
        ScriptOutput* m_output;
        QProcess m_process;
        QTimer m_forceKill;
        QStringDecoder m_stdout{QStringDecoder::Utf8};
        QStringDecoder m_stderr{QStringDecoder::Utf8};
        QString m_folder;
        QString m_group;
        QString m_entry;
        QString m_arguments;
        QString m_workingDirectory;
        QString m_lastScript;
        bool m_lastDebug = false;
        bool m_stopping = false;
        bool m_restart = false;
        bool m_connected = false;
    };
}
