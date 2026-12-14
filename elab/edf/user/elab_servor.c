/*
 * eLab Project
 * Copyright (c) 2023, EventOS Team, <event-os@outlook.com>
 */

#include "elab_servor.h"

#include "../../common/elab_assert.h"

ELAB_TAG("EdfServor");

static const elab_dev_ops_t s_servor_device_ops =
{
    .enable = NULL,
    .read = NULL,
    .write = NULL,
#if (ELAB_DEV_PALTFORM == ELAB_PALTFORM_POLL)
    .poll = NULL,
#endif
};

elab_err_t set_servor_angle(elab_device_t *const me, float angle_degree)
{
    elab_servor_t *servor;
    elab_err_t ret;

    elab_assert(me != NULL);
    servor = ELAB_SERVOR_CAST(me);
    elab_assert(servor->ops != NULL);
    elab_assert(servor->ops->set_angle != NULL);

    elab_device_lock(me);
    ret = servor->ops->set_angle(servor, angle_degree);
    elab_device_unlock(me);

    return ret;
}

void elab_servor_register(elab_servor_t *const me,
                          const char *name,
                          const elab_servor_ops_t *ops,
                          void *user_data)
{
    elab_device_attr_t attr;

    elab_assert(me != NULL);
    elab_assert(name != NULL);
    elab_assert(ops != NULL);
    elab_assert(ops->set_angle != NULL);
    elab_assert(!elab_device_valid(name));

    me->ops = ops;
    me->super.ops = &s_servor_device_ops;
    me->super.user_data = user_data;

    attr.name = name;
    attr.sole = false;
    attr.type = ELAB_DEVICE_UNKNOWN;
    elab_device_register(&me->super, &attr);
}

/* ----------------------------- end of file -------------------------------- */
