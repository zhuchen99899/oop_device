/*
 * eLab GPIO 控制器接口。
 *
 * 每个 GPIO 控制器注册为一个 eLab 设备。GPIO spec 是只读描述数据，
 * 保存控制器、引脚编号和配置标志。
 */

#ifndef ELAB_GPIO_H
#define ELAB_GPIO_H

#include "../elab_device.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t elab_gpio_pin_t;        /* 控制器内部的引脚编号。 */
typedef uint32_t elab_gpio_flags_t;      /* 完整的运行时配置标志。 */
typedef uint16_t elab_gpio_spec_flags_t; /* 引脚的静态描述标志。 */

/* 逻辑有效电平。 */
#define ELAB_GPIO_ACTIVE_HIGH          (0UL)
#define ELAB_GPIO_ACTIVE_LOW           (1UL << 0)

/* 输出驱动类型，默认为推挽输出。 */
#define ELAB_GPIO_PUSH_PULL            (0UL)
#define ELAB_GPIO_SINGLE_ENDED         (1UL << 1)
#define ELAB_GPIO_LINE_OPEN_DRAIN      (1UL << 2)
#define ELAB_GPIO_LINE_OPEN_SOURCE     (1UL << 3)
#define ELAB_GPIO_OPEN_DRAIN           \
    (ELAB_GPIO_SINGLE_ENDED | ELAB_GPIO_LINE_OPEN_DRAIN)
#define ELAB_GPIO_OPEN_SOURCE          \
    (ELAB_GPIO_SINGLE_ENDED | ELAB_GPIO_LINE_OPEN_SOURCE)

/* 输入上拉和下拉配置。 */
#define ELAB_GPIO_PULL_NONE            (0UL)
#define ELAB_GPIO_PULL_UP              (1UL << 4)
#define ELAB_GPIO_PULL_DOWN            (1UL << 5)

/*
 * 第 8～15 位保留给控制器或 MCU 的专用标志，例如 STM32 输出速度。
 */

/* 引脚方向和输出初始状态。 */
#define ELAB_GPIO_DISCONNECTED         (0UL)
#define ELAB_GPIO_INPUT                (1UL << 16)
#define ELAB_GPIO_OUTPUT               (1UL << 17)
#define ELAB_GPIO_OUTPUT_INIT_LOW      (1UL << 18)
#define ELAB_GPIO_OUTPUT_INIT_HIGH     (1UL << 19)
#define ELAB_GPIO_OUTPUT_INIT_LOGICAL  (1UL << 20)

#define ELAB_GPIO_OUTPUT_LOW           \
    (ELAB_GPIO_OUTPUT | ELAB_GPIO_OUTPUT_INIT_LOW)
#define ELAB_GPIO_OUTPUT_HIGH          \
    (ELAB_GPIO_OUTPUT | ELAB_GPIO_OUTPUT_INIT_HIGH)
#define ELAB_GPIO_OUTPUT_INACTIVE      \
    (ELAB_GPIO_OUTPUT | ELAB_GPIO_OUTPUT_INIT_LOW | \
     ELAB_GPIO_OUTPUT_INIT_LOGICAL)
#define ELAB_GPIO_OUTPUT_ACTIVE        \
    (ELAB_GPIO_OUTPUT | ELAB_GPIO_OUTPUT_INIT_HIGH | \
     ELAB_GPIO_OUTPUT_INIT_LOGICAL)

#define ELAB_GPIO_PIN_COUNT_MAX        (32U)

typedef uint32_t elab_gpio_int_flags_t;

/* Physical interrupt edges used by controller-level APIs. */
#define ELAB_GPIO_INT_DISABLED         (0UL)
#define ELAB_GPIO_INT_EDGE_RISING      (1UL << 0)
#define ELAB_GPIO_INT_EDGE_FALLING     (1UL << 1)
#define ELAB_GPIO_INT_EDGE_BOTH        \
    (ELAB_GPIO_INT_EDGE_RISING | ELAB_GPIO_INT_EDGE_FALLING)

/* Logical edges accepted by the GPIO-spec helper. */
#define ELAB_GPIO_INT_EDGE_TO_ACTIVE   (1UL << 2)
#define ELAB_GPIO_INT_EDGE_TO_INACTIVE (1UL << 3)

struct elab_gpio_controller;
struct elab_gpio_callback;

/* Executed in GPIO ISR context. Keep handlers short and ISR-safe. */
typedef void (*elab_gpio_callback_handler_t)(
    const struct elab_gpio_controller *controller,
    struct elab_gpio_callback *callback,
    uint32_t pins);

typedef struct elab_gpio_callback
{
    struct elab_gpio_callback *next;
    struct elab_gpio_controller *controller;
    elab_gpio_callback_handler_t handler;
    void *user_data;
    uint32_t pin_mask;
} elab_gpio_callback_t;

/* 由具体 GPIO 控制器驱动实现的硬件操作接口。 */
typedef struct elab_gpio_controller_ops
{
    /* 初始化整个 GPIO 控制器。 */
    elab_err_t (*init)(const struct elab_gpio_controller *controller);

    /* 配置一个引脚的方向、电气属性和初始状态。 */
    elab_err_t (*pin_configure)(
        const struct elab_gpio_controller *controller,
        elab_gpio_pin_t pin,
        elab_gpio_flags_t flags);

    /* 读取引脚物理电平，不进行逻辑电平反转。 */
    elab_err_t (*get_status_raw)(
        const struct elab_gpio_controller *controller,
        elab_gpio_pin_t pin,
        bool *status);

    /* 设置引脚物理电平，不进行逻辑电平反转。 */
    elab_err_t (*set_status_raw)(
        const struct elab_gpio_controller *controller,
        elab_gpio_pin_t pin,
        bool status);

    /* Optional GPIO interrupt operations implemented by the controller. */
    elab_err_t (*pin_interrupt_configure)(
        const struct elab_gpio_controller *controller,
        elab_gpio_pin_t pin,
        elab_gpio_int_flags_t flags);
    elab_err_t (*manage_callback)(
        const struct elab_gpio_controller *controller,
        elab_gpio_callback_t *callback,
        bool add);
} elab_gpio_controller_ops_t;

/* 一个 GPIO 控制器设备，管理同一 GPIO 端口中的全部引脚。 */
typedef struct elab_gpio_controller
{
    elab_device_t super;                       /* eLab 设备基类。 */
    const elab_gpio_controller_ops_t *ops;    /* 硬件驱动操作接口。 */
    const void *config;                       /* 驱动专用只读配置。 */
    /* 记录每个引脚配置的逻辑有效电平。 */
    uint32_t active_low_mask;
    bool ready;                               /* 控制器初始化结果。 */
} elab_gpio_controller_t;

/* 供上层设备驱动使用的静态 GPIO 引脚描述。 */
typedef struct elab_gpio_spec
{
    elab_gpio_controller_t *controller; /* GPIO 控制器设备。 */
    elab_gpio_pin_t pin;                 /* 控制器内部的引脚编号。 */
    /* 有效电平、上下拉、驱动类型和控制器专用属性。 */
    elab_gpio_spec_flags_t flags;
} elab_gpio_spec_t;

/* 初始化一个 GPIO spec，不会额外注册 eLab 设备。 */
#define ELAB_GPIO_SPEC_INITIALIZER(_controller, _pin, _flags)               \
    {                                                                        \
        &(_controller),                                                      \
        (elab_gpio_pin_t)(_pin),                                             \
        (elab_gpio_spec_flags_t)(_flags)                                     \
    }

/* 在只读存储区中定义一个不可修改的 GPIO spec。 */
#define ELAB_GPIO_SPEC_DEFINE(_id, _controller, _pin, _flags)               \
    static const elab_gpio_spec_t _id =                                     \
        ELAB_GPIO_SPEC_INITIALIZER(_controller, _pin, _flags)

/* 注册并初始化一个 GPIO 控制器设备。 */
elab_err_t elab_gpio_controller_register(
    elab_gpio_controller_t *controller,
    const char *name,
    const elab_gpio_controller_ops_t *ops,
    const void *config);

/* 根据设备名称查找已经注册的 GPIO 控制器。 */
elab_gpio_controller_t *elab_gpio_controller_find(const char *name);

/* 判断 GPIO 控制器是否初始化成功。 */
bool elab_gpio_controller_is_ready(const elab_gpio_controller_t *controller);

/* 通过控制器和引脚编号直接配置一个 GPIO 引脚。 */
elab_err_t elab_gpio_pin_configure(elab_gpio_controller_t *controller,
                                   elab_gpio_pin_t pin,
                                   elab_gpio_flags_t flags);

/* 合并 spec 静态标志和使用者标志，然后配置对应引脚。 */
elab_err_t elab_gpio_pin_configure_spec(const elab_gpio_spec_t *spec,
                                        elab_gpio_flags_t extra_flags);

/* 逻辑状态接口：自动处理 ELAB_GPIO_ACTIVE_LOW。 */

/* 通过控制器和引脚编号读取逻辑状态，并处理 ACTIVE_LOW。 */
elab_err_t elab_gpio_pin_get(elab_gpio_controller_t *controller,
                             elab_gpio_pin_t pin,
                             bool *status);

/* 通过控制器和引脚编号设置逻辑状态，并处理 ACTIVE_LOW。 */
elab_err_t elab_gpio_pin_set(elab_gpio_controller_t *controller,
                             elab_gpio_pin_t pin,
                             bool status);

/* 通过 GPIO spec 读取逻辑状态，通常供上层设备驱动使用。 */
elab_err_t elab_gpio_pin_get_spec(const elab_gpio_spec_t *spec, bool *status);

/* 通过 GPIO spec 设置逻辑状态，通常供上层设备驱动使用。 */
elab_err_t elab_gpio_pin_set_spec(const elab_gpio_spec_t *spec, bool status);

/* 原始电平接口：数据直接传递给驱动，不进行逻辑电平反转。 */

/* 直接读取引脚物理电平，忽略 ACTIVE_LOW。 */
elab_err_t elab_gpio_pin_get_raw(elab_gpio_controller_t *controller,
                                 elab_gpio_pin_t pin,
                                 bool *status);

/* 直接设置引脚物理电平，忽略 ACTIVE_LOW。 */
elab_err_t elab_gpio_pin_set_raw(elab_gpio_controller_t *controller,
                                 elab_gpio_pin_t pin,
                                 bool status);

/* 通过 GPIO spec 读取物理电平，忽略 ACTIVE_LOW。 */
elab_err_t elab_gpio_pin_get_raw_spec(const elab_gpio_spec_t *spec,
                                      bool *status);

/* 通过 GPIO spec 设置物理电平，忽略 ACTIVE_LOW。 */
elab_err_t elab_gpio_pin_set_raw_spec(const elab_gpio_spec_t *spec,
                                      bool status);

/* Configure physical rising/falling edges on a controller pin. */
elab_err_t elab_gpio_pin_interrupt_configure(
    elab_gpio_controller_t *controller,
    elab_gpio_pin_t pin,
    elab_gpio_int_flags_t flags);

/* Configure a physical or logical edge using a GPIO spec. */
elab_err_t elab_gpio_pin_interrupt_configure_spec(
    const elab_gpio_spec_t *spec,
    elab_gpio_int_flags_t flags);

void elab_gpio_init_callback(elab_gpio_callback_t *callback,
                             elab_gpio_callback_handler_t handler,
                             uint32_t pin_mask,
                             void *user_data);
elab_err_t elab_gpio_add_callback(elab_gpio_controller_t *controller,
                                  elab_gpio_callback_t *callback);
elab_err_t elab_gpio_remove_callback(elab_gpio_controller_t *controller,
                                     elab_gpio_callback_t *callback);
elab_err_t elab_gpio_add_callback_spec(const elab_gpio_spec_t *spec,
                                       elab_gpio_callback_t *callback);
elab_err_t elab_gpio_remove_callback_spec(const elab_gpio_spec_t *spec,
                                          elab_gpio_callback_t *callback);

#ifdef __cplusplus
}
#endif

#endif /* ELAB_GPIO_H */
