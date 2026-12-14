#include "led.h"
#include "button.h"
#include "light.h"
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

static jmp_buf assertion;
static const char *failed_expression;
static const char *failed_location;
static unsigned int failed_line;

void test_assert_fail(const char *expression, const char *location, unsigned int line)
{
    failed_expression = expression;
    failed_location = location;
    failed_line = line;
    longjmp(assertion, 1);
}

#if defined(CONFIG_EKIT_ASSERT_ELAB) && CONFIG_EKIT_ASSERT_ELAB
/* Use the real eLab declaration; replace only its final halt handler. */
void _assert(const char *expression, uint32_t id, const char *file, uint32_t line)
{
    (void)id;
    test_assert_fail(expression, file, line);
}
#endif

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "check failed at line %d: %s\n", __LINE__, #condition); \
    return 1; } } while (0)

#define EXPECT_ASSERT(statement) do { \
    failed_expression = NULL; \
    if (setjmp(assertion) == 0) { statement; CHECK(0); } \
    CHECK(failed_expression != NULL && failed_location != NULL && failed_line != 0); \
} while (0)

int main(void)
{
    led_t invalid = {0};
    button_t invalid_button = {0};
    light_t invalid_light = {0};
    unsigned int line = __LINE__ + 2;
    if (setjmp(assertion) == 0) {
        EKIT_ASSERT(0);
        CHECK(0);
    }
    CHECK(failed_line == line);
    CHECK(strstr(failed_expression, "0") != NULL);
    /* Macro remains safe inside an unbraced if/else. */
    if (1)
        EKIT_ASSERT(1);
    else
        CHECK(0);
    EXPECT_ASSERT(led_on(NULL));
    EXPECT_ASSERT(led_toggle(NULL));
    EXPECT_ASSERT((void)led_is_on(NULL));
    EXPECT_ASSERT(led_off(&invalid));
    EXPECT_ASSERT((void)led_blink(NULL, 100, 100));
    EXPECT_ASSERT(led_set_value(NULL, 1));
    EXPECT_ASSERT(led_update(NULL, 1));
    EXPECT_ASSERT(button_update(NULL, 1));
    EXPECT_ASSERT((void)button_is_pressed(NULL));
    EXPECT_ASSERT((void)button_take_event(NULL, BUTTON_EVENT_CLICK));
    EXPECT_ASSERT((void)button_take_events(&invalid_button));
    EXPECT_ASSERT((void)button_get_repeat_count(NULL));
    EXPECT_ASSERT((void)light_set(NULL, 50));
    EXPECT_ASSERT(light_on(NULL));
    EXPECT_ASSERT(light_toggle(NULL));
    EXPECT_ASSERT(light_off(&invalid_light));
    EXPECT_ASSERT((void)light_blink(NULL, 100, 100));
    EXPECT_ASSERT(light_set_value(NULL, 1));
    EXPECT_ASSERT(light_update(NULL, 1));
    EXPECT_ASSERT((void)light_get_brightness(NULL));
    /* Recoverable invalid initialization continues to return false. */
    CHECK(!led_init(NULL, NULL, NULL));
    CHECK(!light_init(NULL, NULL, NULL));
    return 0;
}
