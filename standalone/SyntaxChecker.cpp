// SPDX-License-Identifier: Apache-2.0 OR MIT
#include "SyntaxChecker.h"
#include "LuaVersion.h"
#include "LUAEditorMainWindow.hxx"

#include <QRegularExpression>
#include <QStatusBar>
#include <QStyle>
#include <QToolButton>

namespace LUAEditor
{
    SyntaxChecker::SyntaxChecker(LUAEditorMainWindow* window, LuaVersion* version)
        : QObject(window)
        , m_window(window)
        , m_version(version)
        , m_message(new QToolButton(window))
    {
        m_message->setObjectName("luaSyntaxError");
        m_message->setAutoRaise(true);
        m_message->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_message->setIcon(window->style()->standardIcon(QStyle::SP_MessageBoxWarning));
        m_message->setIconSize(QSize(14, 14));
        m_message->setCursor(Qt::PointingHandCursor);
        window->statusBar()->addWidget(m_message);
        m_message->hide();
        connect(m_message, &QToolButton::clicked, this, [this] {
            if (auto* view = m_window->GetCurrentView(); view && view->SyntaxErrorLine() > 0)
            {
                view->UpdateCurrentEditingLine(view->SyntaxErrorLine());
                view->setFocus();
            }
        });

        m_delay.setSingleShot(true);
        connect(&m_delay, &QTimer::timeout, this, &SyntaxChecker::CheckNext);
        connect(version, &LuaVersion::Changed, this, [this] {
            for (auto* view : m_window->GetAllViews())
            {
                Queue(view);
            }
            m_delay.start(0);
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
            {
                Finish(0, tr("Cannot start the Lua syntax checker. %1").arg(m_process.errorString()));
            }
        });
        connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            const auto output = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
            if (status == QProcess::NormalExit && code == 0)
            {
                Finish(0, {});
                return;
            }
            static const QRegularExpression location(R"(^stdin:([1-9][0-9]*):\s*)");
            const auto match = location.match(output);
            if (status == QProcess::NormalExit && code == 1 && match.hasMatch())
            {
                Finish(match.captured(1).toInt(), output.mid(match.capturedEnd()));
            }
            else
            {
                Finish(0, tr("Lua syntax check failed. %1").arg(output));
            }
        });
    }

    SyntaxChecker::~SyntaxChecker()
    {
        m_process.disconnect(this);
        if (m_process.state() != QProcess::NotRunning)
        {
            m_process.kill();
            m_process.waitForFinished();
        }
    }

    void SyntaxChecker::Track(LUAViewWidget* view)
    {
        connect(view, &LUAViewWidget::SourceChanged, this, [this, view] {
            Queue(view);
            m_delay.start(250);
        });
    }

    void SyntaxChecker::Queue(LUAViewWidget* view)
    {
        // Any edit or version switch makes the in-flight result obsolete.
        // Closed tabs drop out through QPointer. Check the active tab first.
        if (m_checking == view)
        {
            m_checking.clear();
        }
        view->SetSyntaxError(0, {});
        m_pending.removeAll(view);
        if (view == m_window->GetCurrentView())
        {
            m_pending.prepend(view);
            ShowCurrent();
        }
        else
        {
            m_pending.append(view);
        }
    }

    void SyntaxChecker::CheckNext()
    {
        if (m_process.state() != QProcess::NotRunning)
        {
            return;
        }
        while (!m_pending.isEmpty())
        {
            m_checking = m_pending.takeFirst();
            if (m_checking)
            {
                const QByteArray source = m_checking->GetText().toUtf8();
                if (!source.isEmpty())
                {
                    m_process.start(m_version->RunnerPath(), { "--check" });
                    m_process.write(source);
                    m_process.closeWriteChannel();
                    return;
                }
            }
        }
        m_checking.clear();
    }

    void SyntaxChecker::Finish(int line, const QString& message)
    {
        if (m_checking)
        {
            m_checking->SetSyntaxError(line, message);
            m_checking.clear();
            ShowCurrent();
        }
        if (!m_delay.isActive() && !m_pending.isEmpty())
        {
            m_delay.start(0);
        }
    }

    void SyntaxChecker::ShowCurrent()
    {
        auto* view = m_window->GetCurrentView();
        if (!view || view->SyntaxError().isEmpty())
        {
            m_message->hide();
            return;
        }
        const int line = view->SyntaxErrorLine();
        const QString text = line ? tr("Line %1 — %2").arg(line).arg(view->SyntaxError()) : view->SyntaxError();
        m_message->setToolTip(text.toHtmlEscaped());
        m_message->setText(m_message->fontMetrics().elidedText(text, Qt::ElideRight, m_window->width() - 180).replace("&", "&&"));
        m_message->setEnabled(line > 0);
        m_message->show();
    }
}
