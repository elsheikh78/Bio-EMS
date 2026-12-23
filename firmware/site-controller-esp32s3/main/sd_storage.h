#pragma once
#include <stdbool.h>
bool bioems_sd_mount(void);
bool bioems_sd_is_mounted(void);

bool bioems_sd_usage(unsigned *percent);
