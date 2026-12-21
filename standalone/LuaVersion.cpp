// SPDX-License-Identifier: Apache-2.0 OR MIT
#include "LuaVersion.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QStatusBar>
#include <QUrl>

namespace LUAEditor
{
    static constexpr auto DefaultVersion = "5.5";
    static constexpr const char* Versions[] = { "5.1", "5.2", "5.3", "5.4", DefaultVersion };

    static QString RunnerName(const QString& version)
    {
        // Preserve the original CLI entry point for the default interpreter.
        return version == DefaultVersion ? "LuaIDERunner" : "LuaIDERunner-" + version;
    }

    LuaVersion::LuaVersion(QStatusBar* bar)
        : QObject(bar)
        , m_selector(new QComboBox(bar))
    {
        m_selector->setObjectName("luaVersion");
        m_selector->setAccessibleName(tr("Choose a Lua version"));
        // Leave space for the style's checkmark and item padding. A mouse
        // selection should return to the editor, while Tab still reaches it.
        m_selector->setMinimumContentsLength(9);
        m_selector->setFocusPolicy(Qt::TabFocus);
        m_selector->setFrame(false);
        for (const auto* number : Versions)
        {
            m_selector->addItem(tr("Lua %1").arg(number), QString::fromLatin1(number));
        }
        m_selector->setCurrentIndex(-1);
        bar->addPermanentWidget(m_selector);
        HighlightedWords::Handler::BusConnect();
        SetFolder({});
        connect(m_selector, &QComboBox::activated, this, &LuaVersion::Activated);
        connect(m_selector, &QComboBox::currentIndexChanged, this, [this] {
            QSettings settings;
            if (Number() == DefaultVersion)
            {
                settings.remove(m_key);
            }
            else
            {
                settings.setValue(m_key, Number());
            }
            LoadLibrary();
        });
    }

    LuaVersion::~LuaVersion()
    {
        HighlightedWords::Handler::BusDisconnect();
    }

    void LuaVersion::LoadLibrary()
    {
        m_keywords = {
            "and", "break", "do", "else", "elseif", "end", "false", "for", "function", "if", "in",
            "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"
        };
        if (Number() != "5.1")
        {
            m_keywords.insert("goto");
        }
        if (Number() == "5.5")
        {
            m_keywords.insert("global");
        }
        m_library.clear();
        QFile library(":/lua/" + Number() + ".txt");
        if (library.open(QIODevice::ReadOnly))
        {
            while (!library.atEnd())
            {
                m_library.insert(library.readLine().trimmed().constData());
            }
        }
        emit Changed();
    }

    void LuaVersion::SetFolder(const QString& folder)
    {
        m_key = folder.isEmpty() ? "luaVersion/loose" : "luaVersion/folders/" + QUrl::toPercentEncoding(folder);
        m_selector->setToolTip(tr("Check open scripts and use this version for the next Run or Debug.\n")
            + (folder.isEmpty() ? tr("Saved for loose files. Choose Lua 5.5 to reset.")
                                : tr("Saved for this folder. Choose Lua 5.5 to reset.")));
        const int saved = m_selector->findData(QSettings().value(m_key, DefaultVersion));
        const int index = saved >= 0 ? saved : m_selector->findData(DefaultVersion);
        if (index != m_selector->currentIndex())
        {
            {
                const QSignalBlocker guard(m_selector);
                m_selector->setCurrentIndex(index);
            }
            LoadLibrary();
        }
    }

    QString LuaVersion::Number() const
    {
        return m_selector->currentData().toString();
    }

    QString LuaVersion::RunnerPath() const
    {
        return QCoreApplication::applicationDirPath() + "/" + RunnerName(Number());
    }

    bool LuaVersion::IsRunner(const QString& name)
    {
        for (auto* version : Versions)
        {
            if (name == RunnerName(version))
            {
                return true;
            }
        }
        return false;
    }
}
