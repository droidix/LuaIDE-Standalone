// SPDX-License-Identifier: Apache-2.0 OR MIT
// Load through require() and resolve these symbols from the real runner.
#include <Lua/lua.h>
#include <Lua/lauxlib.h>

static int add(lua_State* state)
{
    lua_pushinteger(state, luaL_checkinteger(state, 1) + luaL_checkinteger(state, 2));
    return 1;
}

int luaopen_luaide_test(lua_State* state)
{
    static const luaL_Reg functions[] = { { "add", add }, { NULL, NULL } };
#if LUA_VERSION_NUM == 501
    luaL_register(state, "luaide_test", functions);
#else
    luaL_newlib(state, functions);
#endif
    lua_pushliteral(state, LUA_VERSION);
    lua_setfield(state, -2, "version");
    return 1;
}
