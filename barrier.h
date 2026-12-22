// The Xenon completes loads and stores in another order than the program has them, and on this console the Interlocked functions are the bare
// lwarx/stwcx.: a lock that was given back could be seen free before what was written under it. RXDK's compiler puts barriers around its own,
// Microsoft's doesn't. Here they get them: what was written before is there for whoever sees the new value, and nothing behind is read early.
// Doesn't order a store before a later load of something else: that takes __sync().
#pragma once
#ifdef _XBOX
#include <xtl.h>
#include <ppcintrinsics.h>
static __forceinline LONG OrderedExchange(volatile LONG* p, LONG v) { __lwsync(); v = _InterlockedExchange(p, v); __lwsync(); return v; }
static __forceinline LONG OrderedCompare(volatile LONG* p, LONG v, LONG was) { __lwsync(); v = _InterlockedCompareExchange(p, v, was); __lwsync(); return v; }
static __forceinline LONG OrderedIncrement(volatile LONG* p) { __lwsync(); LONG v = _InterlockedIncrement(p); __lwsync(); return v; }
static __forceinline LONG OrderedDecrement(volatile LONG* p) { __lwsync(); LONG v = _InterlockedDecrement(p); __lwsync(); return v; }
#undef InterlockedExchange
#undef InterlockedCompareExchange
#undef InterlockedIncrement
#undef InterlockedDecrement
#define InterlockedExchange        OrderedExchange          // also in InterlockedExchangePointer
#define InterlockedCompareExchange OrderedCompare
#define InterlockedIncrement       OrderedIncrement
#define InterlockedDecrement       OrderedDecrement
#endif
