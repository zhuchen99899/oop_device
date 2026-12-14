/*
 * eLab PWM controller interface.
 *
 * A hardware PWM peripheral is registered once as a controller device. PWM
 * outputs are described by immutable specs containing the controller, channel,
 * period and output flags. A spec is not registered as a separate device.
 */

#ifndef ELAB_PWM_H
#define ELAB_PWM_H

#include "../elab_device.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t elab_pwm_channel_t;
typedef uint16_t elab_pwm_flags_t;

/* The pulse is active high unless inverted polarity is requested. */
#define ELAB_PWM_POLARITY_NORMAL          (0U)
#define ELAB_PWM_POLARITY_INVERTED        (1U << 0)

/* Select the normal output or the complementary (N) output of a channel. */
#define ELAB_PWM_OUTPUT_NORMAL            (0U)
#define ELAB_PWM_OUTPUT_COMPLEMENTARY     (1U << 1)

#define ELAB_PWM_FLAGS_MASK               \
    (ELAB_PWM_POLARITY_INVERTED | ELAB_PWM_OUTPUT_COMPLEMENTARY)

#define ELAB_PWM_CHANNEL_COUNT_MAX        (32U)

/* Convert a nonzero frequency in Hz to a period in whole nanoseconds. */
#define ELAB_PWM_HZ_TO_PERIOD_NS(_hz)      ((uint32_t)(1000000000UL / (_hz)))

struct elab_pwm_controller;

typedef struct elab_pwm_controller_ops
{
    elab_err_t (*init)(const struct elab_pwm_controller *controller);

    /*
     * Configure one channel. period_ns is the complete PWM period and
     * pulse_ns is the logical active time. The driver applies polarity and
     * selects the normal or complementary output according to flags.
     */
    elab_err_t (*set)(const struct elab_pwm_controller *controller,
                      elab_pwm_channel_t channel,
                      uint32_t period_ns,
                      uint32_t pulse_ns,
                      elab_pwm_flags_t flags);
} elab_pwm_controller_ops_t;

typedef struct elab_pwm_controller
{
    elab_device_t super;
    const elab_pwm_controller_ops_t *ops;
    const void *config;
    uint32_t channel_mask;
    bool ready;
} elab_pwm_controller_t;

typedef struct elab_pwm_spec
{
    elab_pwm_controller_t *controller;
    elab_pwm_channel_t channel;
    uint32_t period_ns;
    elab_pwm_flags_t flags;
} elab_pwm_spec_t;

#define ELAB_PWM_SPEC_INITIALIZER(                                      \
    _controller, _channel, _period_ns, _flags)                           \
    {                                                                    \
        &(_controller),                                                  \
        (elab_pwm_channel_t)(_channel),                                  \
        (uint32_t)(_period_ns),                                          \
        (elab_pwm_flags_t)(_flags)                                       \
    }

#define ELAB_PWM_SPEC_DEFINE(                                           \
    _id, _controller, _channel, _period_ns, _flags)                      \
    static const elab_pwm_spec_t _id =                                   \
        ELAB_PWM_SPEC_INITIALIZER(                                       \
            _controller, _channel, _period_ns, _flags)

/* Register and initialize one hardware PWM controller. */
elab_err_t elab_pwm_controller_register(
    elab_pwm_controller_t *controller,
    const char *name,
    const elab_pwm_controller_ops_t *ops,
    const void *config,
    uint32_t channel_mask);

elab_pwm_controller_t *elab_pwm_controller_find(const char *name);

bool elab_pwm_controller_is_ready(
    const elab_pwm_controller_t *controller);

/* Direct controller/channel interface. */
elab_err_t elab_pwm_set(elab_pwm_controller_t *controller,
                        elab_pwm_channel_t channel,
                        uint32_t period_ns,
                        uint32_t pulse_ns,
                        elab_pwm_flags_t flags);

/* Spec-based interfaces for board devices and application drivers. */
elab_err_t elab_pwm_set_spec(const elab_pwm_spec_t *spec,
                             uint32_t pulse_ns);

elab_err_t elab_pwm_set_duty_spec(const elab_pwm_spec_t *spec,
                                  uint8_t duty_percent);

#ifdef __cplusplus
}
#endif

#endif /* ELAB_PWM_H */
