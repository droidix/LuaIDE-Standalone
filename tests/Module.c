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
    luaL_newlib(state, functions);
    return 1;
}
