/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzCore/PlatformIncl.h>

#include "LUAEditorMainWindow.hxx"

#include <AzCore/Component/TickBus.h>
#include <AzCore/Debug/Trace.h>
#include <AzCore/IO/Path/Path.h>
#include <AzCore/Script/ScriptAsset.h>
#include <AzCore/Settings/SettingsRegistryMergeUtils.h>
#include <AzCore/UserSettings/UserSettings.h>
#include <AzCore/Utils/Utils.h>
#include <AzCore/std/containers/map.h>
#include <AzCore/std/delegate/delegate.h>
#include <AzFramework/Script/ScriptRemoteDebuggingConstants.h>
#include <AzToolsFramework/UI/LegacyFramework/Core/EditorFrameworkAPI.h>
#include <AzToolsFramework/UI/LegacyFramework/CustomMenus/CustomMenusAPI.h>
#include <AzToolsFramework/UI/LegacyFramework/MainWindowSavedState.h>
#include <AzToolsFramework/UI/UICore/ProgressShield.hxx>
#include <AzToolsFramework/UI/UICore/SaveChangesDialog.hxx>
#include <AzToolsFramework/UI/UICore/TargetSelectorButton.hxx>
#include <Source/LUA/LUAEditorDebuggerMessages.h>
#include <Source/LUA/TargetContextButton.hxx>

#include "DebugAttachmentButton.hxx"
#include "LUABreakpointTrackerMessages.h"
#include "LUAEditorContextMessages.h"
#include "LUAEditorGoToLineDialog.hxx"
#include "LUAEditorSettingsDialog.hxx"
#include "LUAEditorView.hxx"
#include "LuaVersion.h"
#include "RecentFiles.h"
#include "RunController.h"
#include "SyntaxChecker.h"
#include "WorkspacePanel.h"
#include "DocumentPath.h"
#include "WatchesPanel.hxx"

#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzQtComponents/Components/StyleManager.h>
#include <Source/LUA/ui_LUAEditorMainWindow.h>

#include <QAbstractButton>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QSettings>
#include <QMessageBox>
#include <QMimeData>
#include <QString>
#include <QTimer>

void initSharedResources()
{
    Q_INIT_RESOURCE(sharedResources);
    Q_INIT_RESOURCE(resources);
    Q_INIT_RESOURCE(img_resources);
}

namespace
{
    [[maybe_unused]] const char* LUAEditorDebugName = "LUA Debug";
    [[maybe_unused]] const char* LUAEditorInfoName = "LUA Editor";
}


namespace LUAEditor
{
    extern AZ::Uuid ContextID;

    //////////////////////////////////////////////////////////////////////////
    //LUAEditorMainWindow
    LUAEditorMainWindow::LUAEditorMainWindow(bool connectedState, QWidget* parent, Qt::WindowFlags flags)
        : QMainWindow(parent, flags)
        , m_lastFocusedAssetId()
        , m_ptrFindDialog(nullptr)
        , m_settingsDialog(nullptr)
        , m_actionClearRecentFiles(nullptr)
    {
        initSharedResources();
        auto settingsRegistry = AZ::SettingsRegistry::Get();
        AZ::IO::FixedMaxPath engineRootPath;
        settingsRegistry->Get(engineRootPath.Native(), AZ::SettingsRegistryMergeUtils::FilePathKey_EngineRootFolder);
        AzQtComponents::StyleManager* m_styleSheet = new AzQtComponents::StyleManager(this);
        m_styleSheet->initialize(qApp, engineRootPath);

        LUAViewMessages::Bus::Handler::BusConnect();

        //m_currentTabContextMenuUUID = AZ::Uuid::CreateNull();
        m_gui = azcreate(Ui::LUAEditorMainWindow, ());
        m_gui->setupUi(this);
        m_luaVersion = new LuaVersion(statusBar());
        connect(m_luaVersion, &LuaVersion::Activated, this, [this] {
            if (auto* view = GetCurrentView())
            {
                view->setFocus();
            }
        }, Qt::QueuedConnection);
        m_syntax = new SyntaxChecker(this, m_luaVersion);
        m_runner = new RunController(this, m_gui->m_dockLog);
        connect(m_runner, &RunController::SourceRequested, this, [this](const QString& path, int line)
        {
            const AZStd::string id(path.toUtf8().constData());
            if (!m_dOpenLUAView.contains(id))
            {
                if (!QFileInfo(path).isFile())
                {
                    statusBar()->showMessage(tr("File not found. %1").arg(path), 5000);
                    return;
                }
                OpenFile(path);
            }
            if (OnRequestFocusView(id))
            {
                MoveEditCursor(id, line);
            }
        });
        m_gui->menuView->addAction(m_runner->OutputDock()->toggleViewAction());
        m_gui->action_execute->setShortcuts({ QKeySequence("Alt+F5"), QKeySequence("Ctrl+F5") });
        m_gui->actionRestart->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
        m_stopAction = new QAction(style()->standardIcon(QStyle::SP_MediaStop), tr("&Stop"), this);
        m_stopAction->setObjectName("actionStop");
        m_stopAction->setShortcut(QKeySequence("Shift+F5"));
        m_gui->menuDebug->insertAction(m_gui->actionRestart, m_stopAction);
        m_gui->debugToolbar->insertAction(m_gui->actionRestart, m_stopAction);
        connect(m_stopAction, &QAction::triggered, m_runner, &RunController::Stop);
        auto* configure = m_gui->menuDebug->addAction(tr("Run and Debug Settings…"), m_runner, &RunController::Configure);
        configure->setObjectName("actionRunSettings");
        connect(m_runner, &RunController::Changed, this, [this] { SetGUIToMatch(m_StateTrack); });
        connect(m_runner, &RunController::RestartRequested, this, [this](const QString& script, bool debug) {
            LaunchScript(debug, script);
        });
        m_gui->actionRedo->setShortcuts(QKeySequence::Redo);
        setAcceptDrops(true);
        m_bIgnoreFocusRequests = false;
        m_bAutocompleteEnabled = true; // the default

        QMenu* theMenu = new QMenu(this);
        (void)theMenu->addAction(
            "Close Lua Editor App", QKeySequence("Alt+F4"),
            this,
            SLOT(OnMenuCloseCurrentWindow())
            );

        AzToolsFramework::FrameworkMessages::Bus::Broadcast(
            &AzToolsFramework::FrameworkMessages::Bus::Events::PopulateApplicationMenu, theMenu);
        menuBar()->insertMenu(m_gui->menuFile->menuAction(), theMenu);

        m_ptrFindDialog = aznew LUAEditorFindDialog(this);
        m_settingsDialog = aznew LUAEditorSettingsDialog(this);

        m_workspace = new WorkspacePanel(m_gui->luaFilesDockWidget, m_gui->actionOpenFolder,
            m_gui->menuRecentFolders, m_gui->actionCloseFolder);
        connect(m_workspace, &WorkspacePanel::FileRequested, this, &LUAEditorMainWindow::OpenFile);
        connect(m_workspace, &WorkspacePanel::ProjectSettingsRequested, m_runner, &RunController::Configure);
        connect(m_workspace, &WorkspacePanel::FolderChanged, m_runner, &RunController::SetFolder);
        connect(m_workspace, &WorkspacePanel::FolderChanged, m_luaVersion, &LuaVersion::SetFolder);
        configure->setEnabled(false);
        connect(m_workspace, &WorkspacePanel::FolderChanged, this, [this, configure](const QString& root)
        {
            configure->setEnabled(!root.isEmpty());
            m_scriptDirectory = root;
        });
        connect(m_settingsDialog, &LUAEditorSettingsDialog::WorkspacePreferencesChanged, m_workspace, &WorkspacePanel::ApplyPreferences);

        actionTabForwards = new QAction(tr("Next Document Tab"), this);
        actionTabBackwards = new QAction(tr("Previous Document Tab"), this);

        actionTabForwards->setShortcut(QKeySequence("Ctrl+Tab"));
        connect(actionTabForwards, SIGNAL(triggered(bool)), this, SLOT(OnTabForwards()));
        actionTabBackwards->setShortcut(QKeySequence("Ctrl+Shift+Tab"));
        connect(actionTabBackwards, SIGNAL(triggered(bool)), this, SLOT(OnTabBackwards()));
        m_gui->menuView->addAction(actionTabForwards);
        m_gui->menuView->addAction(actionTabBackwards);

        connect(m_gui->m_findResults1, &FindResults::ResultSelected, this, &LUAEditorMainWindow::OnFindResultClicked);
        connect(m_gui->m_findResults2, &FindResults::ResultSelected, this, &LUAEditorMainWindow::OnFindResultClicked);
        connect(m_gui->m_findResults3, &FindResults::ResultSelected, this, &LUAEditorMainWindow::OnFindResultClicked);
        connect(m_gui->m_findResults4, &FindResults::ResultSelected, this, &LUAEditorMainWindow::OnFindResultClicked);
        m_gui->findTabWidget->setCurrentIndex(0);

        connect(m_gui->actionCut, SIGNAL(triggered()), this, SLOT(OnEditMenuCut()));
        connect(m_gui->actionCopy, SIGNAL(triggered()), this, SLOT(OnEditMenuCopy()));
        connect(m_gui->actionSettings, SIGNAL(triggered()), this, SLOT(OnSettings()));

        connect(m_gui->actionLuaDocumentation, SIGNAL(triggered()), this, SLOT(OnLuaDocumentation()));

        m_gui->localsTreeView->SetOperatingMode(WATCHES_MODE_LOCALS);

        m_gui->m_logPanel->SetStorageID(AZ_CRC_CE("LUA Editor Log Panel"));
        connect(m_gui->m_logPanel, &AzToolsFramework::LogPanel::BaseLogPanel::TabsReset, this, &LUAEditorMainWindow::OnLogTabsReset);

        //m_lastProgramCounterAssetId = "";

        QMainWindow* pCentralWidget = new QMainWindow();
        setCentralWidget(pCentralWidget);
        pCentralWidget->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
        pCentralWidget->setDockOptions(AllowNestedDocks | AllowTabbedDocks | AnimatedDocks);

        this->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);

        // Cocoa detaches QWidgetAction buttons to embed them in the native menu.
        // The window decorator then treats them as windows and resizes recursively.
        // Keep the widgets on the toolbar and forward ordinary menu commands to them.
        auto addDebugControl = [this](QWidgetAction* control, const char* name)
        {
            m_gui->debugToolbar->addAction(control);
            auto* button = qobject_cast<QAbstractButton*>(m_gui->debugToolbar->widgetForAction(control));
            if (!button)
            {
                return;
            }
            auto* command = m_gui->menuDebug->addAction(button->icon(), button->text(), button, &QAbstractButton::click);
            command->setObjectName(name);
            command->setEnabled(control->isEnabled());
            connect(control, &QAction::enabledChanged, command, &QAction::setEnabled);
            connect(m_gui->menuDebug, &QMenu::aboutToShow, button, [button, command]
            {
                command->setText(button->text());
                command->setIcon(button->icon());
            });
        };

        m_pTargetButton = aznew AzToolsFramework::TargetSelectorButtonAction(AzFramework::LuaToolsKey, this);
        addDebugControl(m_pTargetButton, "actionDebugTarget");

        m_pContextButton = aznew LUA::TargetContextButtonAction(this);
        addDebugControl(m_pContextButton, "actionDebugContext");
        m_pContextButton->setEnabled(false);

        m_pDebugAttachmentButton = aznew LUAEditor::DebugAttachmentButtonAction(this);
        addDebugControl(m_pDebugAttachmentButton, "actionDebugAttachment");
        m_pDebugAttachmentButton->setEnabled(false);

        //turn these off by default
        m_settingsDialog->hide();
        m_ptrFindDialog->hide();
        m_gui->watchDockWidget->hide();
        m_gui->stackDockWidget->hide();
        m_gui->localsDockWidget->hide();
        m_gui->breakpointsDockWidget->hide();
        m_gui->findResultsDockWidget->hide();

        m_remoteToolsEndpointJoinedHandler = AzFramework::RemoteToolsEndpointStatusEvent::Handler(
            [this]([[maybe_unused]] AzFramework::RemoteToolsEndpointInfo info)
            {
                OnRemoteToolsEndpointListChanged();
            });

        m_remoteToolsEndpointLeftHandler = AzFramework::RemoteToolsEndpointStatusEvent::Handler(
            [this]([[maybe_unused]] AzFramework::RemoteToolsEndpointInfo info)
            {
                OnRemoteToolsEndpointListChanged();
            });

        if (auto* remoteToolsInterface = AzFramework::RemoteToolsInterface::Get())
        {
            remoteToolsInterface->RegisterRemoteToolsEndpointJoinedHandler(AzFramework::LuaToolsKey, m_remoteToolsEndpointJoinedHandler);
            remoteToolsInterface->RegisterRemoteToolsEndpointLeftHandler(AzFramework::LuaToolsKey, m_remoteToolsEndpointLeftHandler);
        }

        OnRemoteToolsEndpointListChanged();

        m_gui->watchDockWidget->toggleViewAction()->setIcon(QIcon(":/general/watch_window"));
        m_gui->stackDockWidget->toggleViewAction()->setIcon(QIcon(":/general/callstack"));
        m_gui->localsDockWidget->toggleViewAction()->setIcon(QIcon(":/general/lua_locals"));
        m_gui->breakpointsDockWidget->toggleViewAction()->setIcon(QIcon(":/general/breakpoints"));
        m_gui->findResultsDockWidget->toggleViewAction()->setIcon(QIcon(":/general/find_results"));

        //construct the viewToolBar and menuView from toggle view actions
        m_gui->viewToolBar->addAction(m_gui->watchDockWidget->toggleViewAction());
        m_gui->viewToolBar->addAction(m_gui->breakpointsDockWidget->toggleViewAction());
        m_gui->viewToolBar->addAction(m_gui->stackDockWidget->toggleViewAction());
        m_gui->viewToolBar->addAction(m_gui->localsDockWidget->toggleViewAction());
        m_gui->viewToolBar->addAction(m_gui->findResultsDockWidget->toggleViewAction());

        m_gui->menuView->addAction(m_gui->watchDockWidget->toggleViewAction());
        m_gui->menuView->addAction(m_gui->breakpointsDockWidget->toggleViewAction());
        m_gui->menuView->addAction(m_gui->stackDockWidget->toggleViewAction());
        m_gui->menuView->addAction(m_gui->localsDockWidget->toggleViewAction());
        m_gui->menuView->addAction(m_gui->findResultsDockWidget->toggleViewAction());
        m_gui->menuView->addAction(m_gui->m_dockLog->toggleViewAction());
        m_gui->menuView->addAction(m_gui->luaFilesDockWidget->toggleViewAction());

        LUAEditorMainWindowMessages::Handler::BusConnect();

        LUABreakpointTrackerMessages::Handler::BusConnect();

        Context_DebuggerManagement::Bus::Broadcast(&Context_DebuggerManagement::Bus::Events::CleanUpBreakpoints);

        SetDebugControlsToInitial();
        SetEditContolsToNoFilesOpen();

        connect(m_gui->actionOpen, SIGNAL(triggered(bool)), this, SLOT(OnFileMenuOpen()));

        UpdateOpenRecentMenu();

        connect(m_gui->actionAutocomplete, SIGNAL(triggered(bool)), this, SLOT(OnAutocompleteChanged(bool)));

        m_gui->actionShowWhitespace->setChecked(QSettings().value("editor/showWhitespace", false).toBool());
        connect(m_gui->actionShowWhitespace, &QAction::toggled, this, [](bool visible)
        {
            QSettings().setValue("editor/showWhitespace", visible);
        });

        auto newState = AZ::UserSettings::CreateFind<LUAEditorMainWindowSavedState>(AZ_CRC_CE("LUA EDITOR MAIN WINDOW STATE"), AZ::UserSettings::CT_LOCAL);
        m_gui->actionAutoReloadUnmodifiedFiles->setChecked(newState->m_bAutoReloadUnmodifiedFiles);

        connect(m_gui->actionAutoReloadUnmodifiedFiles, &QAction::triggered, this, [](bool newValue)
        {
            auto newState = AZ::UserSettings::CreateFind<LUAEditorMainWindowSavedState>(AZ_CRC_CE("LUA EDITOR MAIN WINDOW STATE"), AZ::UserSettings::CT_LOCAL);
            newState->m_bAutoReloadUnmodifiedFiles = newValue;
        });

        // preset our running state based on outside conditions when we are created
        if (connectedState)
        {
            OnConnectedToTarget();
        }
        else
        {
            OnDisconnectedFromTarget();
        }

        {
            // an attempt to make this all more readable!
            using namespace AzToolsFramework;
            typedef FrameworkMessages::Bus HotkeyBus;

            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUALinesUpTranspose"), m_gui->actionLinesUpTranspose);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUALinesDnTranspose"), m_gui->actionLinesDnTranspose);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("GeneralOpenAssetBrowser"), m_gui->actionOpen);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAFind"), m_gui->actionFind);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAQuickFindLocal"), m_gui->actionFindLocal);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAQuickFindLocalReverse"), m_gui->actionFindLocalReverse);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAFindInFiles"), m_gui->actionFindInAllOpen);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAReplace"), m_gui->actionReplace);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAReplaceInFiles"), m_gui->actionReplaceInAllOpen);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAGoToLine"), m_gui->actionGoToLine);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAFold"), m_gui->actionFoldAll);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAUnfold"), m_gui->actionUnfoldAll);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUACloseAllExceptCurrent"), m_gui->actionCloseAllExcept);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUACloseAll"), m_gui->actionCloseAll);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAComment"), m_gui->actionComment_Selected_Block);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAUncomment"), m_gui->actionUnComment_Selected_Block);
            HotkeyBus::Broadcast(&HotkeyBus::Events::RegisterActionToHotkey, AZ_CRC_CE("LUAResetZoom"), m_gui->actionResetZoom);
        }

        //m_StoredTabAssetId = AZ::Uuid::CreateNull();
        installEventFilter(this);

        LegacyFramework::CustomMenusMessages::Bus::Broadcast(&LegacyFramework::CustomMenusMessages::Bus::Events::RegisterMenu, LegacyFramework::CustomMenusCommon::LUAEditor::Application, theMenu);
        LegacyFramework::CustomMenusMessages::Bus::Broadcast(&LegacyFramework::CustomMenusMessages::Bus::Events::RegisterMenu, LegacyFramework::CustomMenusCommon::LUAEditor::File, m_gui->menuFile);
        LegacyFramework::CustomMenusMessages::Bus::Broadcast(&LegacyFramework::CustomMenusMessages::Bus::Events::RegisterMenu, LegacyFramework::CustomMenusCommon::LUAEditor::Edit, m_gui->menuEdit);
        LegacyFramework::CustomMenusMessages::Bus::Broadcast(&LegacyFramework::CustomMenusMessages::Bus::Events::RegisterMenu, LegacyFramework::CustomMenusCommon::LUAEditor::View, m_gui->menuView);
        LegacyFramework::CustomMenusMessages::Bus::Broadcast(&LegacyFramework::CustomMenusMessages::Bus::Events::RegisterMenu, LegacyFramework::CustomMenusCommon::LUAEditor::Debug, m_gui->menuDebug);
        LegacyFramework::CustomMenusMessages::Bus::Broadcast(&LegacyFramework::CustomMenusMessages::Bus::Events::RegisterMenu, LegacyFramework::CustomMenusCommon::LUAEditor::Options, m_gui->menu_Options);

        QObject::connect(m_gui->menu_Options, &QMenu::aboutToShow, this, &LUAEditorMainWindow::OnOptionsMenuRequested);


        connect(m_gui->m_logPanel, &AzToolsFramework::LogPanel::TracePrintFLogPanel::LogLineSelected, this, &LUAEditorMainWindow::LogLineSelectionChanged);
    }

    void LUAEditorMainWindow::OnOptionsMenuRequested()
    {
        m_gui->actionAutocomplete->blockSignals(true);
        m_gui->actionAutocomplete->setCheckable(true);
        m_gui->actionAutocomplete->setChecked(m_bAutocompleteEnabled);
        m_gui->actionAutocomplete->blockSignals(false);
    }

    void LUAEditorMainWindow::UpdateOpenRecentMenu()
    {
        const QStringList recentFiles = ReadRecentFiles();

        QList<QAction*> actions = m_gui->menuOpenRecent->actions();

        const int size = aznumeric_cast<int>(actions.size());
        for (int i = size - 1; i >= 0; i--)
        {
            m_gui->menuOpenRecent->removeAction(actions[i]);
            actions[i]->deleteLater();
        }

        for (auto& fileName : recentFiles)
        {
            QAction* action = new QAction(fileName, this);
            connect(action, &QAction::triggered, this, [this, fileName] { OpenFile(fileName); });
            m_gui->menuOpenRecent->addAction(action);
        }

        m_gui->menuOpenRecent->addSeparator();

        m_actionClearRecentFiles = new QAction("Clear Recent Files", this);

        connect(
            m_actionClearRecentFiles,
            &QAction::triggered,
            this,
            [this]([[maybe_unused]] bool checked)
            {
                ClearRecentFile();
                UpdateOpenRecentMenu();
            });

        m_gui->menuOpenRecent->addAction(m_actionClearRecentFiles);

        m_gui->menuOpenRecent->setEnabled(!recentFiles.isEmpty());
        m_actionClearRecentFiles->setEnabled(!recentFiles.isEmpty());
    }

    LUAEditorMainWindow::~LUAEditorMainWindow(void)
    {
        removeEventFilter(this);

        LUAViewMessages::Bus::Handler::BusDisconnect();
        //ClientInterface::Handler::BusDisconnect();
        LUAEditorMainWindowMessages::Handler::BusDisconnect();
        LUABreakpointTrackerMessages::Handler::BusDisconnect();

        delete m_runner;
        azdestroy(m_gui);

    }

    void LUAEditorMainWindow::RestoreFolder()
    {
        m_workspace->RestoreFolder();
    }

    void LUAEditorMainWindow::OpenFolder(const QString& path)
    {
        m_workspace->OpenFolder(path);
    }

    void LUAEditorMainWindow::RememberScriptDirectory(const QString& file)
    {
        m_scriptDirectory = QFileInfo(file).absolutePath();
        QSettings().setValue("workspace/filePickerDirectory", m_scriptDirectory);
    }

    QString LUAEditorMainWindow::ScriptDirectory() const
    {
        if (!m_scriptDirectory.isEmpty() && QDir(m_scriptDirectory).exists())
        {
            return m_scriptDirectory;
        }
        const QString last = QSettings().value("workspace/filePickerDirectory").toString();
        return QDir::isAbsolutePath(last) && QDir(last).exists() ? last : QDir::homePath();
    }

    void LUAEditorMainWindow::OpenFile(const QString& path)
    {
        const QString file = DocumentPath(path);
        const AZStd::string assetId = file.toUtf8().constData();
        Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::Bus::Events::OnLoadDocument, assetId, true);
        const auto view = m_dOpenLUAView.find(assetId);
        if (view == m_dOpenLUAView.end() || !view->second.luaViewWidget()->m_Info.m_bDataIsLoaded)
        {
            return;
        }
        RememberScriptDirectory(file);
        AddRecentFile(file);
        UpdateOpenRecentMenu();
    }

    void LUAEditorMainWindow::OnSettings()
    {
        m_settingsDialog->show();
    }

    void LUAEditorMainWindow::OnLuaDocumentation()
    {
        QDesktopServices::openUrl(QUrl("https://www.lua.org/manual/" + m_luaVersion->Number() + "/"));
    }

    void LUAEditorMainWindow::OnMenuCloseCurrentWindow()
    {
        AzToolsFramework::FrameworkMessages::Bus::Broadcast(
            &AzToolsFramework::FrameworkMessages::Bus::Events::RequestMainWindowClose, ContextID);
    }

    void LUAEditorMainWindow::OnAutocompleteChanged(bool change)
    {
        m_bAutocompleteEnabled = change;
        m_gui->actionAutocomplete->blockSignals(true);
        m_gui->actionAutocomplete->setCheckable(true);
        m_gui->actionAutocomplete->setChecked(m_bAutocompleteEnabled);
        m_gui->actionAutocomplete->blockSignals(false);

        for (TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.begin(); viewInfoIter != m_dOpenLUAView.end(); ++viewInfoIter)
        {
            TrackedLUAView& viewInfo = viewInfoIter->second;
            viewInfo.luaViewWidget()->SetAutoCompletionEnabled(m_bAutocompleteEnabled);
        }
        //AZ_TracePrintf("LUA","change %d",change);
    }

    //////////////////////////////////////////////////////////////////////////

    void LUAEditorMainWindow::OnOpenLUAView(const DocumentInfo& docInfo)
    {
        //char output[64];
        //docInfo.m_assetId.ToString(output,AZ_ARRAY_SIZE(output),true,true);
        //AZ_TracePrintf(LUAEditorDebugName, AZStd::string::format("OnOpenLuaView %s = %s\n", (docInfo.m_assetName + ".lua").c_str(), output).c_str());

        show();

        //set focus if already created
        TrackedLUAViewMap::iterator viewIter = m_dOpenLUAView.find(docInfo.m_assetId);
        if (viewIter != m_dOpenLUAView.end())
        {
            viewIter->second.luaDockWidget()->show();
            viewIter->second.luaDockWidget()->raise();
            viewIter->second.luaViewWidget()->setFocus();
            return;
        }

        setAnimated(false);

        //make a new one
        LUADockWidget* luaDockWidget = aznew LUADockWidget(this->centralWidget());
        luaDockWidget->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);//do not add floatable!
        luaDockWidget->setAssetId(docInfo.m_assetId);
        LUAViewWidget* luaViewWidget = aznew LUAViewWidget();
        m_syntax->Track(luaViewWidget);
        connect(m_luaVersion, &LuaVersion::Changed, luaViewWidget, &LUAViewWidget::ReloadLuaVersion);
        luaViewWidget->SetLuaDockWidget(luaDockWidget);
        luaViewWidget->SetShowWhitespace(m_gui->actionShowWhitespace->isChecked());
        connect(m_gui->actionShowWhitespace, &QAction::toggled, luaViewWidget, &LUAViewWidget::SetShowWhitespace);
        luaDockWidget->setObjectName(QString::fromUtf8(docInfo.m_displayName.c_str()));

        luaViewWidget->setObjectName(QString::fromUtf8(docInfo.m_displayName.c_str()));
        luaDockWidget->setWidget(luaViewWidget);
        luaViewWidget->Initialize(docInfo);

        luaViewWidget->installEventFilter(this);

        if (m_dOpenLUAView.size() && !m_lastFocusedAssetId.empty())
        {
            viewIter = m_dOpenLUAView.find(m_lastFocusedAssetId);
            if (viewIter != m_dOpenLUAView.end())
            {
                qobject_cast<QMainWindow*>(this->centralWidget())->tabifyDockWidget(viewIter->second.luaDockWidget(), luaDockWidget);
            }
            else
            {
                qobject_cast<QMainWindow*>(this->centralWidget())->addDockWidget(static_cast<Qt::DockWidgetArea>(0x4), luaDockWidget, Qt::Horizontal);
            }
        }
        else
        {
            qobject_cast<QMainWindow*>(this->centralWidget())->addDockWidget(static_cast<Qt::DockWidgetArea>(0x4), luaDockWidget, Qt::Horizontal);
        }

        m_dOpenLUAView.insert(AZStd::make_pair(docInfo.m_assetId, TrackedLUAView(luaDockWidget, luaViewWidget, docInfo.m_assetId)));
        m_lastFocusedAssetId = docInfo.m_assetId;
        m_syntax->ShowCurrent();
        m_CtrlTabOrder.push_front(docInfo.m_assetId);
        //if (m_dOpenLUAView.size() == 1)
        {
            QApplication::processEvents();
        }

        AZ::SystemTickBus::QueueFunction(&LUAEditorMainWindow::OnDockWidgetLocationChanged, this, docInfo.m_assetId);

        luaDockWidget->show();
        luaDockWidget->raise();
        luaViewWidget->setFocus();

        connect(luaDockWidget, SIGNAL(visibilityChanged(bool)), luaViewWidget, SLOT(OnVisibilityChanged(bool)));

        SetEditContolsToAtLeastOneFileOpen();
        setAnimated(true);
    };

    void LUAEditorMainWindow::OnDockWidgetLocationChanged(const AZStd::string assetId)
    {
        // find the widget:
        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(assetId);
        if (viewInfoIter == m_dOpenLUAView.end())
        {
            return;
        }

        QTabBar* pBar = nullptr;

        // We need to find out what we are docked to in order for this to work correctly.
        // this function was added in, and I can't find anything similar that will let me do the same thing.
        // Without this, we lose the ability to have the right click -> close all but this.
        //QTabBar *pBar = qobject_cast<QMainWindow*>(this->centralWidget())->tabBar(viewInfoIter->second.luaDockWidget());

        if (!pBar)
        {
            return;
        }

        // have we ever done this already?
        if (pBar->documentMode() == false)
        {
            pBar->setDocumentMode(true);
            pBar->setElideMode(Qt::ElideNone); // do not elide!
            pBar->setTabsClosable(true);
            connect(pBar, &QTabBar::tabCloseRequested, this,
                [assetId, this]()
                {
                    AZ::SystemTickBus::QueueFunction(&LUAEditorMainWindow::RequestCloseDocument, this, assetId);
                });

            pBar->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(pBar,
                &QWidget::customContextMenuRequested,
                this,
                [assetId, this](const QPoint& point)
                {
                    this->showTabContextMenu(assetId, point);
                }
                );
        }
    }

    void LUAEditorMainWindow::showTabContextMenu(const AZStd::string& assetId, const QPoint& pos)
    {
        QTabBar* emitter = qobject_cast<QTabBar*>(sender());
        if (!emitter)
        {
            return;
        }

        int tabIdx = emitter->tabAt(pos);
        if (tabIdx < 0)
        {
            return;
        }

        m_currentTabContextMenuUUID = assetId;

        if (m_currentTabContextMenuUUID.empty())
        {
            return;
        }

        QMenu menu(this);
        menu.addAction("Close All Except This", this, SLOT(closeAllTabsExceptThisTabContextMenu()));
        menu.exec(emitter->mapToGlobal(pos));
    }

    void LUAEditorMainWindow::closeAllTabsExceptThisTabContextMenu()
    {
        if (m_currentTabContextMenuUUID.empty())
        {
            return;
        }

        for (TrackedLUAViewMap::iterator it = m_dOpenLUAView.begin(); it != m_dOpenLUAView.end(); ++it)
        {
            if (it->first != m_currentTabContextMenuUUID)
            {
                AZ::SystemTickBus::QueueFunction(&LUAEditorMainWindow::RequestCloseDocument, this, it->first);
            }
        }
        m_currentTabContextMenuUUID = "";
    }

    void LUAEditorMainWindow::OnOpenWatchView()
    {
        show();
        m_gui->watchDockWidget->show();
        m_gui->watchDockWidget->setFocus();
    }

    void LUAEditorMainWindow::OnOpenBreakpointsView()
    {
        show();
        m_gui->breakpointsDockWidget->show();
        m_gui->breakpointsDockWidget->raise();
        m_gui->breakpointsDockWidget->setFocus();
    }

    void LUAEditorMainWindow::OnOpenStackView()
    {
        show();
        m_gui->stackDockWidget->show();
        m_gui->stackDockWidget->raise();
        m_gui->stackDockWidget->setFocus();
    }

    void LUAEditorMainWindow::OnOpenLocalsView()
    {
        show();
        m_gui->localsDockWidget->show();
        m_gui->localsDockWidget->raise();
        m_gui->localsDockWidget->setFocus();
    }

    void LUAEditorMainWindow::OnOpenFindView(int index)
    {
        show();
        m_gui->findResultsDockWidget->show();
        m_gui->findResultsDockWidget->raise();
        m_gui->findResultsDockWidget->setFocus();
        m_gui->findTabWidget->setCurrentIndex(index);
    }

    void LUAEditorMainWindow::ResetSearchClicks()
    {
        m_dProcessFindListClicked.clear();
    }

    void LUAEditorMainWindow::MoveProgramCursor(const AZStd::string& assetId, int lineNumber)
    {
        m_gui->statusbar->clearMessage();
        if ((m_lastProgramCounterAssetId != assetId) && (!m_lastProgramCounterAssetId.empty()))
        {
            // the program counter has moved from one document to another.
            // remove it from the old one.
            TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(m_lastProgramCounterAssetId);

            if (viewInfoIter != m_dOpenLUAView.end())
            {
                TrackedLUAView& viewInfo = viewInfoIter->second;
                LUAViewWidget* pTextWidget = viewInfo.luaViewWidget();
                pTextWidget->UpdateCurrentExecutingLine(-1);
            }
        }

        m_lastProgramCounterAssetId = "";

        // now add it to the new one:
        {
            TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(assetId);

            if (viewInfoIter != m_dOpenLUAView.end())
            {
                TrackedLUAView& viewInfo = viewInfoIter->second;
                LUAViewWidget* pTextWidget = viewInfo.luaViewWidget();
                pTextWidget->UpdateCurrentExecutingLine(lineNumber);
                m_lastProgramCounterAssetId = assetId;
            }
        }

        if (lineNumber == -1)
        {
            m_lastProgramCounterAssetId = "";
        }
    }

    void LUAEditorMainWindow::MoveEditCursor(const AZStd::string& assetId, int lineNumber, bool withSelection)
    {
        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(assetId);

        if (viewInfoIter != m_dOpenLUAView.end())
        {
            TrackedLUAView& viewInfo = viewInfoIter->second;
            LUAViewWidget* pTextWidget = viewInfo.luaViewWidget();
            pTextWidget->UpdateCurrentEditingLine(lineNumber);
            if (withSelection)
            {
                pTextWidget->SetSelection(lineNumber, 0, lineNumber + 1, 0);
            }
        }
    }


    // debug menu items
    void LUAEditorMainWindow::LaunchScript(bool debug, const QString& previous)
    {
        const QString path = previous.isEmpty() ? m_runner->Entry(QString::fromUtf8(m_lastFocusedAssetId.c_str())) : previous;
        const AZStd::string id(path.toUtf8().constData());
        if (auto it = m_dOpenLUAView.find(id); it != m_dOpenLUAView.end())
        {
            auto* view = it->second.luaViewWidget();
            if (view->IsModified() || !QFileInfo::exists(path))
            {
                if (!view->IsReadOnly() && SyncDocumentToContext(id))
                {
                    Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::OnSaveDocument, id, false, false);
                }
                if (view->IsModified() || !QFileInfo::exists(path))
                {
                    QMessageBox::warning(this, tr("Launch failed"), tr("Could not save %1").arg(path));
                    return;
                }
            }
        }
        m_runner->Start(path, debug, *m_luaVersion);
    }

    void LUAEditorMainWindow::OnRemoteToolsEndpointListChanged()
    {
        const bool hasTarget = m_pTargetButton->HasTarget();
        m_gui->breakpointsWarning->setHidden(hasTarget);
        m_gui->stackWarning->setHidden(hasTarget);
        m_gui->watchWarning->setHidden(hasTarget);
        m_gui->localsWarning->setHidden(hasTarget);

        if (hasTarget)
            m_pTargetButton->ConnectToFirstTargetIfNotConnected();
    }

    void LUAEditorMainWindow::OnDebugExecute()
    {
        LaunchScript(false);
    }

    void LUAEditorMainWindow::OnDebugRestart()
    {
        m_runner->Restart();
    }

    // execution control
    void LUAEditorMainWindow::OnDebugToggleBreakpoint()
    {
        // current view
        LUAViewWidget* view = GetCurrentView();
        if (view)
        {
            // current line
            int line, index;
            view->GetCursorPosition(line, index);
            view->BreakpointToggle(line);
        }
    }

    void LUAEditorMainWindow::OnDebugContinueRunning()
    {
        if (m_StateTrack.atBreak)
        {
            LUAEditorDebuggerMessages::Bus::Broadcast(&LUAEditorDebuggerMessages::Bus::Events::DebugRunContinue);
        }
        else
        {
            LaunchScript(true);
        }
    }

    void LUAEditorMainWindow::OnDebugStepOver()
    {
        LUAEditorDebuggerMessages::Bus::Broadcast(&LUAEditorDebuggerMessages::Bus::Events::DebugRunStepOver);
    }

    void LUAEditorMainWindow::OnDebugStepIn()
    {
        LUAEditorDebuggerMessages::Bus::Broadcast(&LUAEditorDebuggerMessages::Bus::Events::DebugRunStepIn);
    }

    void LUAEditorMainWindow::OnDebugStepOut()
    {
        LUAEditorDebuggerMessages::Bus::Broadcast(&LUAEditorDebuggerMessages::Bus::Events::DebugRunStepOut);
    }

    //file menu

    void LUAEditorMainWindow::OnFileMenuOpen()
    {
        const auto files = QFileDialog::getOpenFileNames(this, tr("Open Lua Script"),
            ScriptDirectory(), tr("Lua scripts (*.lua);;All files (*)"));
        for (const auto& path : files)
        {
            OpenFile(path);
        }
    }

    void LUAEditorMainWindow::OnFileMenuNew()
    {
        AZStd::string assetId;
        if (!OnFileSaveDialog("", assetId))
        {
            return;
        }

        if (!QString::fromUtf8(assetId.c_str()).endsWith(".lua", Qt::CaseInsensitive))
        {
            assetId += ".lua";
        }

        if (QFileInfo::exists(assetId.c_str()))
        {
            OpenFile(assetId.c_str());
            return;
        }
        Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::Bus::Events::OnNewDocument, assetId);
        SetEditContolsToAtLeastOneFileOpen();
    }

    bool LUAEditorMainWindow::SyncDocumentToContext(const AZStd::string& assetId)
    {
        if (assetId.empty())
        {
            return false;
        }

        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(assetId);
        AZ_Assert(viewInfoIter != m_dOpenLUAView.end(), "OnFileMenuClose() : Cant find view Info.");
        TrackedLUAView& viewInfo = viewInfoIter->second;
        QByteArray viewBuffer = viewInfo.luaViewWidget()->GetText().toUtf8();
        AZStd::size_t viewSize = viewBuffer.size();

        Context_DocumentManagement::Bus::Broadcast(
            &Context_DocumentManagement::Bus::Events::UpdateDocumentData, assetId, viewBuffer.data(), viewSize);
        return true;
    }

    void LUAEditorMainWindow::OnFileMenuSave()
    {
        if (m_lastFocusedAssetId.empty())
        {
            return;
        }

        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(m_lastFocusedAssetId);
        AZ_Assert(viewInfoIter != m_dOpenLUAView.end(), "OnFileMenuSave() : Cant find view Info.");
        TrackedLUAView& viewInfo = viewInfoIter->second;

        if (viewInfo.luaViewWidget()->IsReadOnly())
        {
            return;
        }

        if (SyncDocumentToContext(m_lastFocusedAssetId))
        {
            Context_DocumentManagement::Bus::Broadcast(
                &Context_DocumentManagement::Bus::Events::OnSaveDocument, m_lastFocusedAssetId, false, false);
        }
    }

    void LUAEditorMainWindow::OnFileMenuSaveAs()
    {
        if (m_lastFocusedAssetId.empty())
        {
            return;
        }

        if (SyncDocumentToContext(m_lastFocusedAssetId))
        {
            bool saveSuccess = false;
            Context_DocumentManagement::Bus::BroadcastResult(
                saveSuccess, &Context_DocumentManagement::Bus::Events::OnSaveDocumentAs, m_lastFocusedAssetId, false);
        }
    }

    void LUAEditorMainWindow::OnFileMenuSaveAll()
    {
        for (TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.begin(); viewInfoIter != m_dOpenLUAView.end(); ++viewInfoIter)
        {
            TrackedLUAView& viewInfo = viewInfoIter->second;

            //has the views text changed?
            if (viewInfo.luaViewWidget()->IsReadOnly())
            {
                continue;
            }

            if (SyncDocumentToContext(viewInfo.luaViewWidget()->m_Info.m_assetId))
            {
                Context_DocumentManagement::Bus::Broadcast(
                    &Context_DocumentManagement::Bus::Events::OnSaveDocument, viewInfo.luaViewWidget()->m_Info.m_assetId, false, false);
            }
        }
    }

    void LUAEditorMainWindow::OnFileMenuReload()
    {
        if (m_lastFocusedAssetId.empty())
        {
            return;
        }

        auto currentView = GetCurrentView();
        if (!currentView)
        {
            return;
        }

        // if this view has been modified, prompt to be sure they want to lose the changes
        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(m_lastFocusedAssetId);
        if (viewInfoIter == m_dOpenLUAView.end())
        {
            return; // no such view, dafuq?
        }
        TrackedLUAView& viewInfo = viewInfoIter->second;

        //has the views text changed?
        if (viewInfo.luaViewWidget()->IsModified())
        {
            QMessageBox msgBox;
            msgBox.setText("This file has been modified.\nDo you really want to Reload and lose changes?");
            msgBox.setInformativeText(currentView->m_Info.m_assetName.c_str());
            msgBox.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
            msgBox.setDefaultButton(QMessageBox::Cancel);
            msgBox.setIcon(QMessageBox::Warning);
            int ret = msgBox.exec();
            if (ret != QMessageBox::Ok)
            {
                return;
            }
        }

        // Need to store this off for use on the reload since it will be cleared out/changed as part of the OnCloseDocument call
        AZStd::string asset = m_lastFocusedAssetId;

        Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::Bus::Events::OnCloseDocument, m_lastFocusedAssetId);
        Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::Bus::Events::OnLoadDocument, asset, true);

        //not sure about this... looks like legacy, may need to be removed?
        // instate the topmost tab as the current asset ID
        // so that the window we're going to reopen has something to tabify onto
        TrackedLUACtrlTabOrder::iterator tabIter = m_CtrlTabOrder.begin();
        if (tabIter != m_CtrlTabOrder.end())
        {
            m_lastFocusedAssetId = *tabIter;
        }
    }

    void LUAEditorMainWindow::OnFileMenuClose()
    {
        if (m_lastFocusedAssetId.empty())
        {
            return;
        }

        RequestCloseDocument(m_lastFocusedAssetId);
    }

    void LUAEditorMainWindow::OnFileMenuCloseAll()
    {
        for (TrackedLUAViewMap::iterator it = m_dOpenLUAView.begin(); it != m_dOpenLUAView.end(); ++it)
        {
            AZ::SystemTickBus::QueueFunction(&LUAEditorMainWindow::RequestCloseDocument, this, it->first);
        }
    }

    void LUAEditorMainWindow::OnFileMenuCloseAllExcept()
    {
        for (TrackedLUAViewMap::iterator it = m_dOpenLUAView.begin(); it != m_dOpenLUAView.end(); ++it)
        {
            if (it->first != m_lastFocusedAssetId)
            {
                AZ::SystemTickBus::QueueFunction(&LUAEditorMainWindow::RequestCloseDocument, this, it->first);
            }
        }
    }

    bool LUAEditorMainWindow::RequestCloseDocument(const AZStd::string assetId)
    {
        const auto it = m_dOpenLUAView.find(assetId);
        if (it == m_dOpenLUAView.end())
        {
            return true;
        }

        auto result = AzToolsFramework::SCDR_DiscardAndContinue;
        if (it->second.luaViewWidget()->IsModified())
        {
            AzToolsFramework::SaveChangesDialog dialog(this);
            dialog.exec();
            result = dialog.m_result;
        }

        if (result == AzToolsFramework::SCDR_DiscardAndContinue)
        {
            Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::Bus::Events::OnCloseDocument, assetId);
        }
        else if (result == AzToolsFramework::SCDR_Save && SyncDocumentToContext(assetId))
        {
            Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::Bus::Events::OnSaveDocument, assetId, true, false);
        }

        if (m_dOpenLUAView.contains(assetId))
        {
            // Cancel or a failed save must leave the same tab active for Save As.
            OnRequestFocusView(assetId);
            return false;
        }
        return true;
    }

    void LUAEditorMainWindow::OnCloseView(const AZStd::string& assetId)
    {
        //remove it from the tracking list
        setAnimated(false);
        TrackedLUAViewMap::iterator viewIter = m_dOpenLUAView.find(assetId);
        if (viewIter != m_dOpenLUAView.end())
        {
            viewIter->second.luaDockWidget()->deleteLater();
            m_dOpenLUAView.erase(viewIter);
            TrackedLUACtrlTabOrder::iterator tabIter = m_CtrlTabOrder.begin();
            while (tabIter != m_CtrlTabOrder.end())
            {
                if (*tabIter == assetId)
                {
                    m_CtrlTabOrder.erase(tabIter);
                    break;
                }

                ++tabIter;
            }
        }

        if (m_lastFocusedAssetId == assetId)
        {
            m_lastFocusedAssetId = "";
            m_syntax->ShowCurrent();
        }

        //if there are no open views then null out the last focused document it should be invalid now
        if (m_dOpenLUAView.empty())
        {
            m_lastFocusedAssetId = "";
            SetEditContolsToNoFilesOpen();

            AZ_TracePrintf(LUAEditorDebugName, AZStd::string::format("Last Focused Document ID to nullptr\n").c_str());
        }
        setAnimated(true);
    }

    void SendKeys(QWidget* pWidget, Qt::Key keyToSend, Qt::KeyboardModifiers modifiers, QAction* pActionToDisable)
    {
        if (!pWidget)
        {
            return;
        }

        if (pActionToDisable)
        {
            pActionToDisable->setDisabled(true);
        }
        QKeyEvent PressIt(QEvent::KeyPress, keyToSend, modifiers);
        QKeyEvent ReleaseIt(QEvent::KeyRelease, keyToSend, modifiers);
        QApplication::sendEvent(pWidget, &PressIt);
        QApplication::sendEvent(pWidget, &ReleaseIt);
        if (pActionToDisable)
        {
            pActionToDisable->setDisabled(false);
        }
    }

    //edit menu
    void LUAEditorMainWindow::OnEditMenuUndo()
    {
        SendKeys(QApplication::focusWidget(), Qt::Key_Z, Qt::ControlModifier, m_gui->actionUndo);
    }

    void LUAEditorMainWindow::OnEditMenuRedo()
    {
        const auto combo = QKeySequence(QKeySequence::Redo)[0];
        SendKeys(QApplication::focusWidget(), combo.key(), combo.keyboardModifiers(), m_gui->actionRedo);
    }

    void LUAEditorMainWindow::OnEditMenuCut()
    {
        auto currentView = GetCurrentView();
        if (!currentView || currentView->IsReadOnly())
        {
            return;
        }

        int lineFrom;
        int indexFrom;
        int lineTo;
        int indexTo;
        currentView->GetSelection(lineFrom, indexFrom, lineTo, indexTo);
        // on no selection
        if (lineFrom == -1)
        {
            // get the line and strip the whitespace
            currentView->GetCursorPosition(lineFrom, indexFrom);
            currentView->SetSelection(lineFrom, 0, lineFrom + 1, 0);
            QString cutThis = currentView->GetLineText(lineFrom);
            QString finalCut = cutThis.simplified();
            if (!finalCut.length())
            {
                // if the string is now empty, then it was all whitespace and so remove it but not to clipboard
                currentView->RemoveSelectedText();
                return;
            }
        }

        // drop through to standard cut to clipboard handling with the original or our newly selected line(s)
        currentView->Cut();
    }

    void LUAEditorMainWindow::OnEditMenuCopy()
    {
        auto currentView = GetCurrentView();
        if (!currentView)
        {
            return;
        }

        int lineFrom;
        int indexFrom;
        int lineTo;
        int indexTo;
        bool wasSelected = true;
        currentView->GetSelection(lineFrom, indexFrom, lineTo, indexTo);
        // on no selection, force this one line
        if (lineFrom == -1)
        {
            wasSelected = false;
            currentView->GetCursorPosition(lineFrom, indexFrom);
            currentView->SetSelection(lineFrom, 0, lineFrom + 1, 0);
        }

        currentView->Copy();

        if (!wasSelected)
        {
            currentView->SetCursorPosition(lineFrom, indexFrom);
        }
    }

    void LUAEditorMainWindow::OnEditMenuPaste()
    {
        SendKeys(QApplication::focusWidget(), Qt::Key_V, Qt::ControlModifier, m_gui->actionPaste);
    }

    void LUAEditorMainWindow::OnEditMenuFind()
    {
        m_ptrFindDialog->SaveState();
        m_ptrFindDialog->show();
        m_ptrFindDialog->SetAnyDocumentsOpen(m_StateTrack.atLeastOneFileOpen);
        m_ptrFindDialog->SetToFindInAllOpen(false);
        m_ptrFindDialog->SetNewSearchStarting();
        m_ptrFindDialog->ResetSearch();
        m_ptrFindDialog->activateWindow();
        m_ptrFindDialog->raise();
    }

    void LUAEditorMainWindow::OnEditMenuReplace()
    {
        m_ptrFindDialog->SaveState();
        m_ptrFindDialog->show();
        m_ptrFindDialog->SetAnyDocumentsOpen(m_StateTrack.atLeastOneFileOpen);
        m_ptrFindDialog->SetToFindInAllOpen(false);
        m_ptrFindDialog->SetNewSearchStarting();
        m_ptrFindDialog->ResetSearch();
        m_ptrFindDialog->activateWindow();
        m_ptrFindDialog->raise();
    }

    void LUAEditorMainWindow::OnEditMenuFindInAllOpen()
    {
        m_ptrFindDialog->SaveState();
        m_ptrFindDialog->show();
        m_ptrFindDialog->SetAnyDocumentsOpen(m_StateTrack.atLeastOneFileOpen);
        m_ptrFindDialog->SetToFindInAllOpen(true);
        m_ptrFindDialog->SetNewSearchStarting();
        m_ptrFindDialog->ResetSearch();
        m_ptrFindDialog->activateWindow();
        m_ptrFindDialog->raise();
    }

    void LUAEditorMainWindow::OnEditMenuReplaceInAllOpen()
    {
        m_ptrFindDialog->SaveState();
        m_ptrFindDialog->show();
        m_ptrFindDialog->SetAnyDocumentsOpen(m_StateTrack.atLeastOneFileOpen);
        m_ptrFindDialog->SetToFindInAllOpen(true);
        m_ptrFindDialog->SetNewSearchStarting();
        m_ptrFindDialog->ResetSearch();
        m_ptrFindDialog->activateWindow();
        m_ptrFindDialog->raise();
    }

    void LUAEditorMainWindow::OnEditMenuFindLocal()
    {
        m_ptrFindDialog->SaveState();
        m_ptrFindDialog->SetAnyDocumentsOpen(m_StateTrack.atLeastOneFileOpen);
        m_ptrFindDialog->SetToFindInAllOpen(false);
        m_ptrFindDialog->SetNewSearchStarting(true, true);
        m_ptrFindDialog->OnFindNext();
    }

    void LUAEditorMainWindow::OnEditMenuFindLocalReverse()
    {
        m_ptrFindDialog->SaveState();
        m_ptrFindDialog->SetAnyDocumentsOpen(m_StateTrack.atLeastOneFileOpen);
        m_ptrFindDialog->SetToFindInAllOpen(false);
        m_ptrFindDialog->SetNewSearchStarting(true, false);
        m_ptrFindDialog->OnFindNext();
    }

    void LUAEditorMainWindow::OnEditMenuFindNext()
    {
        if (m_ptrFindDialog)
        {
            m_ptrFindDialog->OnFindNext();
        }
    }

    void LUAEditorMainWindow::OnEditMenuGoToLine()
    {
        auto currentView = GetCurrentView();
        if (!currentView)
        {
            return;
        }

        LUAEditorGoToLineDialog dlg(this);

        int lineNumber = 0, lineColumn = 0;
        currentView->GetCursorPosition(lineNumber, lineColumn);
        dlg.setLineNumber(lineNumber, lineColumn);

        if (dlg.exec() != QDialog::Rejected)
        {
            lineNumber = dlg.getLineNumber();
            lineColumn = dlg.getColumnNumber();

            currentView->SetCursorPosition(lineNumber, lineColumn);
        }
    }

    void LUAEditorMainWindow::OnEditMenuFoldAll()
    {
        if (auto currentView = GetCurrentView())
        {
            currentView->FoldAll();
        }
    }

    void LUAEditorMainWindow::OnEditMenuUnfoldAll()
    {
        if (auto currentView = GetCurrentView())
        {
            currentView->UnfoldAll();
        }
    }

    void LUAEditorMainWindow::OnEditMenuSelectAll()
    {
        if (auto currentView = GetCurrentView())
        {
            currentView->SelectAll();
        }
    }
    void LUAEditorMainWindow::OnEditMenuSelectToBrace()
    {
        if (auto currentView = GetCurrentView())
        {
            currentView->SelectToMatchingBrace();
        }
    }

    void LUAEditorMainWindow::OnCommentSelectedBlock()
    {
        if (auto* view = GetCurrentView(); view && !view->IsReadOnly())
        {
            view->CommentSelectedLines();
        }
    }

    void LUAEditorMainWindow::OnUnCommentSelectedBlock()
    {
        if (auto* view = GetCurrentView(); view && !view->IsReadOnly())
        {
            view->UncommentSelectedLines();
        }
    }

    void LUAEditorMainWindow::OnEditMenuTransposeUp()
    {
        if (auto* view = GetCurrentView(); view && !view->IsReadOnly())
        {
            view->MoveSelectedLinesUp();
        }
    }

    void LUAEditorMainWindow::OnEditMenuTransposeDn()
    {
        if (auto* view = GetCurrentView(); view && !view->IsReadOnly())
        {
            view->MoveSelectedLinesDn();
        }
    }

    void LUAEditorMainWindow::OnViewMenuBreakpoints()
    {
        OnOpenBreakpointsView();
    }

    void LUAEditorMainWindow::OnViewMenuStack()
    {
        OnOpenStackView();
    }

    void LUAEditorMainWindow::OnViewMenuLocals()
    {
        OnOpenLocalsView();
    }

    void LUAEditorMainWindow::OnViewMenuWatch()
    {
        OnOpenWatchView();
    }

    void LUAEditorMainWindow::OnViewMenuFind1()
    {
        OnOpenFindView(0);
    }

    void LUAEditorMainWindow::OnViewMenuFind2()
    {
        OnOpenFindView(1);
    }

    void LUAEditorMainWindow::OnViewMenuFind3()
    {
        OnOpenFindView(2);
    }

    void LUAEditorMainWindow::OnViewMenuFind4()
    {
        OnOpenFindView(3);
    }

    void LUAEditorMainWindow::OnViewMenuResetZoom()
    {
        if (auto currentView = GetCurrentView())
        {
            currentView->ResetZoom();
        }
    }

    // when the Editor Main window is requested to close, it is not destroyed.

    //////////////////////////////////////////////////////////////////////////
    // Qt Events
    void LUAEditorMainWindow::closeEvent(QCloseEvent* event)
    {
        OnMenuCloseCurrentWindow();
        event->ignore();
    }

    bool LUAEditorMainWindow::OnGetPermissionToShutDown()
    {
        bool willShutDown = true;

        AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::OnGetPermissionToShutDown()\n");

        for (TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.begin(); viewInfoIter != m_dOpenLUAView.end(); ++viewInfoIter)
        {
            TrackedLUAView& viewInfo = viewInfoIter->second;

            //have the views' text changed?
            if (viewInfo.luaViewWidget()->IsModified())
            {
                this->show();
                viewInfo.luaDockWidget()->show();
                viewInfo.luaDockWidget()->raise();

                AzToolsFramework::SaveChangesDialog dialog(this);
                dialog.exec();
                AzToolsFramework::SaveChangesDialogResult dr = dialog.m_result;

                if (dr == AzToolsFramework::SCDR_Save)
                {
                    if (!SyncDocumentToContext(viewInfo.luaViewWidget()->m_Info.m_assetId))
                    {
                        AZ_Warning(LUAEditorDebugName, false, "Could not sync doc data before closing it, data may be lost.");
                        willShutDown = false;
                        AZ_TracePrintf(LUAEditorInfoName, "                            SyncDocumentToContext() failure\n");
                        break;
                    }

                    AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::OnGetPermissionToShutDown() SAVING %s\n", viewInfo.luaViewWidget()->m_Info.m_assetName.c_str());

                    Context_DocumentManagement::Bus::Broadcast(
                        &Context_DocumentManagement::Bus::Events::OnSaveDocument, viewInfo.luaViewWidget()->m_Info.m_assetId, false, false);
                    if (viewInfo.luaViewWidget()->IsModified())
                    {
                        willShutDown = false;
                        break;
                    }
                }
                else if (dr == AzToolsFramework::SCDR_DiscardAndContinue)
                {
                    //the user has chosen to continue and lose changes
                    if (viewInfo.luaViewWidget()->m_Info.m_bUntitledDocument)
                    {
                        AZ_TracePrintf(LUAEditorDebugName, "                            Forced close\n");

                        // all untitled documents are force closed to clear any tracked states that will be serialized by their trackers
                        Context_DocumentManagement::Bus::Broadcast(
                            &Context_DocumentManagement::Bus::Events::OnCloseDocument, viewInfo.luaViewWidget()->m_Info.m_assetId);
                        viewInfoIter = m_dOpenLUAView.begin();
                    }
                    else // all titled (i.e. preexisting or saved files, simply reload
                    {
                        AZ_TracePrintf(LUAEditorDebugName, "                            Forced reload\n");

                        Context_DocumentManagement::Bus::Broadcast(
                            &Context_DocumentManagement::Bus::Events::OnReloadDocument, viewInfo.luaViewWidget()->m_Info.m_assetId);
                        viewInfoIter = m_dOpenLUAView.begin();
                    }
                }
                else
                {
                    //the user has canceled the close
                    willShutDown = false;
                    break;
                }
            }
        }
        
        return willShutDown;
    }

    void LUAEditorMainWindow::SaveWindowState()
    {
        // build state and store it.

        auto newState = AZ::UserSettings::CreateFind<LUAEditorMainWindowSavedState>(AZ_CRC_CE("LUA EDITOR MAIN WINDOW STATE"), AZ::UserSettings::CT_LOCAL);
        m_workspace->SaveExpansion();
        // Docks belong to this QMainWindow, but the title bar wrapper owns
        // the window's screen position, size and maximized state.
        newState->Init(saveState(), window()->saveGeometry());
        newState->m_hasFrameGeometry = true;

        newState->m_bAutocompleteEnabled = m_bAutocompleteEnabled;

        // gather and store the open files in tab order
        newState->m_openAssetIds.clear();

        // the following is experimental, apparently widget child order doesn't match tab order, which is unfortunate
        QList<QDockWidget*> dockWidgets = qobject_cast<QMainWindow*>(this->centralWidget())->findChildren<QDockWidget*>();
        QList<QDockWidget*>::iterator qlit = dockWidgets.begin();
        while (qlit != dockWidgets.end())
        {
            LUADockWidget* ldw = qobject_cast<LUADockWidget*>(*qlit);
            if (ldw)
            {
                TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(ldw->assetId());

                if (viewInfoIter != m_dOpenLUAView.end())
                {
                    TrackedLUAView& viewInfo = viewInfoIter->second;
                    newState->m_openAssetIds.push_back(viewInfo.luaViewWidget()->m_Info.m_assetId);
                    AZ_TracePrintf(LUAEditorDebugName, "  -  TAB Saved %s\n", viewInfo.luaViewWidget()->m_Info.m_assetName.c_str());
                }
            }
            qlit++;
        }

        m_gui->m_logPanel->SaveState();

        auto savedState = AZ::UserSettings::CreateFind<AzToolsFramework::MainWindowSavedState>(AZ_CRC_CE("INNER_LUA_WINDOW"), AZ::UserSettings::CT_LOCAL);
        if (savedState)
        {
            // restore state.
            QMainWindow* pMainWindow = static_cast<QMainWindow*>(centralWidget());
            savedState->Init(pMainWindow->saveState(), pMainWindow->saveGeometry());
        }
    }

    void LUAEditorMainWindow::OnLogTabsReset()
    {
        m_gui->m_logPanel->AddLogTab(AzToolsFramework::LogPanel::TabSettings("Lua Editor", "Lua Editor", ""));
    }

    void LUAEditorMainWindow::RestoreWindowState() // call this after you have rebuilt everything.
    {
        if (!m_gui->m_logPanel->LoadState())
        {
            OnLogTabsReset();
        }

        // load the state from our state block:
        auto pEditorMainSavedState = AZ::UserSettings::Find<LUAEditorMainWindowSavedState>(AZ_CRC_CE("LUA EDITOR MAIN WINDOW STATE"), AZ::UserSettings::CT_LOCAL);
        if (pEditorMainSavedState)
        {
            QByteArray editorGeomData((const char*)pEditorMainSavedState->m_windowGeometry.data(), (int)pEditorMainSavedState->m_windowGeometry.size());
            QByteArray editorStateData((const char*)pEditorMainSavedState->GetWindowState().data(), (int)pEditorMainSavedState->GetWindowState().size());

            const bool restoreFiles = WorkspacePreferences::Load().restoreOpenFiles;
            if (restoreFiles)
            {
                for (const auto& assetId : pEditorMainSavedState->m_openAssetIds)
                {
                    Context_DocumentManagement::Bus::Broadcast(&Context_DocumentManagement::Bus::Events::OnLoadDocument, assetId, false);
                }
            }

            if (pEditorMainSavedState->m_hasFrameGeometry || isWindow())
            {
                window()->restoreGeometry(editorGeomData);
            }
            else
            {
                // Older profiles saved this child widget. Keep its size, but
                // don't let Qt's screen bounds move it away from the title bar.
                const QPoint offset = pos();
                restoreGeometry(editorGeomData);
                move(offset);
            }
            restoreState(editorStateData);

            m_bAutocompleteEnabled = pEditorMainSavedState->m_bAutocompleteEnabled;
            OnAutocompleteChanged(m_bAutocompleteEnabled);

            auto pWindowSavedState = AZ::UserSettings::Find<AzToolsFramework::MainWindowSavedState>(AZ_CRC_CE("INNER_LUA_WINDOW"), AZ::UserSettings::CT_LOCAL);
            if (restoreFiles && pWindowSavedState)
            {
                // restore state.
                QByteArray windowGeomData((const char*)pWindowSavedState->m_windowGeometry.data(), (int)pWindowSavedState->m_windowGeometry.size());
                QByteArray windowStateData((const char*)pWindowSavedState->GetWindowState().data(), (int)pWindowSavedState->GetWindowState().size());
                QMainWindow* pMainWindow = static_cast<QMainWindow*>(centralWidget());
                pMainWindow->restoreState(windowStateData);
            }
        }
        else
        {
            // default state!
        }
    }

    LUAViewWidget*  LUAEditorMainWindow::GetCurrentView()
    {
        if (m_lastFocusedAssetId.empty())
        {
            return nullptr;
        }

        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(m_lastFocusedAssetId);
        AZ_Assert(viewInfoIter != m_dOpenLUAView.end(), "OnFileMenuClose() : Cant find view Info.");
        TrackedLUAView& viewInfo = viewInfoIter->second;
        return viewInfo.luaViewWidget();
    }

    AZStd::vector<LUAViewWidget*> LUAEditorMainWindow::GetAllViews()
    {
        AZStd::vector<LUAViewWidget*> dViews;
        for (TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.begin(); viewInfoIter != m_dOpenLUAView.end(); ++viewInfoIter)
        {
            dViews.push_back(viewInfoIter->second.luaViewWidget());
        }

        return dViews;
    }

    FindResults*  LUAEditorMainWindow::GetFindResultsWidget(int index)
    {
        switch (index)
        {
        case 0:
            return m_gui->m_findResults1;
        case 1:
            return m_gui->m_findResults2;
        case 2:
            return m_gui->m_findResults3;
        case 3:
            return m_gui->m_findResults4;
        }

        return nullptr;
    }

    void LUAEditorMainWindow::SetCurrentFindListWidget(int index)
    {
        AZ_Assert(index >= 0 && index < 4, "Only 4 find windows currently");
        m_gui->findTabWidget->setCurrentIndex(index);
    }

    void LUAEditorMainWindow::OnFindResultClicked(FindResultsBlockInfo result)
    {
        if (OnRequestFocusView(result.m_assetId))
        {
            LUAViewWidget* pLUAViewWidget = GetCurrentView();
            if (!pLUAViewWidget)
            {
                return;
            }

            pLUAViewWidget->SetCursorPosition(result.m_lineNumber, result.m_firstMatchPosition);
        }
        else
        {
            const QString path = QString::fromUtf8(result.m_assetId.c_str());
            if (QFileInfo(path).isFile())
            {
                // OnDataLoadedAndSet restores the position once loading completes.
                m_dProcessFindListClicked.push_back(result);
                OpenFile(path);
            }
            else
            {
                statusBar()->showMessage(tr("File not found. %1").arg(path), 5000);
            }
        }
    }

    void LUAEditorMainWindow::OnDataLoadedAndSet(const DocumentInfo& info, LUAViewWidget* pLUAViewWidget)
    {
        for (auto iter = m_dProcessFindListClicked.begin(); iter != m_dProcessFindListClicked.end(); ++iter)
        {
            if (iter->m_assetId == info.m_assetId)
            {
                AZ_Assert(iter->m_assignAssetId, "m_assignAssetId was never set");
                iter->m_assetId = pLUAViewWidget->m_Info.m_assetId;
                iter->m_assignAssetId(info.m_assetName, pLUAViewWidget->m_Info.m_assetId);

                AZ::SystemTickBus::QueueFunction(&LUAEditorMainWindow::OnFindResultClicked, this, *iter);
                m_dProcessFindListClicked.erase(iter);
                return;
            }
        }
    }

    bool LUAEditorMainWindow::OnFileSaveDialog(const AZStd::string& assetName, AZStd::string& newAssetName)
    {
        const QString name = QFileDialog::getSaveFileName(this, tr("Save File {%1}").arg(QString::fromUtf8(assetName.c_str())),
            ScriptDirectory(), QString("*.lua"));
        if (name.isEmpty())
        {
            return false;
        }

        RememberScriptDirectory(name);
        newAssetName = DocumentPath(name).toUtf8().constData();

        return true;
    }

    bool LUAEditorMainWindow::OnFileSaveAsDialog(const AZStd::string& assetName, AZStd::string& newAssetName)
    {
        return OnFileSaveDialog(assetName, newAssetName);
    }

    //////////////////////////////////////////////////////////////////////////
    // LUAEditorMainWindow Messages
    void LUAEditorMainWindow::OnFocusInEvent(const AZStd::string& assetId)
    {
        // A closed dock can still receive focus while it awaits deleteLater().
        if (!m_dOpenLUAView.contains(assetId))
        {
            return;
        }

        m_lastFocusedAssetId = assetId;
        m_syntax->ShowCurrent();

        if (!m_bIgnoreFocusRequests)
        {
            SetGUIToMatch(m_StateTrack);
        }
    }

    void LUAEditorMainWindow::OnFocusOutEvent(const AZStd::string&)
    {
    }

    bool LUAEditorMainWindow::OnRequestFocusView(const AZStd::string& assetId)
    {
        TrackedLUAViewMap::iterator viewIter = m_dOpenLUAView.find(assetId);
        if (viewIter != m_dOpenLUAView.end())
        {
            viewIter->second.luaDockWidget()->show();
            viewIter->second.luaDockWidget()->raise();
            viewIter->second.luaViewWidget()->RegainFocusFinal();
            // A background window need not receive a native focus event.
            // Commands must still follow the tab we just selected.
            OnFocusInEvent(viewIter->first);
            return true;
        }
        return false;
    }

    void LUAEditorMainWindow::OnDocumentInfoUpdated(const DocumentInfo& docInfo)
    {
        TrackedLUAViewMap::iterator viewIter = m_dOpenLUAView.find(docInfo.m_assetId);
        if (viewIter != m_dOpenLUAView.end())
        {
            auto* view = viewIter->second.luaViewWidget();
            view->OnDocumentInfoUpdated(docInfo);
            if (m_lastFocusedAssetId == docInfo.m_assetId)
            {
                m_gui->actionSave->setEnabled(!view->IsReadOnly());
            }
        }
    }

    // preliminaries for making the debug action buttons context sensitive
    void LUAEditorMainWindow::BreakpointsUpdate(const LUAEditor::BreakpointMap& uniqueBreakpoints)
    {
        (void)uniqueBreakpoints;
    }

    void LUAEditorMainWindow::BreakpointHit(const LUAEditor::Breakpoint& breakpoint)
    {
        (void)breakpoint;
        SetDebugControlsToAtBreak();
    }

    void LUAEditorMainWindow::BreakpointResume()
    {
        SetDebugControlsToRunning();
    }

    //////////////////////////////////////////////////////////////////////////
    // externally driven context sensitive widget states
    void LUAEditorMainWindow::SetDebugControlsToInitial()
    {
        m_StateTrack.Init();
        SetGUIToMatch(m_StateTrack);
    }
    void LUAEditorMainWindow::SetDebugControlsToRunning()
    {
        AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::SetDebugControlsToRunning()\n");

        m_StateTrack.scriptRunning = true;
        m_StateTrack.atBreak = false;
        m_StateTrack.hasExecuted = true;
        SetGUIToMatch(m_StateTrack);

        if (!m_lastFocusedAssetId.empty())
        {
            TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(m_lastFocusedAssetId);
            AZ_Assert(viewInfoIter != m_dOpenLUAView.end(), "OnFileMenuClose() : Cant find view Info.");
            TrackedLUAView& viewInfo = viewInfoIter->second;
            viewInfo.luaViewWidget()->UpdateCurrentExecutingLine(-1);
        }

        LUAEditor::LUAStackTrackerMessages::Bus::Broadcast(&LUAEditor::LUAStackTrackerMessages::Bus::Events::StackClear);
    }
    void LUAEditorMainWindow::SetDebugControlsToAtBreak()
    {
        AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::SetDebugControlsToAtBreak()\n");

        m_StateTrack.scriptRunning = false;
        m_StateTrack.atBreak = true;
        m_StateTrack.hasExecuted = true;
        SetGUIToMatch(m_StateTrack);
    }
    void LUAEditorMainWindow::SetEditContolsToNoFilesOpen()
    {
        m_StateTrack.atLeastOneFileOpen = false;
        SetGUIToMatch(m_StateTrack);
    }
    void LUAEditorMainWindow::SetEditContolsToAtLeastOneFileOpen()
    {
        m_StateTrack.atLeastOneFileOpen = true;
        SetGUIToMatch(m_StateTrack);
    }

    void LUAEditorMainWindow::OnConnectedToTarget()
    {
        AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::OnConnectedToTarget()\n");

        m_StateTrack.targetConnected = true;
        m_runner->SetConnected(true);
        m_StateTrack.debuggerAttached = false;
        m_StateTrack.scriptRunning = false;
        m_StateTrack.atBreak = false;
        m_StateTrack.hasExecuted = false;
        SetGUIToMatch(m_StateTrack);
    }
    void LUAEditorMainWindow::OnDisconnectedFromTarget()
    {
        AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::OnDisconnectedFromTarget()\n");

        m_StateTrack.targetConnected = false;
        m_runner->SetConnected(false);
        m_StateTrack.debuggerAttached = false;
        m_StateTrack.scriptRunning = false;
        m_StateTrack.atBreak = false;
        m_StateTrack.hasExecuted = false;
        SetGUIToMatch(m_StateTrack);
    }
    void LUAEditorMainWindow::OnConnectedToDebugger()
    {
        AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::OnConnectedToDebugger()\n");

        m_StateTrack.debuggerAttached = true;
        m_StateTrack.scriptRunning = false;
        m_StateTrack.atBreak = false;
        m_StateTrack.hasExecuted = false;
        SetGUIToMatch(m_StateTrack);
    }
    void LUAEditorMainWindow::OnDisconnectedFromDebugger()
    {
        AZ_TracePrintf(LUAEditorDebugName, "LUAEditorMainWindow::OnDisconnectedFromDebugger()\n");

        m_StateTrack.debuggerAttached = false;
        m_StateTrack.scriptRunning = false;
        m_StateTrack.atBreak = false;
        m_StateTrack.hasExecuted = false;
        SetGUIToMatch(m_StateTrack);
    }
    void LUAEditorMainWindow::Repaint()
    {
        SetGUIToMatch(m_StateTrack);

        const AZStd::vector<LUAViewWidget*>& allViews = GetAllViews();
        for (LUAViewWidget* view : allViews)
        {
            view->UpdateFont();
        }
    }
    void LUAEditorMainWindow::OnExecuteScriptResult(bool success)
    {
        if (success)
        {
            m_StateTrack.hasExecuted = true;
            SetDebugControlsToRunning();
        }
    }

    void LUAEditorMainWindow::SetGUIToMatch(StateTrack& track)
    {
        if (track.atLeastOneFileOpen)
        {
            auto* view = GetCurrentView();
            m_gui->actionSave->setEnabled(view && !view->IsReadOnly());
            m_gui->actionClose->setEnabled(true);
            m_gui->actionSaveAll->setEnabled(true);
            m_gui->actionUndo->setEnabled(true);
            m_gui->actionRedo->setEnabled(true);
            m_gui->actionCut->setEnabled(true);
            m_gui->actionCopy->setEnabled(true);
            m_gui->actionPaste->setEnabled(true);
            m_gui->actionSaveAs->setEnabled(true);
            m_gui->actionGoToLine->setEnabled(true);
            m_gui->action_togglebreak->setEnabled(true);
        }
        else
        {
            m_gui->actionSave->setEnabled(false);
            m_gui->actionClose->setEnabled(false);
            m_gui->actionSaveAll->setEnabled(false);
            m_gui->actionUndo->setEnabled(false);
            m_gui->actionRedo->setEnabled(false);
            m_gui->actionCut->setEnabled(false);
            m_gui->actionCopy->setEnabled(false);
            m_gui->actionPaste->setEnabled(false);
            m_gui->actionSaveAs->setEnabled(false);
            m_gui->actionGoToLine->setEnabled(false);
            m_gui->action_togglebreak->setEnabled(false);
        }

        // special handling for the watches
        m_gui->watchDockWidget->setEnabled(false);
        if (track.debuggerAttached)
        {
            m_gui->watchDockWidget->setEnabled(true);
        }

        if ((!track.targetConnected) || (!track.debuggerAttached))
        {
            // turn off any little yellow arrows (QScintilla)
            TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(m_lastFocusedAssetId);
            if (viewInfoIter != m_dOpenLUAView.end())
            {
                TrackedLUAView& viewInfo = viewInfoIter->second;
                if (viewInfo.luaViewWidget())
                {
                    viewInfo.luaViewWidget()->UpdateCurrentExecutingLine(-1);
                }
            }
        }

        const bool canLaunch = !m_runner->IsBusy() && !track.targetConnected && (track.atLeastOneFileOpen || m_runner->HasEntry());
        const bool paused = track.debuggerAttached && track.atBreak;
        m_pContextButton->setEnabled(track.targetConnected);
        m_pDebugAttachmentButton->setEnabled(track.targetConnected);
        m_gui->action_execute->setEnabled(canLaunch);
        m_gui->action_continue->setEnabled(canLaunch || paused);
        m_gui->action_continue->setText(paused ? tr("&Continue") : tr("&Debug Script"));
        m_gui->action_stepover->setEnabled(paused);
        m_gui->action_stepin->setEnabled(paused);
        m_gui->action_stepout->setEnabled(paused);
        m_gui->actionRestart->setEnabled(m_runner->CanRestart() && (!track.targetConnected || m_runner->IsBusy()));
        m_stopAction->setEnabled(m_runner->IsBusy());
    }

    bool LUAEditorMainWindow::HasAtLeastOneFileOpen() const
    {
        return m_StateTrack.atLeastOneFileOpen;
    }

    bool LUAEditorMainWindow::eventFilter(QObject* obj, QEvent* event)
    {
        (void)obj;

        if (event->type() == QEvent::KeyPress)
        {
            QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
            if (keyEvent->key() == Qt::Key_C && (keyEvent->modifiers() & Qt::ControlModifier))
            {
                OnEditMenuCopy();
                return true;
            }
            else if (keyEvent->key() == Qt::Key_X && (keyEvent->modifiers() & Qt::ControlModifier))
            {
                OnEditMenuCut();
                return true;
            }
        }
        else if (event->type() == QEvent::KeyRelease)
        {
            QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
            if (keyEvent->key() == Qt::Key_Control)
            {
                m_StoredTabAssetId = "";
            }
        }

        //return QObject::eventFilter(obj, event);
        return false;
    }

    void LUAEditorMainWindow::OnTabForwards()
    {
        TrackedLUACtrlTabOrder::iterator tabIter = m_CtrlTabOrder.begin();
        while (tabIter != m_CtrlTabOrder.end())
        {            
            if (*tabIter == m_lastFocusedAssetId)
            {
                break;
            }
            tabIter++;
        }

        if (tabIter == m_CtrlTabOrder.begin())
        {
            tabIter = m_CtrlTabOrder.end();
            --tabIter;
        }
        else
        {
            --tabIter;
        }

        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(*tabIter);
        if (viewInfoIter != m_dOpenLUAView.end())
        {
            viewInfoIter->second.luaDockWidget()->show();
            viewInfoIter->second.luaDockWidget()->raise();
            viewInfoIter->second.luaViewWidget()->setFocus();
            m_lastFocusedAssetId = *tabIter;
        }
    }

    void LUAEditorMainWindow::OnTabBackwards()
    {        
        TrackedLUACtrlTabOrder::iterator tabIter = m_CtrlTabOrder.begin();
        while (tabIter != m_CtrlTabOrder.end())
        {
            if (*tabIter == m_lastFocusedAssetId)
            {
                break;
            }
            tabIter++;
        }

        if (tabIter == m_CtrlTabOrder.end())
        {
            return;
        }

        tabIter++;
        if (tabIter == m_CtrlTabOrder.end())
        {
            tabIter = m_CtrlTabOrder.begin();
            
        }
      
        TrackedLUAViewMap::iterator viewInfoIter = m_dOpenLUAView.find(*tabIter);
        if (viewInfoIter != m_dOpenLUAView.end())
        {
            viewInfoIter->second.luaDockWidget()->show();
            viewInfoIter->second.luaDockWidget()->raise();
            viewInfoIter->second.luaViewWidget()->setFocus();
            m_lastFocusedAssetId = *tabIter;
        }
    }

    void LUAEditorMainWindow::dragEnterEvent(QDragEnterEvent* pEvent)
    {
        if (!pEvent->mimeData()->hasUrls())
        {
            return;
        }

        pEvent->acceptProposedAction();
    }

    void LUAEditorMainWindow::dropEvent(QDropEvent* pEvent)
    {
        if (!pEvent->mimeData()->hasUrls())
        {
            return;
        }

        pEvent->setDropAction(Qt::CopyAction);

        pEvent->accept();

        QList<QUrl> urls = pEvent->mimeData()->urls();
        for (int idx = 0; idx < urls.count(); ++idx)
        {
            QString path = urls[idx].toLocalFile();
            AZ_TracePrintf("Debug", "URL: %s\n", path.toUtf8().data());

            const QFileInfo item(path);
            if (item.isDir())
            {
                OpenFolder(path);
            }
            else if (item.isFile())
            {
                OpenFile(path);
            }
        }
    }

    QTabWidget* LUAEditorMainWindow::GetFindTabWidget()
    {
        return m_gui->findTabWidget;
    }

    void LUAEditorMainWindow::AddMessageToLog(AzToolsFramework::Logging::LogLine::LogType type, const char* window, const char* message, void* userData)
    {
        m_gui->m_logPanel->InsertLogLine(type, window, message, userData);
    }

    void LUAEditorMainWindow::LogLineSelectionChanged(const AzToolsFramework::Logging::LogLine& logLine)
    {
        CompilationErrorData* errorData = static_cast<CompilationErrorData*>(logLine.GetUserData());
        if (errorData)
        {
            // Use the data, if it exists from the logLine to make sure the right tab/line is highlighted in the editor
            if (OnRequestFocusView(errorData->m_filename))
            {
                LUAViewWidget* pLUAViewWidget = GetCurrentView();
                if (pLUAViewWidget)
                {
                    pLUAViewWidget->SetCursorPosition(errorData->m_lineNumber, 0);
                }
            }
        }
    }

    void LUAEditorMainWindowSavedState::Reflect(AZ::ReflectContext* reflection)
    {
        AZ::SerializeContext* serializeContext = azrtti_cast<AZ::SerializeContext*>(reflection);
        if (serializeContext)
        {
            serializeContext->Class<LUAEditorMainWindowSavedState, AzToolsFramework::MainWindowSavedState   >()
                ->Version(6)
                ->Field("m_hasFrameGeometry", &LUAEditorMainWindowSavedState::m_hasFrameGeometry)
                ->Field("m_openAssetIds", &LUAEditorMainWindowSavedState::m_openAssetIds)
                ->Field("m_bAutocompleteEnabled", &LUAEditorMainWindowSavedState::m_bAutocompleteEnabled)
                ->Field("m_bAutoReloadUnmodifiedFiles", &LUAEditorMainWindowSavedState::m_bAutoReloadUnmodifiedFiles);
        }

        LUAEditorFindDialog::Reflect(reflection);
    }
}//namespace LUAEditor

