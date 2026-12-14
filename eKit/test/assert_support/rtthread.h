/* Test double for the RT-Thread macro contract, not a target SDK. */
#ifndef EKIT_TEST_RTTHREAD_H
#define EKIT_TEST_RTTHREAD_H
void test_assert_fail(const char *expression, const char *location, unsigned int line);
#define RT_ASSERT(condition) if (!(condition)) { \
    test_assert_fail(#condition, __func__, __LINE__); }
#endif
