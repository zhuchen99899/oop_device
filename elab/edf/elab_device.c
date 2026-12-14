/*
 * eLab Project
 * Copyright (c) 2023, EventOS Team, <event-os@outlook.com>
 */

/* includes ----------------------------------------------------------------- */
#include "elab_device.h"
#include "elab_device_def.h"
#include "elab_pm.h"
#include "../common/elab_assert.h"
#include "../common/elab_log.h"
#include "../os/cmsis_os.h"

ELAB_TAG("EdfDevice");

/* private function prototypes ---------------------------------------------- */
static void _add_device(elab_device_t *me);
static osMutexId_t _edf_mutex(void);

/* private variables -------------------------------------------------------- */
static uint32_t _edf_device_count = 0;
static elab_device_t *_edf_table[ELAB_DEV_NUM_MAX];
static osMutexId_t _mutex_edf = NULL;

/**
 * The edf global mutex attribute.
 */
static const osMutexAttr_t _mutex_attr_edf =
{
    .name = "mutex_edf",
    .attr_bits = osMutexPrioInherit | osMutexRecursive,
    .cb_mem = NULL,
    .cb_size = 0, 
};

/* public function ---------------------------------------------------------- */
/**
 * This function registers a device driver with specified name.
 * @param dev the pointer of device driver structure
 * @param name the device driver's name
 * @return None.
 */
void elab_device_register(elab_device_t *me, elab_device_attr_t *attr)
{
    assert(me != NULL);
    assert(attr != NULL);
    assert(attr->name != NULL);
    assert_name(elab_device_find(attr->name) == NULL, attr->name);

    /* Edf mutex locking. */
    osStatus_t ret = osOK;
    osMutexId_t mutex = _edf_mutex();
    ret = osMutexAcquire(mutex, osWaitForever);
    assert(ret == osOK);

    /* Set the device data. */
    memcpy(&me->attr, attr, sizeof(elab_device_attr_t));
    me->enable_count = 0;
    me->power_state = ELAB_DEVICE_ACTIVE;
    me->busy_count = 0U;
    me->lock_count = 0;
    me->mutex = osMutexNew(&_mutex_attr_edf);
    assert(me->mutex != NULL);

    /* Add the device the edf table. */
    memcpy(&me->attr, attr, sizeof(elab_device_attr_t));
    _add_device(me);

    /* Edf mutex unlocking. */
    ret = osMutexRelease(mutex);
    assert(ret == osOK);
}

/**
 * @brief This function unregisters a device with the device handle.
 * @param me   the pointer of device driver structure
 * @retval None.
 */
void elab_device_unregister(elab_device_t *me)
{
    elab_assert(me != NULL);
    elab_assert(!elab_device_is_enabled(me));
    elab_assert(!elab_device_is_busy(me));

    /* Edf mutex locking. */
    osStatus_t ret = osOK;
    osMutexId_t mutex = _edf_mutex();
    ret = osMutexAcquire(mutex, osWaitForever);
    assert(ret == osOK);

    for (uint32_t i = 0; i < ELAB_DEV_NUM_MAX; i ++)
    {
        if (_edf_table[i] == me)
        {
            osStatus_t ret = osMutexDelete(me->mutex);
            elab_assert(ret == osOK);
            me->mutex = NULL;
            _edf_table[i] = NULL;
            _edf_device_count --;
            break;
        }
    }

    /* Edf mutex unlocking. */
    ret = osMutexRelease(mutex);
    assert(ret == osOK);
}

/**
 * @brief Get the count number in device framework management.
 * @retval Count number of devices.
 */
uint32_t elab_device_get_number(void)
{
    uint32_t num = 0;

    /* Edf mutex locking. */
    osStatus_t ret = osOK;
    osMutexId_t mutex = _edf_mutex();
    ret = osMutexAcquire(mutex, osWaitForever);
    assert(ret == osOK);

    num = _edf_device_count;

    /* Edf mutex unlocking. */
    ret = osMutexRelease(mutex);
    assert(ret == osOK);

    return num;
}

/**
 * This function check the given name is the device's name or not.
 * @param me    Device handle.
 * @param name  Device name.
 * @return True or false.
 */
bool elab_device_of_name(elab_device_t *me, const char *name)
{
    bool of_the_name = false;

    elab_device_lock(me);
    if (strcmp(me->attr.name, name) == 0)
    {
        of_the_name = true;
    }
    elab_device_unlock(me);

    return of_the_name;
}

/**
 * This function finds a device driver by specified name.
 * @param name  Device name.
 * @return Device handle. If not found, return NULL.
 */
elab_device_t *elab_device_find(const char *name)
{
    if (_edf_table[0] != NULL)
    assert_name(_edf_table[0]->attr.name != NULL, name);
    assert(name != NULL);
    
    /* Edf mutex locking. */
    osStatus_t ret = osOK;
    osMutexId_t mutex = _edf_mutex();
    ret = osMutexAcquire(mutex, osWaitForever);
    assert(ret == osOK);

    /* Find the device */
    elab_device_t *me = NULL;
    for (uint32_t i = 0; i < ELAB_DEV_NUM_MAX; i++)
    {
        /* No device yet in the device table. */
        if (_edf_table[i] == NULL)
        {
            break;
        }
        elab_assert(_edf_table[i]->attr.name != NULL);
        /* Device matching */
        if (strcmp(_edf_table[i]->attr.name, name) == 0)
        {
            me = _edf_table[i];
            break;
        }
    }

    /* Edf mutex unlocking. */
    ret = osMutexRelease(mutex);
    assert(ret == osOK);

    return me;
}

/**
 * This function check one device name is valid or not.
 * @param name  Device name.
 * @return Valid if true and invalid if false.
 */
bool elab_device_valid(const char *name)
{
    return elab_device_find(name) == NULL ? false : true;
}

/**
 * @brief This function check one device name is sole or not.
 * @param name  Device name.
 * @return Valid if true and invalid if false.
 */
bool elab_device_is_sole(elab_device_t *me)
{
    elab_device_lock(me);
    bool enable_status = me->attr.sole;
    elab_device_unlock(me);

    return enable_status;
}

/**
 * @brief Check the device is in test mode or not.
 * @param dev       the pointer of device driver structure
 * @retval True or false.
 */
bool elab_device_is_test_mode(elab_device_t *dev)
{
    return (dev->thread_test != NULL) ? true : false;
}

/**
 * @brief Set the test mode for the device.
 * @param dev       The pointer of device driver structure
 * @retval None.
 */
void elab_device_set_test_mode(elab_device_t *dev)
{
    elab_assert(dev != NULL);

    elab_device_lock(dev);
    dev->thread_test = osThreadGetId();
    elab_device_unlock(dev);
}

/**
 * @brief Set the normal mode for the device.
 * @param dev       the pointer of device driver structure
 * @retval None.
 */
void elab_device_set_normal_mode(elab_device_t *dev)
{
    elab_assert(dev != NULL);

    elab_device_lock(dev);
    dev->thread_test = NULL;
    elab_device_unlock(dev);
}

/**
 * @brief This function check one device is enabled or not.
 * @param name  Device name.
 * @return Valid if true and invalid if false.
 */
bool elab_device_is_enabled(elab_device_t *me)
{
    assert(me != NULL);

    elab_device_lock(me);
    bool enable_status = me->enable_count > 0 ? true : false;
    elab_device_unlock(me);

    return enable_status;
}

/**
 * Lock or unlock one device to ensure its thread-safety.
 * @param me        Device handle.
 * @param status    The locking status.
 * @return None.
 */
void __device_mutex_lock(elab_device_t *me, bool status)
{
    elab_assert(me != NULL);
    elab_assert(me->mutex != NULL);

    osStatus_t ret = osOK;

    if (status)
    {
        ret = osMutexAcquire(me->mutex, osWaitForever);
    }
    else
    {
        ret = osMutexRelease(me->mutex);
    }
    assert(ret == osOK);
}

/**
 * This function will enable or disable a device
 * @param me        Device handle.
 * @param status    The locking status.
 * @return the result
 */
elab_err_t __device_enable(elab_device_t *me, bool status)
{
    assert(me != NULL);
    assert(me->ops != NULL);
    assert(me->ops->enable != NULL);

    elab_device_lock(me);
    if (me->power_state != ELAB_DEVICE_ACTIVE)
    {
        elab_device_unlock(me);
        return ELAB_ERR_BUSY;
    }
    
    if (me->attr.sole)
    {
        if (status)
        {
            assert_name(me->enable_count == 0, me->attr.name);
        }
        else
        {
            assert_name(me->enable_count > 0, me->attr.name);
        }
    }
    else
    {
        assert_name(me->enable_count < UINT8_MAX, me->attr.name);
    }
    
    elab_err_t ret = ELAB_OK;
    if (status && me->enable_count == 0)
    {
        ret = me->ops->enable(me, true);
    }
    else if (!status && me->enable_count == 1)
    {
        ret = me->ops->enable(me, false);
    }
    me->enable_count = status ? (me->enable_count + 1) : (me->enable_count - 1);

    elab_device_unlock(me);

    return ret;
}

/**
 * This function will read some data from a device.
 *
 * @param dev       the pointer of device driver structure
 * @param buffer    the data buffer to save read data
 * @param size      the size of buffer
 *
 * @return the actually read size on successful, otherwise negative returned.
 *
 */
int32_t elab_device_read(elab_device_t *me,
                            uint32_t pos, void *buffer, uint32_t size)
{
    assert(me != NULL);
    assert(me->enable_count != 0);
    assert(me->ops != NULL);
    assert(me->ops->read != NULL);

    int32_t ret;
    if (elab_device_is_test_mode(me))
    {
        return ELAB_OK;
    }

    ret = elab_device_busy_acquire(me);
    if (ret != ELAB_OK)
    {
        return ret;
    }
    ret = me->ops->read(me, pos, buffer, size);
    (void)elab_device_busy_release(me);
    return ret;
}

/**
 * This function will write some data to a device.
 *
 * @param me        the pointer of device driver structure.
 * @param buffer    the data buffer to be written to device
 * @param size      the size of buffer
 *
 * @return The actually written size on successful, otherwise negative returned.
 *
 */
int32_t elab_device_write(elab_device_t *me,
                            uint32_t pos, const void *buffer, uint32_t size)
{
    assert(me != NULL);
    assert(me->enable_count != 0);
    assert(me->ops != NULL);
    assert(me->ops->write != NULL);

    int32_t ret;
    if (elab_device_is_test_mode(me))
    {
        return ELAB_OK;
    }

    ret = elab_device_busy_acquire(me);
    if (ret != ELAB_OK)
    {
        return ret;
    }
    ret = me->ops->write(me, pos, buffer, size);
    (void)elab_device_busy_release(me);
    return ret;
}

static elab_err_t device_set_power(elab_device_t *me, bool suspend)
{
    elab_device_power_state_t target = suspend ? ELAB_DEVICE_SUSPENDED : ELAB_DEVICE_ACTIVE;
    elab_err_t (*operation)(elab_device_t *);
    elab_err_t ret = ELAB_OK;

    if (me == NULL || me->mutex == NULL)
    {
        return ELAB_ERR_INVALID;
    }

    if (osMutexAcquire(me->mutex, suspend ? 0U : osWaitForever) != osOK)
    {
        return ELAB_ERR_BUSY;
    }
    if (me->power_state != target)
    {
        if (suspend && me->busy_count != 0U)
        {
            ret = ELAB_ERR_BUSY;
        }
        else if (me->ops == NULL || me->ops->suspend == NULL ||
                 me->ops->resume == NULL)
        {
            ret = ELAB_ERR_NO_SYSTEM;
        }
        else
        {
            operation = suspend ? me->ops->suspend : me->ops->resume;
            elab_pm_lock();
            ret = operation(me);
            if (ret == ELAB_OK)
            {
                me->power_state = target;
            }
            elab_pm_unlock();
        }
    }
    elab_device_unlock(me);
    return ret;
}

elab_err_t elab_device_suspend(elab_device_t *me)
{
    return device_set_power(me, true);
}

elab_err_t elab_device_resume(elab_device_t *me)
{
    return device_set_power(me, false);
}

elab_err_t elab_device_busy_acquire(elab_device_t *me)
{
    elab_err_t ret = ELAB_ERR_BUSY;

    if (me == NULL || me->mutex == NULL)
    {
        return ELAB_ERR_INVALID;
    }
    elab_device_lock(me);
    if (me->power_state == ELAB_DEVICE_ACTIVE && me->busy_count < UINT16_MAX)
    {
        elab_pm_lock();
        ++me->busy_count;
        ret = ELAB_OK;
    }
    elab_device_unlock(me);
    return ret;
}

elab_err_t elab_device_busy_release(elab_device_t *me)
{
    elab_err_t ret = ELAB_ERR_INVALID;

    if (me == NULL || me->mutex == NULL)
    {
        return ret;
    }
    elab_device_lock(me);
    if (me->busy_count != 0U)
    {
        --me->busy_count;
        elab_pm_unlock();
        ret = ELAB_OK;
    }
    elab_device_unlock(me);
    return ret;
}

bool elab_device_is_busy(elab_device_t *me)
{
    bool busy;

    if (me == NULL || me->mutex == NULL)
    {
        return false;
    }
    elab_device_lock(me);
    busy = me->busy_count != 0U;
    elab_device_unlock(me);
    return busy;
}

elab_err_t elab_device_get_power_state(elab_device_t *me,
                                      elab_device_power_state_t *state)
{
    if (me == NULL || me->mutex == NULL || state == NULL)
    {
        return ELAB_ERR_INVALID;
    }
    elab_device_lock(me);
    *state = me->power_state;
    elab_device_unlock(me);
    return ELAB_OK;
}

/* private functions -------------------------------------------------------- */
static osMutexId_t _edf_mutex(void)
{
    if (_mutex_edf == NULL)
    {
        _mutex_edf = osMutexNew(&_mutex_attr_edf);
        assert(_mutex_edf != NULL);
    }

    return _mutex_edf;
}

static void _add_device(elab_device_t *me)
{
    assert(_edf_device_count < ELAB_DEV_NUM_MAX);

    if (_edf_device_count == 0)
    {
        for (uint32_t i = 0; i < ELAB_DEV_NUM_MAX; i ++)
        {
            _edf_table[i] = NULL;
        }
    }
    _edf_table[_edf_device_count ++] = me;
}

/* ----------------------------- end of file -------------------------------- */
