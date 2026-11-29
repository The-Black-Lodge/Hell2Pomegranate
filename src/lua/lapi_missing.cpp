/*
** Lua 5.2.2 C API functions that the Mac game build dead-stripped and that touch Lua internals
** (research: lua-abi.md section 4). Bodies are copied from lapi.c of Lua 5.2.2 (github.com/lua/lua @ c8e96d6e).
**
** The game compiled Lua as C++, so its internals are exported with C++-mangled names
** (e.g. __Z8luaH_getP5TablePK10lua_TValue). This file is C++ for the same reason: the internal headers
** below declare luaH_get, luaH_set, luaO_arith, luaV_arith and luaC_barrierback_ with C++ linkage, which
** binds them to the game's copies. The public API is declared extern "C", as in the game.
**
** Copyright (C) 1994-2013 Lua.org, PUC-Rio. MIT license, see src/lua/LICENSE-lua.
*/
extern "C" {
#include "lua.h"
}

#define lapi_c
#define LUA_CORE

#include "lapi.h"
#include "lgc.h"
#include "lobject.h"
#include "lstate.h"
#include "ltable.h"
#include "ltm.h"
#include "lvm.h"

/* test for pseudo index */
#define ispseudo(i) ((i) <= LUA_REGISTRYINDEX)

/* value at a non-valid index */
#define NONVALIDVALUE cast(TValue *, luaO_nilobject)

/* lapi.c's index2addr is static, so the game has no exported copy. */
static TValue *index2addr(lua_State *L, int idx) {
	CallInfo *ci = L->ci;
	if (idx > 0) {
		TValue *o = ci->func + idx;
		api_check(L, idx <= ci->top - (ci->func + 1), "unacceptable index");
		if (o >= L->top) return NONVALIDVALUE;
		else return o;
	}
	else if (!ispseudo(idx)) { /* negative index */
		api_check(L, idx != 0 && -idx <= L->top - (ci->func + 1), "invalid index");
		return L->top + idx;
	}
	else if (idx == LUA_REGISTRYINDEX)
		return &G(L)->l_registry;
	else { /* upvalues */
		idx = LUA_REGISTRYINDEX - idx;
		api_check(L, idx <= MAXUPVAL + 1, "upvalue index too large");
		if (ttislcf(ci->func)) /* light C function? */
			return NONVALIDVALUE; /* it has no upvalues */
		else {
			CClosure *func = clCvalue(ci->func);
			return (idx <= func->nupvalues) ? &func->upvalue[idx - 1] : NONVALIDVALUE;
		}
	}
}

extern "C" {

LUA_API int lua_isuserdata(lua_State *L, int idx) {
	const TValue *o = index2addr(L, idx);
	return (ttisuserdata(o) || ttislightuserdata(o));
}

LUA_API void lua_arith(lua_State *L, int op) {
	StkId o1; /* 1st operand */
	StkId o2; /* 2nd operand */
	lua_lock(L);
	if (op != LUA_OPUNM) /* all other operations expect two operands */
		api_checknelems(L, 2);
	else { /* for unary minus, add fake 2nd operand */
		api_checknelems(L, 1);
		setobjs2s(L, L->top, L->top - 1);
		L->top++;
	}
	o1 = L->top - 2;
	o2 = L->top - 1;
	if (ttisnumber(o1) && ttisnumber(o2)) {
		setnvalue(o1, luaO_arith(op, nvalue(o1), nvalue(o2)));
	}
	else
		luaV_arith(L, o1, o1, o2, cast(TMS, op - LUA_OPADD + TM_ADD));
	L->top--;
	lua_unlock(L);
}

LUA_API lua_CFunction lua_tocfunction(lua_State *L, int idx) {
	StkId o = index2addr(L, idx);
	if (ttislcf(o)) return fvalue(o);
	else if (ttisCclosure(o))
		return clCvalue(o)->f;
	else return NULL; /* not a C function */
}

LUA_API void lua_rawgetp(lua_State *L, int idx, const void *p) {
	StkId t;
	TValue k;
	lua_lock(L);
	t = index2addr(L, idx);
	api_check(L, ttistable(t), "table expected");
	setpvalue(&k, cast(void *, p));
	setobj2s(L, L->top, luaH_get(hvalue(t), &k));
	api_incr_top(L);
	lua_unlock(L);
}

LUA_API void lua_rawsetp(lua_State *L, int idx, const void *p) {
	StkId t;
	TValue k;
	lua_lock(L);
	api_checknelems(L, 1);
	t = index2addr(L, idx);
	api_check(L, ttistable(t), "table expected");
	setpvalue(&k, cast(void *, p));
	setobj2t(L, luaH_set(L, hvalue(t), &k), L->top - 1);
	luaC_barrierback(L, gcvalue(t), L->top - 1);
	L->top--;
	lua_unlock(L);
}

} // extern "C"
