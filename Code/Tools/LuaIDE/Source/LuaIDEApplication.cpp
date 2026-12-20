/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include "LuaIDEApplication.h"

#include <AzCore/Serialization/SerializeContext.h>
#include <AzFramework/Script/ScriptRemoteDebugging.h>
#include <AzToolsFramework/UI/PropertyEditor/PropertyManagerComponent.h>

#include <Source/LUA/LUAEditorContext.h>
#include <Source/LUA/LUADebuggerComponent.h>


AZ_DEFINE_BUDGET(AzToolsFramework);


namespace LUAEditor
{
    void Application::RegisterCoreComponents()
    {
        StandaloneTools::BaseApplication::RegisterCoreComponents();

        // Older LuaIDE_app.xml files contain this component. Discard its record on load.
        GetSerializeContext()->ClassDeprecate("LocalFileSCComponent", AZ::Uuid("{5AE6565F-046D-42F4-8E95-77C163A98420}"));

        RegisterComponentDescriptor(LUAEditor::Context::CreateDescriptor());
        RegisterComponentDescriptor(LUADebugger::Component::CreateDescriptor());
        RegisterComponentDescriptor(AzToolsFramework::Components::PropertyManagerComponent::CreateDescriptor());

        RegisterComponentDescriptor(AzFramework::CreateScriptDebugAgentFactory());
    }

    void Application::CreateApplicationComponents()
    {
        StandaloneTools::BaseApplication::CreateApplicationComponents();

        EnsureComponentCreated(LUAEditor::Context::RTTI_Type());
        EnsureComponentCreated(LUADebugger::Component::RTTI_Type());
        EnsureComponentCreated(AzToolsFramework::Components::PropertyManagerComponent::RTTI_Type());
    }
}
