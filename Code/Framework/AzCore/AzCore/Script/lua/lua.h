/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

extern "C" {
#   include <Lua/lua.h>
#   include <Lua/lualib.h>
#   include <Lua/lauxlib.h>
}

#if LUA_VERSION_NUM == 501
#define LUA_OK 0
#define lua_rawlen lua_objlen
#define lua_pushglobaltable(L) lua_pushvalue(L, LUA_GLOBALSINDEX)
#endif

// The debug hook needs the first reference allocated by luaL_ref. Lua 5.1
// has no reserved array entries. Only 5.4 reserves an extra free-list slot
// after LUA_RIDX_LAST (5.5 includes its free list in the reserved range).
#if LUA_VERSION_NUM == 501
constexpr int AZ_LUA_SCRIPT_CONTEXT_REF = 1;
#elif LUA_VERSION_NUM == 504
constexpr int AZ_LUA_SCRIPT_CONTEXT_REF = LUA_RIDX_LAST + 2;
#else
constexpr int AZ_LUA_SCRIPT_CONTEXT_REF = LUA_RIDX_LAST + 1;
#endif
constexpr int AZ_LUA_GLOBALS_TABLE_REF = AZ_LUA_SCRIPT_CONTEXT_REF + 1;
constexpr int AZ_LUA_CLASS_TABLE_REF = AZ_LUA_SCRIPT_CONTEXT_REF + 2;
constexpr int AZ_LUA_WEAK_CACHE_TABLE_REF = AZ_LUA_SCRIPT_CONTEXT_REF + 3;
constexpr int AZ_LUA_ERROR_HANDLER_FUN_REF = AZ_LUA_SCRIPT_CONTEXT_REF + 4;

#define AZ_LUA_CLASS_METATABLE_NAME_INDEX 1 // can we always read the name from the behavior class???
#define AZ_LUA_CLASS_METATABLE_BEHAVIOR_CLASS 2
#define AZ_LUA_CLASS_METATABLE_INSTANCES 3
#define AZ_LUA_CLASS_METATABLE_STORAGE_TYPE_INDEX 4
#define AZ_LUA_CLASS_METATABLE_TYPE_INDEX 5
#define AZ_LUA_CLASS_METATABLE_STORAGE_CREATOR_INDEX 6
#define AZ_LUA_CLASS_METATABLE_WRAPPED_TYPEID 7
#define AZ_LUA_CLASS_METATABLE_VALUE_CLONE 8
