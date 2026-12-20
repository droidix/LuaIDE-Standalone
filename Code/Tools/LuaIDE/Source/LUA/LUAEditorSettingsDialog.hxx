/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */
#pragma once

#ifndef Q_MOC_RUN
#include <AzCore/std/parallel/thread.h>
#include <AzCore/std/parallel/semaphore.h>
#include <AzCore/Component/Component.h>

#include "LUAEditorView.hxx"
#include "LUAEditorStyleMessages.h"

#include <QDialog>
#endif


namespace Ui
{
    class LUAEditorSettingsDialog;
}

class QCheckBox;
class QRadioButton;
class QSpinBox;

namespace LUAEditor
{
    struct WorkspacePreferences;

    class LUAEditorSettingsDialog 
        : public QDialog
    {
        Q_OBJECT
    public:
        AZ_CLASS_ALLOCATOR(LUAEditorSettingsDialog, AZ::SystemAllocator);
        LUAEditorSettingsDialog(QWidget *parent = nullptr);
        ~LUAEditorSettingsDialog() override;
        
    public Q_SLOTS:

        void OnSave();
        void OnSaveClose();
        void reject() override;
        void OnApply();

    signals:
        void WorkspacePreferencesChanged(const WorkspacePreferences& preferences, bool save);

    private:

        void keyPressEvent(QKeyEvent* event) override;
        void ReadStartupSettings();
        WorkspacePreferences StartupSettings() const;

        QRadioButton* m_restoreFolder;
        QRadioButton* m_startWithoutFolder;
        QCheckBox* m_restoreOpenFiles;
        QCheckBox* m_restoreExpansion;
        QSpinBox* m_recentLimit;
        SyntaxStyleSettings m_originalSettings;
        Ui::LUAEditorSettingsDialog* m_gui;
    };
}
