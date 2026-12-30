/*
** $Id: lmem.h,v 1.26 2002/05/01 20:40:42 roberto Exp $
** Interface to Memory Manager
** See Copyright Notice in lua.h
*/

#ifndef TELLTALE_LUA50_lmem_h
#define TELLTALE_LUA50_lmem_h


#include <stddef.h>

#include "llimits.h"
#include "lua.h"

namespace Telltale { namespace Lua50 {


#define ERRERRMSG	"error in error handling"
#define MEMERRMSG	"not enough memory"


void *luaM_tryalloc(lua_State *L, size_t size);
void *luaM_realloc (lua_State *L, void *oldblock, lu_mem oldsize, lu_mem size);

void *luaM_growaux (lua_State *L, void *block, int *size, int size_elem,
                    int limit, const char *errormsg);

inline size_t luaM_bytes(lua_State *L, size_t n, size_t elem) {
  if (n > MAX_SIZET / elem) return MAX_SIZET;
  return n * elem;
}

#define luaM_free(L, b, s)	luaM_realloc(L, (b), (s), 0)
#define luaM_freelem(L, b)	luaM_realloc(L, (b), sizeof(*(b)), 0)
#define luaM_freearray(L, b, n, t)	luaM_realloc(L, (b), \
                                      luaM_bytes(L, n, sizeof(t)), 0)

#define luaM_malloc(L, t)	luaM_realloc(L, NULL, 0, (t))
#define luaM_new(L, t)          cast(t *, luaM_malloc(L, sizeof(t)))
#define luaM_newvector(L, n,t)  cast(t *, luaM_malloc(L, \
                                         luaM_bytes(L, n, sizeof(t))))

#define luaM_growvector(L,v,nelems,size,t,limit,e) \
          if (((nelems)+1) > (size)) \
            ((v)=cast(t *, luaM_growaux(L,v,&(size),sizeof(t),limit,e)))

#define luaM_reallocvector(L, v,oldn,n,t) \
   ((v)=cast(t *, luaM_realloc(L, v,luaM_bytes(L, oldn, sizeof(t)), \
                                    luaM_bytes(L, n, sizeof(t)))))



} } // namespace Telltale::Lua50

#endif
