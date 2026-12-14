/*
 * eLab Project
 * Copyright (c) 2023, EventOS Team, <event-os@outlook.com>
 */

#ifndef ELAB_DEVICE_H
#define ELAB_DEVICE_H

/* includes ----------------------------------------------------------------- */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "../common/elab_def.h"
#include "../os/cmsis_os.h"

#ifdef __cplusplus
extern "C" {
#endif

/* public config ------------------------------------------------------------ */
#define ELAB_DEV_NUM_MAX                (64)
#define ELAB_DEV_PALTFORM               ELAB_PALTFORM_RTOS

/* public define ------------------------------------------------------------ */
enum elab_device_type
{
    ELAB_DEVICE_NULL = 0,

    ELAB_DEVICE_PIN,
    ELAB_DEVICE_PWM,
    ELAB_DEVICE_ADC,
    ELAB_DEVICE_DAC,
    ELAB_DEVICE_UART,
    ELAB_DEVICE_I2C_BUS,
    ELAB_DEVICE_I2C,
    ELAB_DEVICE_SPI_BUS,
    ELAB_DEVICE_SPI,
    ELAB_DEVICE_CAN,
    ELAB_DEVICE_WATCHDOG,
    ELAB_DEVICE_RTC,
    ELAB_DEVICE_GPIO,
    ELAB_DEVICE_UNKNOWN,

    ELAB_DEVICE_NORMAL_MAX,
};

enum elab_device_layer
{
    ELAB_DEV_LAYER_NORAML = 0,                  /* On-chip device mode */
    ELAB_DEV_LAYER_USER,                        /* User defined device mode */
};

enum elab_device_boot_level
{
    ELAB_DEV_BOOT_L0 = 0,                       /* The lowest */
    ELAB_DEV_BOOT_L1,
    ELAB_DEV_BOOT_L2,
    ELAB_DEV_BOOT_L3,
    ELAB_DEV_BOOT_L4,
    ELAB_DEV_BOOT_L5,
    ELAB_DEV_BOOT_L6,
    ELAB_DEV_BOOT_L7,
};

/* public typedef ----------------------------------------------------------- */
typedef struct elab_device_attr
{
    const char *name;
    bool sole;
    uint8_t type;
} elab_device_attr_t;

struct elab_device;

typedef enum
{
    ELAB_DEVICE_ACTIVE,
    ELAB_DEVICE_SUSPENDED,
} elab_device_power_state_t;

typedef struct elab_driver
{
    struct elab_driver *next;
    struct elab_device *device;
    const char *name;
    void *ops;
    uint8_t type;
    uint8_t layer;
    uint8_t level;
    bool enabled;
} elab_driver_t;

typedef struct elab_device
{
    elab_device_attr_t attr;

    uint8_t enable_count;
#if (ELAB_DEV_PALTFORM == ELAB_PALTFORM_RTOS)
    uint8_t lock_count;
    osMutexId_t mutex;
#endif
    osThreadId_t thread_test;

    /* common device interface */
    const struct elab_dev_ops *ops;
    void *user_data;
    elab_device_power_state_t power_state;
    uint16_t busy_count;
} elab_device_t;

typedef struct elab_dev_ops
{
    elab_err_t (* enable)(elab_device_t *me, bool status);
    int32_t (* read)(elab_device_t *me, uint32_t pos, void *buffer, uint32_t size);
    int32_t (* write)(elab_device_t *me, uint32_t pos, const void *buffer, uint32_t size);
#if (ELAB_DEV_PALTFORM == ELAB_PALTFORM_POLL)
    void (* poll)(elab_device_t *me);
    elab_err_t (* isr_enable)(elab_device_t *me, bool status);
#endif
    /* 失败时由驱动保留调用前的硬件状态。 */
    elab_err_t (*suspend)(elab_device_t *me);
    elab_err_t (*resume)(elab_device_t *me);
} elab_dev_ops_t;

#define ELAB_DEVICE_CAST(_dev)      ((elab_device_t *)_dev)

/* public functions --------------------------------------------------------- */
/**
 * @brief This function registers a device with its atttibutes.
 * @param me    Device handle
 * @param attr  the device driver's atttibute.
 * @return None.
 */
void elab_device_register(elab_device_t *me, elab_device_attr_t *attr);
void elab_device_unregister(elab_device_t *me);

/* 设备休眠与 Busy 接口在任务上下文调用。 */
elab_err_t elab_device_suspend(elab_device_t *me);
elab_err_t elab_device_resume(elab_device_t *me);
/* 每次成功获取同时持有系统休眠锁，异步操作应在完成后释放。 */
elab_err_t elab_device_busy_acquire(elab_device_t *me);
elab_err_t elab_device_busy_release(elab_device_t *me);
bool elab_device_is_busy(elab_device_t *me);
elab_err_t elab_device_get_power_state(elab_device_t *me,
                                      elab_device_power_state_t *state);

/**
 * @brief This function finds a device driver by specified name.
 * @param name  Device name.
 * @param attr  the device driver's atttibute.
 * @return Device handle. If not found, return NULL.
 */
elab_device_t *elab_device_find(const char *name);

/**
 * This function check the given name is the device's name or not.
 * @param me    Device handle.
 * @param name  Device name.
 * @return True or false.
 */
bool elab_device_of_name(elab_device_t *me, const char *name);

/**
 * @brief This function check one device name is valid or not.
 * @param name  Device name.
 * @return Valid if true and invalid if false.
 */
bool elab_device_valid(const char *name);

/**
 * @brief This function check one device name is sole or not.
 * @param name  Device name.
 * @return Valid if true and invalid if false.
 */
bool elab_device_is_sole(elab_device_t *me);

/**
 * @brief Check the device is in test mode or not.
 * @param dev       the pointer of device driver structure
 * @retval True or false.
 */
bool elab_device_is_test_mode(elab_device_t *me);

/**
 * @brief Set the test mode for the device.
 * @param dev       The pointer of device driver structure
 * @retval None.
 */
void elab_device_set_test_mode(elab_device_t *me);

/**
 * @brief Set the normal mode for the device.
 * @param dev       the pointer of device driver structure
 * @retval None.
 */
void elab_device_set_normal_mode(elab_device_t *me);

/**
 * @brief This function check one device is enabled or not.
 * @param name  Device name.
 * @return Valid if true and invalid if false.
 */
bool elab_device_is_enabled(elab_device_t *me);

/**
 * @brief Device general reading function.
 * @param me        Device handle.
 * @param pos       Reading position
 * @param buffer    Reading buffer.
 * @param size      Expected read size.
 * @return if > 0, actual reading size; if < 0, error ID.
 */
int32_t elab_device_read(elab_device_t *me,
                            uint32_t pos, void *buffer, uint32_t size);

/**
 * @brief Device general writting function.
 * @param me        Device handle.
 * @param pos       Writting position
 * @param buffer    Writting buffer.
 * @param size      Expected writting size.
 * @return if > 0, actual writting size; if < 0, error ID.
 */
int32_t elab_device_write(elab_device_t *me,
                            uint32_t pos, const void *buffer, uint32_t size);

/**
 * @brief Open the given device.
 * @param _dev  Device handle.
 * @return None.
 */
#define elab_device_open(_dev)              __device_enable(ELAB_DEVICE_CAST(_dev), true)

/**
 * @brief Close the given device.
 * @param _dev  Device handle.
 * @return None.
 */
#define elab_device_close(_dev)             __device_enable(ELAB_DEVICE_CAST(_dev), false)

/**
 * @brief Lock the device to ensure its thread-safety.
 * @param _dev  Device handle.
 * @return None.
 */
#define elab_device_lock(_dev)              __device_mutex_lock(ELAB_DEVICE_CAST(_dev), true)

/**
 * @brief Unlock the device to ensure its thread-safety.
 * @param _dev  Device handle.
 * @return None.
 */
#define elab_device_unlock(_dev)            __device_mutex_lock(ELAB_DEVICE_CAST(_dev), false)

/* private function --------------------------------------------------------- */
void __device_mutex_lock(elab_device_t *me, bool status);
elab_err_t __device_enable(elab_device_t *me, bool status);

/* private define ----------------------------------------------------------- */
/* eLab platform */
#define ELAB_PALTFORM_RTOS                  (0)
#define ELAB_PALTFORM_POLL                  (1)
#define ELAB_PALTFORM_BASIC_OS              (2)

#ifdef __cplusplus
}
#endif

#endif /* ELAB_DEVICE_H */

/* ----------------------------- end of file -------------------------------- */
