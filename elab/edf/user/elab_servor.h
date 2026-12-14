/*
 * eLab Project
 * Copyright (c) 2023, EventOS Team, <event-os@outlook.com>
 */

#ifndef ELAB_SERVOR_H
#define ELAB_SERVOR_H

#include "../elab_device.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct elab_servor
{
    elab_device_t super;
    const struct elab_servor_ops *ops;
} elab_servor_t;

typedef struct elab_servor_ops
{
    /* angle_degree is expressed in degrees. */
    elab_err_t (*set_angle)(elab_servor_t *servor, float angle_degree);
} elab_servor_ops_t;

#define ELAB_SERVOR_CAST(_dev)    ((elab_servor_t *)(_dev))

/* Public servo operation. angle_degree is expressed in degrees. */
elab_err_t set_servor_angle(elab_device_t *const me, float angle_degree);

/* Used by a concrete servo driver to register itself with EDF. */
void elab_servor_register(elab_servor_t *const me,
                          const char *name,
                          const elab_servor_ops_t *ops,
                          void *user_data);

#ifdef __cplusplus
}
#endif

#endif /* ELAB_SERVOR_H */

/* ----------------------------- end of file -------------------------------- */
