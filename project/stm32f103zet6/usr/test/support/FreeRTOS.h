#ifndef TEST_FREERTOS_H
#define TEST_FREERTOS_H

/* The host CMSIS queue stub only requires a caller-supplied control block. */
typedef struct
{
    unsigned int unused;
} StaticQueue_t;

#endif
