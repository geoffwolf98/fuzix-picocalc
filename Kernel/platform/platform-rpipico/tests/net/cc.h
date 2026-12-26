#include <stdio.h>
#include <stdlib.h>
typedef int sys_prot_t;
#define PACK_STRUCT_STRUCT __attribute__((packed))
#define LWIP_PLATFORM_ASSERT(x) do { puts("lwIP: " x); fflush(stdout); abort(); } while (0)
#define LWIP_RAND() ((unsigned)rand())
