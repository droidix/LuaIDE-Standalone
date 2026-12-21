// SPDX-License-Identifier: Apache-2.0 OR MIT
#pragma once

#include <QPlainTextEdit>

namespace LUAEditor
{
    class ScriptOutput final : public QPlainTextEdit
    {
        Q_OBJECT
    public:
        explicit ScriptOutput(QWidget* parent);
        void Begin(const QString& entry, const QString& workingDirectory, const QString& luaVersion);
        void Append(const QString& text, bool error = false);

    signals:
        void SourceRequested(const QString& path, int line);

    protected:
        void mouseMoveEvent(QMouseEvent* event) override;
        void mousePressEvent(QMouseEvent* event) override;
        void mouseReleaseEvent(QMouseEvent* event) override;

    private:
        QString ExpandSource(const QString& name, const QString& previousLine) const;
        void LinkSource(const QTextBlock& block);
        QString m_entry;
        QString m_workingDirectory;
        bool m_lua51 = false;
        QString m_pressed;
    };
}
