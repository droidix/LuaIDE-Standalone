// SPDX-License-Identifier: Apache-2.0 OR MIT
#include "RunController.h"
#include "DocumentPath.h"

#include <AzCore/Interface/Interface.h>
#include <AzFramework/Script/ScriptRemoteDebuggingConstants.h>
#include <AzNetworking/Framework/INetworking.h>

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QUrl>

namespace LUAEditor
{
    RunController::RunController(QMainWindow* window, QDockWidget* log)
        : QObject(window)
        , m_window(window)
        , m_dock(new QDockWidget(tr("Script Output"), window))
        , m_output(new QPlainTextEdit(m_dock))
    {
        m_dock->setObjectName("scriptOutputDock");
        m_output->setObjectName("scriptOutput");
        m_output->setReadOnly(true);
        m_output->setMaximumBlockCount(5000);
        m_output->setLineWrapMode(QPlainTextEdit::NoWrap);
        m_output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        m_output->setStyleSheet("QPlainTextEdit { background: #252525; color: #dedede; }");
        m_dock->setWidget(m_output);
        window->tabifyDockWidget(log, m_dock);
        m_dock->hide();

        m_forceKill.setSingleShot(true);
        connect(&m_forceKill, &QTimer::timeout, &m_process, &QProcess::kill);
        m_process.setStandardInputFile(QProcess::nullDevice());
        connect(&m_process, &QProcess::started, this, [this] {
            if (m_stopping)
            {
                StopProcess();
            }
        });
        connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
            Append(m_stdout(m_process.readAllStandardOutput()));
        });
        connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
            Append(m_stderr(m_process.readAllStandardError()), true);
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
            {
                Finish(tr("Could not launch LuaIDERunner. %1").arg(m_process.errorString()));
            }
        });
        connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            Finish(m_stopping ? tr("Stopped") :
                status == QProcess::CrashExit ? tr("Runner terminated unexpectedly") : tr("Exited with code %1").arg(code));
        });
    }

    RunController::~RunController()
    {
        m_process.disconnect(this);
        if (m_process.state() != QProcess::NotRunning)
        {
            m_process.kill();
            m_process.waitForFinished(2000);
        }
    }

    void RunController::SetFolder(const QString& path)
    {
        m_folder = path;
        // Leave a running child alone, but don't restart it with another
        // project's arguments or working directory.
        m_restart = false;
        m_lastScript.clear();
        if (path.isEmpty())
        {
            m_group.clear();
            m_entry.clear();
            m_arguments.clear();
            m_workingDirectory.clear();
        }
        else
        {
            m_group = "run/" + QUrl::toPercentEncoding(path) + "/";
            QSettings settings;
            m_entry = settings.value(m_group + "entry").toString();
            m_arguments = settings.value(m_group + "arguments").toString();
            m_workingDirectory = settings.value(m_group + "cwd").toString();
        }
        emit Changed();
    }

    void RunController::Configure()
    {
        if (m_folder.isEmpty())
        {
            return;
        }
        const QString project = m_folder;
        QDialog dialog(m_window);
        dialog.setObjectName("runSettings");
        dialog.setWindowTitle(tr("Run and Debug Settings"));
        dialog.setMinimumWidth(510);
        auto* form = new QFormLayout(&dialog);
        auto* instructions = new QLabel(tr("Paths are relative to %1.\nThe entry script is saved before launching.").arg(m_folder));
        instructions->setTextFormat(Qt::PlainText);
        instructions->setWordWrap(true);
        form->addRow(instructions);
        auto pathInput = [&](const QString& label, const QString& value, bool folder) {
            auto* edit = new QLineEdit(value);
            edit->setObjectName(folder ? "runWorkingDirectory" : "runEntry");
            edit->setPlaceholderText(folder ? tr("Entry script folder") : tr("Active script"));
            auto* browse = new QPushButton(tr("Browse…"));
            connect(browse, &QPushButton::clicked, &dialog, [&, edit, folder] {
                const auto path = folder ? QFileDialog::getExistingDirectory(&dialog, tr("Working Directory"), m_folder) :
                    QFileDialog::getOpenFileName(&dialog, tr("Entry Script"), m_folder, tr("Lua scripts (*.lua)"));
                if (!path.isEmpty())
                {
                    edit->setText(QDir(m_folder).relativeFilePath(path));
                }
            });
            auto* row = new QHBoxLayout();
            row->addWidget(edit);
            row->addWidget(browse);
            form->addRow(label, row);
            return edit;
        };
        auto* entry = pathInput(tr("Entry script"), m_entry, false);
        auto* args = new QLineEdit(m_arguments);
        args->setObjectName("runArguments");
        args->setPlaceholderText(tr("Use double quotes around arguments with spaces"));
        form->addRow(tr("Arguments"), args);
        auto* cwd = pathInput(tr("Working directory"), m_workingDirectory, true);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        form->addRow(buttons);
        if (dialog.exec() == QDialog::Accepted && project == m_folder)
        {
            QSettings settings;
            m_entry = entry->text();
            m_arguments = args->text();
            m_workingDirectory = cwd->text();
            settings.setValue(m_group + "entry", m_entry);
            settings.setValue(m_group + "arguments", m_arguments);
            settings.setValue(m_group + "cwd", m_workingDirectory);
            emit Changed();
        }
    }

    QString RunController::Entry(const QString& active) const
    {
        return m_entry.isEmpty() ? active : DocumentPath(QDir(m_folder).absoluteFilePath(m_entry));
    }

    void RunController::Start(const QString& path, bool debug)
    {
        if (IsBusy() || path.isEmpty())
        {
            return;
        }
        m_lastScript = path;
        m_lastDebug = debug;
        m_stdout.resetState();
        m_stderr.resetState();
        m_output->clear();
        m_dock->show();
        m_dock->raise();
        Append((debug ? tr("Debugging %1\n") : tr("Running %1\n")).arg(path));
        const QString cwd = m_workingDirectory.isEmpty() ? QFileInfo(path).absolutePath() :
            QDir::cleanPath(QDir(m_folder).absoluteFilePath(m_workingDirectory));
        if (!QDir(cwd).exists())
        {
            Finish(tr("Working directory does not exist. %1").arg(cwd));
            return;
        }

        QStringList arguments;
        if (debug)
        {
            auto* networking = AZ::Interface<AzNetworking::INetworking>::Get();
            auto* listener = networking ? networking->RetrieveNetworkInterface(AzFramework::LuaToolsName) : nullptr;
            if (!listener || (!listener->IsOpen() && !listener->Listen(AzFramework::LuaToolsPort)))
            {
                Finish(tr("Cannot listen on 127.0.0.1:%1. Close the other debugger and try again.")
                    .arg(AzFramework::LuaToolsPort));
                return;
            }
            arguments << "--debug";
        }
        arguments << "--" << path << QProcess::splitCommand(m_arguments);
        m_process.setWorkingDirectory(cwd);
        m_process.start(QCoreApplication::applicationDirPath() + "/LuaIDERunner", arguments);
        emit Changed();
    }

    void RunController::StopProcess()
    {
        if (m_process.state() != QProcess::NotRunning)
        {
            m_stopping = true;
            if (m_process.state() == QProcess::Running)
            {
                m_forceKill.start(1000);
                m_process.terminate();
            }
            emit Changed();
        }
    }

    void RunController::Stop()
    {
        m_restart = false;
        StopProcess();
        emit Changed();
    }

    void RunController::Restart()
    {
        if (CanRestart())
        {
            m_restart = true;
            StopProcess();
            CheckRestart();
        }
    }

    void RunController::SetConnected(bool connected)
    {
        m_connected = connected;
        CheckRestart();
    }

    void RunController::CheckRestart()
    {
        // The OS may report process exit before the RemoteTools peer has left.
        if (m_restart && !m_stopping && !m_connected && m_process.state() == QProcess::NotRunning)
        {
            m_restart = false;
            emit RestartRequested(m_lastScript, m_lastDebug);
        }
    }

    void RunController::Finish(const QString& status)
    {
        m_forceKill.stop();
        m_stopping = false;
        Append("\n[" + status + "]\n");
        emit Changed();
        CheckRestart();
    }

    void RunController::Append(const QString& text, bool error)
    {
        constexpr int maxCharacters = 512 * 1024;
        QTextCursor cursor(m_output->document());
        const int excess = m_output->document()->characterCount() - 1 + qMin<qsizetype>(text.size(), maxCharacters) - maxCharacters;
        if (excess > 0)
        {
            cursor.setPosition(excess, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
        }
        cursor.movePosition(QTextCursor::End);
        QTextCharFormat format;
        if (error)
        {
            format.setForeground(QColor("#f48771"));
        }
        cursor.insertText(text.right(maxCharacters), format);
        m_output->setTextCursor(cursor);
        m_output->ensureCursorVisible();
    }
}
