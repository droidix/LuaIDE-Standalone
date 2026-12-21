// SPDX-License-Identifier: Apache-2.0 OR MIT
#pragma once

#ifndef Q_MOC_RUN
#include "LUAEditorStyleMessages.h"
#endif
#include <QObject>

class QComboBox;
class QStatusBar;

namespace LUAEditor
{
    class LuaVersion final : public QObject, private HighlightedWords::Handler
    {
        Q_OBJECT
    public:
        explicit LuaVersion(QStatusBar* bar);
        ~LuaVersion() override;
        void SetFolder(const QString& folder);
        QString Number() const;
        QString RunnerPath() const;
        static bool IsRunner(const QString& name);

    signals:
        void Changed();
        void Activated();

    private:
        void LoadLibrary();
        const LUAKeywordsType* GetLUAKeywords() override { return &m_keywords; }
        const LUAKeywordsType* GetLUALibraryFunctions() override { return &m_library; }

        LUAKeywordsType m_keywords;
        LUAKeywordsType m_library;
        QComboBox* m_selector;
        QString m_key;
    };
}
