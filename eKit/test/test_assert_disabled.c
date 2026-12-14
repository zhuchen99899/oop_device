#include "ekit_assert.h"

int main(void)
{
    int evaluated = 0;
    EKIT_ASSERT(++evaluated);
    if (1)
        EKIT_ASSERT(0);
    else
        return 1;
    return evaluated != 0;
}
