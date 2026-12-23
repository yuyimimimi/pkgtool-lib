#include "k210.boot/subsystem.h"

struct k210_boot {
    int initialized;
};

static struct k210_boot k210_boot;

int k210_boot_init(void)
{
    k210_boot.initialized = 1;
    return 0;
}

void k210_boot_release(void)
{
    k210_boot.initialized = 0;
}
