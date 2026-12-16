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
        // Standalone Lua has no game frame loop. Between Lua instructions
        // give RemoteTools a tick on the VM thread, never on a worker thread.
        static inline thread_local DebugApplication* s_running = nullptr;
        AZ::ScriptContext* m_context = nullptr;
        lua_Hook m_engineHook = nullptr;
        int m_hookMask = 0;
        std::chrono::steady_clock::time_point m_nextTick;

        static void Dispatch(lua_State* state, lua_Debug* event)
        {
            if (!s_running)
            {
                return;
            }
            if (event->event == LUA_HOOKCOUNT)
            {
                s_running->Poll();
            }
            else if (s_running->m_context->GetDebugContext())
            {
                s_running->m_engineHook(state, event);
            }
        }

        void Poll()
        {
            const auto now = std::chrono::steady_clock::now();
            if (now < m_nextTick)
            {
                return;
            }
            m_nextTick = now + 5ms;
            auto* main = m_context->NativeContext();
            const int top = lua_gettop(main);
            TickSystem();
            if (auto* debug = m_context->GetDebugContext())
            {
                debug->ProcessDebugCommands();
            }
            lua_settop(main, top);
            // Detach removes the engine hook. Keep processing the transport
            // so the same running script can be attached again.
            if (!lua_gethook(main))
            {
                lua_sethook(main, Dispatch, m_hookMask, 4096);
            }
        }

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

        int Execute(AZ::ScriptContext& context, int count)
        {
            auto* state = context.NativeContext();
            m_engineHook = lua_gethook(state);
            if (!m_engineHook)
            {
                lua_pushliteral(state, "No Lua debugger hook after attachment");
                return LUA_ERRRUN;
            }
            m_context = &context;
            m_hookMask = lua_gethookmask(state) | LUA_MASKCOUNT;
            s_running = this;
            lua_sethook(state, Dispatch, m_hookMask, 4096);
            const int result = lua_pcall(state, count, 0, 1);
            lua_sethook(state, nullptr, 0, 0);
            s_running = nullptr;
            return result;
        }
    };
}

// ScriptContextDebug owns call, return and line hooks, inspection and stepping.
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
        status = app.Execute(context, count);
    }
    else
    {
        lua_pushliteral(state, "Timed out waiting for LuaIDE on localhost");
    }
    AzFramework::ScriptDebugAgentBus::Broadcast(&AzFramework::ScriptDebugAgentEvents::UnregisterContext, &context);
    app.Destroy();
    return status;
}
