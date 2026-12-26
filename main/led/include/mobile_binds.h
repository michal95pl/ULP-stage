#pragma once

#include <stdint.h>
#include "mobile_state.h"

void mobile_binds_init(void);
void mobile_binds_update(const mobile_state_t *raw_state);
void mobile_binds_apply(mobile_state_t *state_copy);