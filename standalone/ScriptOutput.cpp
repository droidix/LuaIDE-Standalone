// SPDX-License-Identifier: Apache-2.0 OR MIT
#include "ScriptOutput.h"

#include <Lua/luaconf.h>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QTextBlock>
#include <utility>

namespace LUAEditor
{
    // Lua 5.1's lexer uses MAXSRC instead of the debug API's LUA_IDSIZE.
    static constexpr int Lua51MaxSource = 80;

    ScriptOutput::ScriptOutput(QWidget* parent)
        : QPlainTextEdit(parent)
    {
        setObjectName("scriptOutput");
        setReadOnly(true);
        setMaximumBlockCount(5000);
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setStyleSheet("QPlainTextEdit { background: #252525; color: #dedede; }");
        setMouseTracking(true);
    }

    void ScriptOutput::Begin(const QString& entry, const QString& workingDirectory, const QString& luaVersion)
    {
        clear();
        m_entry = entry;
        m_workingDirectory = workingDirectory;
        m_lua51 = luaVersion == "5.1";
        m_pressed.clear();
        viewport()->setCursor(Qt::IBeamCursor);
    }

    QString ScriptOutput::ExpandSource(const QString& name, const QString& previousLine) const
    {
        // Lua 5.1's luaO_chunkid reserves eight bytes for punctuation.
        // Later releases reserve just the ellipsis and terminating NUL.
        // The cut can split a UTF-8 character.
        const auto suffix = name.mid(3);
        auto matches = [&](const QString& path) {
            const auto bytes = path.toUtf8();
            if (m_lua51)
            {
                for (const int tail : { Lua51MaxSource - 8, LUA_IDSIZE - 8 })
                {
                    if (bytes.size() > tail && QString::fromUtf8(bytes.right(tail)) == suffix)
                    {
                        return true;
                    }
                }
                return false;
            }
            return bytes.size() >= LUA_IDSIZE && QString::fromUtf8(bytes.right(LUA_IDSIZE - 4)) == suffix;
        };

        // Syntax errors have no live frame. require() gives the module path
        // on the preceding line, as does the runner for the entry script.
        static const QRegularExpression module(R"(error loading module '.+' from file '(.+)':$)");
        const auto header = module.match(previousLine);
        if (header.hasMatch() && matches(header.captured(1)))
        {
            return header.captured(1);
        }
        if (previousLine == m_entry && matches(m_entry))
        {
            return m_entry;
        }

        // A script can print its own traceback or a caught load error.
        // Try only complete suffix matches against known launch directories.
        // Never scan the project or pick between two possible files.
        QString result = matches(m_entry) ? m_entry : QString();
        for (const auto& base : { QFileInfo(m_entry).absolutePath(), m_workingDirectory })
        {
            for (auto i = suffix.indexOf('/'); i >= 0; i = suffix.indexOf('/', i + 1))
            {
                const auto candidate = QDir(base).filePath(suffix.mid(i + 1));
                if (matches(candidate) && QFileInfo(candidate).isFile())
                {
                    if (!result.isEmpty() && result != candidate)
                    {
                        return {};
                    }
                    result = candidate;
                }
            }
        }
        return result;
    }

    void ScriptOutput::LinkSource(const QTextBlock& block)
    {
        static const QRegularExpression location(R"(^[ \t]*+(.+?):([1-9][0-9]*):(?:\s|$))");
        const auto match = location.match(block.text());
        if (!match.hasMatch())
        {
            return;
        }
        auto file = match.captured(1);
        const int line = match.captured(2).toInt();
        if (line == 0 || file.startsWith("[string ") || file == "[C]" || file.contains("://"))
        {
            return;
        }
        if (file.startsWith("...") && file.size() < (m_lua51 ? Lua51MaxSource : LUA_IDSIZE))
        {
            file = ExpandSource(file, block.previous().text());
            if (file.isEmpty())
            {
                return;
            }
        }
        // dofile can report a path relative to this run's working directory.
        const QFileInfo source(QDir(m_workingDirectory), file);
        if (!source.isNativePath() || !source.isFile())
        {
            return;
        }

        const auto path = source.canonicalFilePath();
        if (path.isEmpty())
        {
            return;
        }
        const auto suffix = ":" + QString::number(line);
        const auto target = path + suffix;
        // Leave room for the message in the dock. Keep the full location
        // on the link, independent of subsequent changes to run settings.
        auto label = QDir(QFileInfo(m_entry).absolutePath()).relativeFilePath(path);
        if (label.startsWith("../"))
        {
            label = QDir(m_workingDirectory).relativeFilePath(path);
        }
        if (label.size() > 48 && label.count('/') >= 2)
        {
            label = "…/" + label.section('/', -2);
        }
        QTextCharFormat link;
        link.setAnchor(true);
        link.setAnchorHref(target);
        link.setToolTip(target.toHtmlEscaped());
        link.setFontUnderline(true);
        link.setForeground(QColor("#75beff"));
        QTextCursor cursor(block);
        cursor.setPosition(block.position() + match.capturedStart(1));
        cursor.setPosition(block.position() + match.capturedEnd(2), QTextCursor::KeepAnchor);
        cursor.insertText(label + suffix, link);
    }

    void ScriptOutput::mouseMoveEvent(QMouseEvent* event)
    {
        QPlainTextEdit::mouseMoveEvent(event);
        viewport()->setCursor(anchorAt(event->pos()).isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);
    }

    void ScriptOutput::mousePressEvent(QMouseEvent* event)
    {
        m_pressed = event->button() == Qt::LeftButton ? anchorAt(event->pos()) : QString();
        QPlainTextEdit::mousePressEvent(event);
    }

    void ScriptOutput::mouseReleaseEvent(QMouseEvent* event)
    {
        QPlainTextEdit::mouseReleaseEvent(event);
        const auto target = std::exchange(m_pressed, {});
        if (event->button() == Qt::LeftButton && !textCursor().hasSelection() &&
            !target.isEmpty() && target == anchorAt(event->pos()))
        {
            const auto separator = target.lastIndexOf(':');
            emit SourceRequested(target.left(separator), target.mid(separator + 1).toInt());
        }
    }

    void ScriptOutput::Append(const QString& text, bool error)
    {
        constexpr int maxCharacters = 512 * 1024;
        QTextCursor cursor(document());
        const int excess = document()->characterCount() - 1 + qMin<qsizetype>(text.size(), maxCharacters) - maxCharacters;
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
        // A read may split a diagnostic anywhere. Keep the first incomplete
        // line across insertion, even if Qt normalizes CRLF or drops old blocks.
        QTextCursor start = cursor;
        start.setKeepPositionOnInsert(true);
        cursor.insertText(text.right(maxCharacters), format);
        const auto last = document()->lastBlock();
        for (auto block = start.block(); block.isValid() && block != last; block = block.next())
        {
            LinkSource(block);
        }
        setTextCursor(cursor);
        ensureCursorVisible();
    }
}
