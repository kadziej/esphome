#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER

namespace esphome::matter {

/// Load or generate the pairing code and register the providers that Matter reads the device's identity from.
/// Must be called before Matter starts.
bool setup_commissioning();

/// Log the pairing codes.
void dump_commissioning_config();

}  // namespace esphome::matter
#endif
