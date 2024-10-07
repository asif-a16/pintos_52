#include <stdint.h>
#define P 17
#define Q 14
#define F (1 << Q)

#define FP_ADD(x, y) ((x) + (y))               
#define FP_SUB(x, y) ((x) - (y))               
#define FP_ADD_INT(x, n) ((x) + (n) * F)       
#define FP_SUB_INT(x, n) ((x) - (n) * F)       


/* n is integer. x,y,pq are fixed-point numbers */
int32_t int_to_fp(int32_t n) {
    return n * F;
}

int32_t fp_to_int(int32_t pq) {
    return pq / F;
}

int32_t round_to_nearest(int32_t pq) {
    if (pq >= 0) { /*If sign bit is 0 (positive)*/
        return (F/2 + pq) / F;
    } else {
        return (- F/2 + pq) / F;
    }
}
/*
int32_t fp_add(int32_t x, int32_t y) {
    return x + y;
}

int32_t fp_subtract(int32_t x, int32_t y) {
    return x - y;
}

int32_t fp_int_add(int32_t x, int32_t n) {
    return x + n * F;
}

int32_t fp_subtract_int(int32_t x, int32_t n) {
    return x - n * F;
}
*/
int32_t fp_multiply(int32_t x, int32_t y) {
    return ((int64_t) x) * y / F;
}

int32_t fp_multiply_int(int32_t x, int32_t n) {
    return x * n;
}

int32_t fp_divide(int32_t x, int32_t y) {
    return ((int64_t) x) * F / y;
}

int32_t fp_divide_int(int32_t x, int32_t n) {
    return x / n;
}