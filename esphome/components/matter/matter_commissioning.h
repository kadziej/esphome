#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER

namespace esphome::matter {

/// Load or generate the pairing code and register the providers that Matter reads the device's identity from.
/// Must be called before Matter starts.
bool setup_commissioning();

/// Log the pairing code, and also draw it as a QR code if a phone can scan it to pair the device now.
void dump_commissioning_config(bool draw_qr_code);

}  // namespace esphome::matter
#endif
