#include <stdint.h>

#ifndef FIXED_POINT_UTILS_H
#define FIXED_POINT_UTILS_H

#define P 17
#define Q 14
#define F (1 << Q)


#define INT_TO_FP(n) ((n) * F)
#define FP_TO_INT(pq) ((pq) / F)
#define FP_ADD(x, y) ((x) + (y))               
#define FP_SUB(x, y) ((x) - (y))               
#define FP_ADD_INT(x, n) ((x) + (n) * F)       
#define FP_SUB_INT(x, n) ((x) - (n) * F)  
#define FP_TO_INT_NEAREST(pq) ((pq) <= 0 ? (((pq) - F / 2) / F) : (((pq) + F / 2) / F))
#define FP_ROUND_DOWN(x) ((x) / F)
#define FP_MULTIPLY(x, y) (((int64_t)(x)) * (y) / F)
#define FP_MULT_INT(x, n) ((x) * (n))
#define FP_DIVIDE(x, y) (((int64_t)(x)) * F / (y))
#define FP_DIVIDE_INT(x, n) ((x) / (n))

#endif

/* n is integer. x,y,pq are fixed-point numbers */

