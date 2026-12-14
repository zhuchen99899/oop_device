/* Test double for the Zephyr macro contract, not a target SDK. */
#ifndef EKIT_TEST_ZEPHYR_ASSERT_H
#define EKIT_TEST_ZEPHYR_ASSERT_H
void test_assert_fail(const char *expression, const char *location, unsigned int line);
#define __ASSERT(condition, ...) do { if (!(condition)) \
    test_assert_fail(#condition, __FILE__, __LINE__); } while (0)
#endif
