#ifndef CNT_H
#define CNT_H
typedef struct Counter Counter;
Counter* counter_new(int start);
void counter_add(Counter* c, int n);
int counter_get(const Counter* c);
void counter_free(Counter* c);
const char* counter_name(void);
#define CNT_MAX 100
enum { CNT_A = 1, CNT_B = 2 };
#endif
