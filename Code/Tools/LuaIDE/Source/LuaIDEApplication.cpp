/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include "LuaIDEApplication.h"

#include <AzCore/Asset/AssetManagerComponent.h>
#include <AzFramework/Script/ScriptRemoteDebugging.h>
#include <AzToolsFramework/SourceControl/LocalFileSCComponent.h>
#include <AzToolsFramework/UI/PropertyEditor/PropertyManagerComponent.h>

#include <Source/LUA/LUAEditorContext.h>
#include <Source/LUA/LUADebuggerComponent.h>


AZ_DEFINE_BUDGET(AzToolsFramework);


namespace LUAEditor
{

    Application::Application(int argc, char **argv)
        : BaseApplication(argc, argv)
    {
        AzToolsFramework::SourceControlNotificationBus::Handler::BusConnect();
    }

    Application::~Application()
    {
        AzToolsFramework::SourceControlNotificationBus::Handler::BusDisconnect();
    }

    void Application::RegisterCoreComponents()
    {
        StandaloneTools::BaseApplication::RegisterCoreComponents();

        RegisterComponentDescriptor(LUAEditor::Context::CreateDescriptor());
        RegisterComponentDescriptor(LUADebugger::Component::CreateDescriptor());
        RegisterComponentDescriptor(AzToolsFramework::LocalFileSCComponent::CreateDescriptor());
        RegisterComponentDescriptor(AzToolsFramework::Components::PropertyManagerComponent::CreateDescriptor());

        RegisterComponentDescriptor(AzFramework::CreateScriptDebugAgentFactory());
    }

    void Application::CreateApplicationComponents()
    {
        StandaloneTools::BaseApplication::CreateApplicationComponents();

        EnsureComponentCreated(LUAEditor::Context::RTTI_Type());
        EnsureComponentCreated(LUADebugger::Component::RTTI_Type());
        EnsureComponentCreated(AzToolsFramework::LocalFileSCComponent::RTTI_Type());
        EnsureComponentCreated(AzToolsFramework::Components::PropertyManagerComponent::RTTI_Type());
        EnsureComponentCreated(AZ::AssetManagerComponent::RTTI_Type());
    }

    void Application::ConnectivityStateChanged(const AzToolsFramework::SourceControlState state)
    {
        using SCConnectionBus = AzToolsFramework::SourceControlConnectionRequestBus;
        using AzToolsFramework::SourceControlState;

        // If status invalid, just disconnect from source control
        if (state == SourceControlState::ConfigurationInvalid)
        {
            SCConnectionBus::Broadcast(&SCConnectionBus::Events::EnableSourceControl, false);
        }
    }

}
