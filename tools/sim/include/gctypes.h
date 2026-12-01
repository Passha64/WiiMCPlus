/* WiiMC+ simulator: the libogc types on the PC (tools/sim/README.md) */
#ifndef SIM_GCTYPES_H
#define SIM_GCTYPES_H
#include <stdint.h>
#include <stdbool.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef volatile u8 vu8; typedef volatile u16 vu16; typedef volatile u32 vu32; typedef volatile u64 vu64;
typedef volatile s32 vs32;
typedef float f32; typedef double f64;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define ATTRIBUTE_ALIGN(v) __attribute__((aligned(v)))
#define ATTRIBUTE_PACKED __attribute__((packed))
typedef struct _lwpnode { struct _lwpnode *next, *prev; } lwp_node;
typedef struct { lwp_node *first, *perm_null, *last; } lwp_queue;
#endif
