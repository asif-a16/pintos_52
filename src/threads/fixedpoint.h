#include <stdint.h>
#define P 17
#define Q 14
#define F (1 << 14)

int32_t int_to_fp(int32_t n) {
    return n * F;
}

int32_t fp_to_int(int32_t pq) {
    return pq / F;
}

