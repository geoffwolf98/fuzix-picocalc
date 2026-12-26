#include <stdio.h>
#define P(...) printf(__VA_ARGS__)
#define Q(f, ...) printf(f "|", __VA_ARGS__)
#define R(f, a...) printf(f "/", a)
#define S(x) #x
#define T(a,b) a##b
int main(void) { int T(x,1) = 4; P("%d %d\n", 1, x1); Q("%d %s", 1, "a"); R("%d,%d", 1, 2); puts(S(a b "c")); return 0; }
