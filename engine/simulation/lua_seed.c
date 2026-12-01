/* Lua otherwise seeds its internal string hashes from wall time and addresses. */
#define luai_makeseed(state) 0x4F31A92Bu
#include "lstate.c"
