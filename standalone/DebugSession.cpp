// SPDX-License-Identifier: Apache-2.0 OR MIT
#include <AzCore/Component/ComponentApplication.h>
#include <AzCore/Component/Entity.h>
#include <AzCore/Debug/Trace.h>
#include <AzCore/Script/ScriptContext.h>
#include <AzCore/Script/lua/lua.h>
#include <AzFramework/Network/IRemoteTools.h>
#include <AzFramework/Script/ScriptDebugAgentBus.h>
#include <AzFramework/Script/ScriptRemoteDebugging.h>
#include <AzFramework/Script/ScriptRemoteDebuggingConstants.h>
#include <AzNetworking/Framework/NetworkingSystemComponent.h>
#include <RemoteToolsSystemComponent.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace
{
    using namespace std::chrono_literals;

    class DebugApplication final : public AZ::ComponentApplication
    {
        void RegisterCoreComponents() override
        {
            ComponentApplication::RegisterCoreComponents();
            RegisterComponentDescriptor(AzNetworking::NetworkingSystemComponent::CreateDescriptor());
            RegisterComponentDescriptor(RemoteTools::RemoteToolsSystemComponent::CreateDescriptor());
            auto* agent = AzFramework::CreateScriptDebugAgentFactory();
            m_agentId = agent->GetUuid();
            RegisterComponentDescriptor(agent);
        }

        AZ::ComponentTypeList GetRequiredSystemComponents() const override
        {
            return { AzNetworking::NetworkingSystemComponent::RTTI_Type(),
                RemoteTools::RemoteToolsSystemComponent::RTTI_Type(), m_agentId };
        }

        AZ::Uuid m_agentId;

    public:
        bool Start()
        {
            StartupParameters parameters;
            parameters.m_loadDynamicModules = false;
            parameters.m_loadStaticModules = false;
            parameters.m_loadAssetCatalog = false;
            parameters.m_loadSettingsRegistry = false;
            auto* entity = Create({}, parameters);
            if (!entity)
            {
                return false;
            }
            entity->Init();
            entity->Activate();
            auto* remote = AzFramework::RemoteToolsInterface::Get();
            if (!remote || !AzFramework::ScriptDebugAgentBus::HasHandlers())
            {
                return false;
            }
            remote->RegisterToolingServiceClient(AzFramework::LuaToolsKey, AzFramework::LuaToolsName, AzFramework::LuaToolsPort);
            return true;
        }

        bool WaitForDebugger(AZ::ScriptContext& context)
        {
            const auto deadline = std::chrono::steady_clock::now() + 15s;
            while (std::chrono::steady_clock::now() < deadline)
            {
                TickSystem();
                if (auto* debug = context.GetDebugContext())
                {
                    debug->ProcessDebugCommands();
                    bool ready = false;
                    AzFramework::ScriptDebugAgentBus::BroadcastResult(ready, &AzFramework::ScriptDebugAgentEvents::IsReadyToExecute);
                    if (ready)
                    {
                        return true;
                    }
                }
                std::this_thread::sleep_for(2ms);
            }
            return false;
        }
    };
}

// ScriptContextDebug owns all Lua hooks, stack recording, inspection and stepping.
// Only the runner knows which local chunk was selected on the command line.
int RunWithDebugger(AZ::ScriptContext& context, int count)
{
    AZ::Debug::Trace trace;
    if (!std::getenv("LUAIDE_TRACE"))
    {
        AZ::Debug::Trace::Instance().SetLogLevel(AZ::Debug::LogLevel::Warnings);
    }
    DebugApplication app;
    auto* state = context.NativeContext();
    if (!app.Start())
    {
        lua_pushliteral(state, "Could not start the O3DE script debug agent");
        return LUA_ERRRUN;
    }

    AzFramework::ScriptDebugAgentBus::Broadcast(&AzFramework::ScriptDebugAgentEvents::RegisterContext, &context, "Default");
    int status = LUA_ERRRUN;
    if (app.WaitForDebugger(context))
    {
        status = lua_pcall(state, count, 0, 1);
    }
    else
    {
        lua_pushliteral(state, "Timed out waiting for LuaIDE on localhost");
    }
    AzFramework::ScriptDebugAgentBus::Broadcast(&AzFramework::ScriptDebugAgentEvents::UnregisterContext, &context);
    app.Destroy();
    return status;
}
