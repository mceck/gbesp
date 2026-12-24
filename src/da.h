#ifndef GBE_DA_H
#define GBE_DA_H

#include <string.h>

#ifndef DA_REALLOC
#include <stdlib.h>
#define DA_REALLOC realloc
#endif

#ifndef DA_FREE
#include <stdlib.h>
#define DA_FREE free
#endif

#ifndef DA_ASSERT
#include <assert.h>
#define DA_ASSERT assert
#endif

#define ARRAY_LEN(array) (sizeof(array) / sizeof(array[0]))

/**
 * Dynamic array implementation
 * The dynamic array struct should be defined by the user as follows:
 * typedef struct {
 *     Type *data;
 *     size_t length;
 *     size_t capacity;
 *     ... // any additional fields
 * } DynamicArray;
 */

#ifndef DA_INIT_CAPACITY
#define DA_INIT_CAPACITY 4
#endif
#ifndef DA_GROWTH_FACTOR
#define DA_GROWTH_FACTOR 1.5
#endif
#ifndef DA_SHRINK_FACTOR
#define DA_SHRINK_FACTOR 2
#endif

#define da_reserve(da, expected_capacity)                                              \
    do {                                                                               \
        if ((size_t)(expected_capacity) > (da)->capacity) {                            \
            if ((da)->capacity == 0) {                                                 \
                if ((size_t)(expected_capacity) > DA_INIT_CAPACITY)                    \
                    (da)->capacity = (size_t)(expected_capacity);                      \
                else                                                                   \
                    (da)->capacity = DA_INIT_CAPACITY;                                 \
            } else {                                                                   \
                if ((size_t)(expected_capacity) > (da)->capacity * DA_GROWTH_FACTOR)   \
                    (da)->capacity = (size_t)(expected_capacity);                      \
                else                                                                   \
                    (da)->capacity *= DA_GROWTH_FACTOR;                                \
            }                                                                          \
            (da)->data = DA_REALLOC((da)->data, (da)->capacity * sizeof(*(da)->data)); \
            DA_ASSERT((da)->data != NULL);                                             \
        }                                                                              \
    } while (0)

#define da_append(da, item)                  \
    do {                                     \
        da_reserve((da), (da)->length + 1);  \
        (da)->data[(da)->length++] = (item); \
    } while (0)

/* shrink the backing storage (in reverse of da_reserve) once it gets
 * underfilled, never going below the initial capacity nor below what's
 * needed to hold the current length plus one spare slot */
#define da_should_shrink(da) \
    ((da)->capacity > DA_INIT_CAPACITY && (da)->length <= (da)->capacity / DA_SHRINK_FACTOR)

#define da_shrink(da)                                                              \
    do {                                                                           \
        size_t _new_cap = (size_t)((da)->capacity / DA_GROWTH_FACTOR);             \
        if (_new_cap < DA_INIT_CAPACITY) _new_cap = DA_INIT_CAPACITY;              \
        if (_new_cap <= (da)->length) _new_cap = (da)->length + 1;                 \
        (da)->capacity = _new_cap;                                                 \
        (da)->data = DA_REALLOC((da)->data, (da)->capacity * sizeof(*(da)->data)); \
        DA_ASSERT((da)->data != NULL);                                             \
    } while (0)

#define da_remove_unordered(da, idx)                      \
    do {                                                  \
        (da)->data[(idx)] = (da)->data[(da)->length - 1]; \
        (da)->length--;                                   \
        if (da_should_shrink(da)) da_shrink(da);          \
    } while (0)

#define da_remove(da, idx, del)                                                \
    do {                                                                       \
        if ((da)->data && (idx) < (da)->length) {                              \
            memmove(&(da)->data[(idx)], &(da)->data[(idx) + (del)],            \
                    ((da)->length - (idx) - (del)) * sizeof(*(da)->data));     \
            (da)->length = (da)->length > (del) ? (da)->length - (del) : 0;    \
            memset(&(da)->data[(da)->length], 0, (del) * sizeof(*(da)->data)); \
            if (da_should_shrink(da)) da_shrink(da);                           \
        }                                                                      \
    } while (0)

#define da_pop(da) ((da)->length > 0 ? &(da)->data[--(da)->length] : NULL)

#define da_free(da)          \
    do {                     \
        DA_FREE((da)->data); \
        (da)->data = NULL;   \
        (da)->length = 0;    \
        (da)->capacity = 0;  \
    } while (0)

#define foreach(da, var) \
    for (__typeof__((da)->data) var = (da)->data; var < (da)->data + (da)->length; var++)

#define foreach_idx(da, idx) \
    for (size_t idx = 0; idx < (da)->length; idx++)

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} String;

// void ds_str_appendf(String *str, const char *fmt, ...) {
//     va_list args;
//     va_start(args, fmt);
//     int n = vsnprintf(NULL, 0, fmt, args);
//     va_end(args);
//     if (n > 0) {
//         ds_da_reserve(str, str->length + n + 1);
//         va_start(args, fmt);
//         vsnprintf(str->data + str->length, n + 1, fmt, args);
//         va_end(args);
//         str->length += n;
//     }
// }

#endif // GBE_DA_H