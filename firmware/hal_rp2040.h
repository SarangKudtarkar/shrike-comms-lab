#ifndef HAL_RP2040_H
#define HAL_RP2040_H
#include "cmd.h"

void hal_rp2040_init(void);
const hal_ops_t *hal_rp2040_ops(void);

#endif
