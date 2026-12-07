#include "cnt.h"
#include <stdlib.h>
struct Counter { int v; };
Counter* counter_new(int s) { Counter* c = malloc(sizeof *c); c->v = s; return c; }
void counter_add(Counter* c, int n) { c->v += n; }
int counter_get(const Counter* c) { return c->v; }
void counter_free(Counter* c) { free(c); }
const char* counter_name(void) { return "counter"; }
