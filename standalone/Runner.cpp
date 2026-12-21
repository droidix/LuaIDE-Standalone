// SPDX-License-Identifier: Apache-2.0 OR MIT
#include <AzCore/Script/ScriptContext.h>
#include <AzCore/Script/lua/lua.h>

#include <cstdio>
#include <filesystem>
#include <memory>
#include <string_view>

int RunWithDebugger(AZ::ScriptContext& context, int count);

namespace
{
    namespace fs = std::filesystem;

    // luaL_traceback prints short_src, which can omit even the parent
    // directory. Recover each file from its live frame before Lua unwinds.
    void ExpandTracebackPaths(lua_State* state, size_t messageLength)
    {
        const std::string_view trace = lua_tostring(state, -1);
        if (trace.find("\n\t...", messageLength) == std::string_view::npos)
        {
            return;
        }

        luaL_Buffer output;
        luaL_buffinit(state, &output);
        size_t copied = 0;
        int level = 1;
        for (auto position = trace.find("\n\t", messageLength); position != std::string_view::npos;
             position = trace.find("\n\t", position))
        {
            position += 2;
            const auto row = trace.substr(position);
            if (row.starts_with("(...tail calls...)"))
            {
                continue;
            }
            // Lua 5.5 consumes one frame for the marker, then skips N more.
            int skipped = 0;
            if (row.starts_with("...\t(skipping ") && std::sscanf(row.data(), "...\t(skipping %d levels)", &skipped) == 1)
            {
                level += skipped + 1;
                continue;
            }

            lua_Debug frame;
            if (row.starts_with("...") && lua_getstack(state, level, &frame) && lua_getinfo(state, "S", &frame) &&
                frame.source[0] == '@' && frame.srclen > LUA_IDSIZE && row.starts_with(frame.short_src))
            {
                const std::string_view abbreviated(frame.short_src);
                if (copied == 0 && trace.starts_with(abbreviated) && trace[abbreviated.size()] == ':')
                {
                    luaL_addstring(&output, frame.source + 1);
                    copied = abbreviated.size();
                }
                luaL_addlstring(&output, trace.data() + copied, position - copied);
                luaL_addstring(&output, frame.source + 1);
                copied = position + abbreviated.size();
            }
            ++level;
        }
        luaL_addlstring(&output, trace.data() + copied, trace.size() - copied);
        luaL_pushresult(&output);
    }

    int Traceback(lua_State* state)
    {
        const char* message = lua_tostring(state, 1);
        if (!message)
        {
            if (luaL_callmeta(state, 1, "__tostring") && lua_type(state, -1) == LUA_TSTRING)
            {
                message = lua_tostring(state, -1);
            }
            else
            {
                message = lua_pushfstring(state, "(error object is a %s value)", luaL_typename(state, 1));
            }
        }
        luaL_traceback(state, state, message, 1);
        ExpandTracebackPaths(state, std::string_view(message).size());
        return 1;
    }

    int Run(const fs::path& script, const char* executable, int count, char** args, bool debug)
    {
        std::unique_ptr<lua_State, decltype(&lua_close)> vm(luaL_newstate(), lua_close);
        auto* state = vm.get();
        if (!state)
        {
            std::fputs("Could not create Lua state\n", stderr);
            return 1;
        }

        // A caller-owned VM opts out of the engine's strict global metatable.
        // Preserve the desktop loader across ScriptContext's game initialization.
        luaL_openlibs(state);
        lua_getglobal(state, "package");
        lua_getfield(state, -1, "loadlib");
        lua_setfield(state, LUA_REGISTRYINDEX, "LuaIDE.loadlib");
        lua_pop(state, 1);
        AZ::ScriptContext context(AZ::ScriptContextIds::DefaultScriptContextId, nullptr, state);
        lua_settop(state, 0);
        lua_getglobal(state, "package");
        lua_getfield(state, LUA_REGISTRYINDEX, "LuaIDE.loadlib");
        lua_setfield(state, -2, "loadlib");
        lua_getfield(state, -1, "path");
        const auto directory = script.parent_path().string();
        lua_pushfstring(state, "%s/?.lua;%s/?/init.lua;%s", directory.c_str(), directory.c_str(), lua_tostring(state, -1));
        lua_setfield(state, -3, "path");
        lua_pop(state, 1);
        lua_getfield(state, -1, "cpath");
        lua_pushfstring(state, "%s/?.so;%s", directory.c_str(), lua_tostring(state, -1));
        lua_setfield(state, -3, "cpath");
        lua_pop(state, 2);

        lua_createtable(state, count, 2);
        lua_pushstring(state, executable);
        lua_rawseti(state, -2, -1);
        lua_pushstring(state, script.c_str());
        lua_rawseti(state, -2, 0);
        for (int i = 0; i < count; ++i)
        {
            lua_pushstring(state, args[i]);
            lua_rawseti(state, -2, i + 1);
        }
        lua_setglobal(state, "arg");

        lua_pushcfunction(state, Traceback);
        int status = luaL_loadfile(state, script.c_str());
        if (status == LUA_OK)
        {
            if (!lua_checkstack(state, count))
            {
                std::fputs("Too many Lua arguments\n", stderr);
                return 1;
            }
            for (int i = 0; i < count; ++i)
            {
                lua_pushstring(state, args[i]);
            }
            status = debug ? RunWithDebugger(context, count) : lua_pcall(state, count, 0, 1);
        }
        if (status != LUA_OK)
        {
            const char* message = lua_tostring(state, -1);
            std::fprintf(stderr, "%s\n%s\n", script.c_str(), message ? message : "Unknown Lua error");
            return 1;
        }
        return 0;
    }
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    constexpr auto usage = "Usage: LuaIDERunner [--debug] [--cwd directory] [--] script.lua [args...]\n";
    bool debug = false;
    int index = 1;
    std::error_code error;
    while (index < argc)
    {
        const std::string_view option(argv[index]);
        if (option == "--")
        {
            ++index;
            break;
        }
        if (option == "--help")
        {
            std::fputs(usage, stdout);
            return 0;
        }
        if (option == "--debug")
        {
            debug = true;
            ++index;
        }
        else if (option == "--cwd" && index + 1 < argc)
        {
            fs::current_path(argv[index + 1], error);
            if (error)
            {
                std::fprintf(stderr, "%s: %s\n", argv[index + 1], error.message().c_str());
                return 2;
            }
            index += 2;
        }
        else if (option.starts_with("-"))
        {
            std::fputs(usage, stderr);
            return 2;
        }
        else
        {
            break;
        }
    }
    if (index == argc)
    {
        std::fputs(usage, stderr);
        return 2;
    }

    auto script = debug ? fs::canonical(argv[index], error) : fs::absolute(argv[index], error).lexically_normal();
    if (error || !fs::is_regular_file(script, error))
    {
        std::fprintf(stderr, "%s: %s\n", argv[index], error ? error.message().c_str() : "Expected a file");
        return 2;
    }
    return Run(script, argv[0], argc - index - 1, argv + index + 1, debug);
}
