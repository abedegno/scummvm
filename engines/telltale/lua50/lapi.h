/*
** $Id: lapi.h,v 1.21 2002/03/04 21:29:41 roberto Exp $
** Auxiliary functions from Lua API
** See Copyright Notice in lua.h
*/

#ifndef TELLTALE_LUA50_lapi_h
#define TELLTALE_LUA50_lapi_h


#include "lobject.h"

namespace Telltale { namespace Lua50 {



void luaA_pushobject (lua_State *L, const TObject *o);


} } // namespace Telltale::Lua50

#endif
