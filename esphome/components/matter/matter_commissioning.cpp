#include "matter_commissioning.h"
#ifdef USE_MATTER

#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "esphome/core/version.h"

#include <esp_matter_providers.h>

#include <crypto/CHIPCryptoPAL.h>
#include <lib/support/CodeUtils.h>
#include <lib/support/Span.h>
#include <platform/CHIPDeviceConfig.h>
#include <platform/CommissionableDataProvider.h>
#include <platform/DeviceInstanceInfoProvider.h>
#include <setup_payload/ManualSetupPayloadGenerator.h>
#include <setup_payload/QRCodeSetupPayloadGenerator.h>
#include <setup_payload/SetupPayload.h>

#include <qrcode.h>

#include <cinttypes>
#include <cstring>

namespace esphome::matter {

ESPHOME_LOG_TAG(TAG, "matter");

static constexpr uint32_t SPAKE2P_ITERATIONS = 1000;
static constexpr size_t SPAKE2P_SALT_SIZE = 32;
static constexpr uint32_t MAX_PASSCODE = 99999998;
static constexpr uint32_t PREFERENCE_VERSION = 1;

struct PairingData {
  uint32_t passcode;
  uint16_t discriminator;
} __attribute__((packed));

static bool is_valid_passcode(uint32_t passcode) {
  // Matter Core Specification 5.1.7.1: these passcodes are not allowed
  return passcode != 0 && passcode <= MAX_PASSCODE && passcode % 11111111 != 0 && passcode != 12345678 &&
         passcode != 87654321;
}

class ESPHomeCommissionableDataProvider : public chip::DeviceLayer::CommissionableDataProvider {
 public:
  bool load() {
    if (!random_bytes(this->salt_, sizeof(this->salt_)))
      return false;
#ifdef MATTER_PASSCODE
    this->data_ = {.passcode = MATTER_PASSCODE, .discriminator = MATTER_DISCRIMINATOR};
#else
    auto pref =
        global_preferences->make_preference<PairingData>(fnv1_hash("matter_pairing") ^ PREFERENCE_VERSION, true);
    if (!pref.load(&this->data_) || !is_valid_passcode(this->data_.passcode)) {
      do {
        // More bits than needed, so that reducing the range doesn't make some passcodes noticeably more likely
        uint64_t random;
        if (!random_bytes(reinterpret_cast<uint8_t *>(&random), sizeof(random)))
          return false;
        this->data_.discriminator = random & 0xFFF;
        this->data_.passcode = (random >> 12) % (MAX_PASSCODE + 1);
      } while (!is_valid_passcode(this->data_.passcode));
      // Saved at once, because the code may be written down before the next periodic save
      if (!pref.save(&this->data_) || !global_preferences->sync()) {
        ESP_LOGW(TAG, "Failed to save the pairing code; it changes at the next restart");
      }
    }
#endif
    return true;
  }

  const PairingData &data() const { return this->data_; }

  // The names of these methods are defined by the Matter SDK
  // NOLINTBEGIN(readability-identifier-naming)
  CHIP_ERROR GetSetupDiscriminator(uint16_t &discriminator) override {
    discriminator = this->data_.discriminator;
    return CHIP_NO_ERROR;
  }
  CHIP_ERROR SetSetupDiscriminator(uint16_t) override { return CHIP_ERROR_NOT_IMPLEMENTED; }
  CHIP_ERROR GetSpake2pIterationCount(uint32_t &iteration_count) override {
    iteration_count = SPAKE2P_ITERATIONS;
    return CHIP_NO_ERROR;
  }
  CHIP_ERROR GetSpake2pSalt(chip::MutableByteSpan &salt) override {
    return chip::CopySpanToMutableSpan(chip::ByteSpan(this->salt_), salt);
  }
  // Only called when a commissioning window opens, so a paired device doesn't spend time on this when it starts
  CHIP_ERROR GetSpake2pVerifier(chip::MutableByteSpan &verifier, size_t &verifier_size) override {
    verifier_size = chip::Crypto::kSpake2p_VerifierSerialized_Length;
    VerifyOrReturnError(verifier.size() >= verifier_size, CHIP_ERROR_BUFFER_TOO_SMALL);
    chip::Crypto::Spake2pVerifier generated;
    ReturnErrorOnFailure(generated.Generate(SPAKE2P_ITERATIONS, chip::ByteSpan(this->salt_), this->data_.passcode));
    return generated.Serialize(verifier);
  }
  CHIP_ERROR GetSetupPasscode(uint32_t &passcode) override {
    passcode = this->data_.passcode;
    return CHIP_NO_ERROR;
  }
  CHIP_ERROR SetSetupPasscode(uint32_t) override { return CHIP_ERROR_NOT_IMPLEMENTED; }
  // NOLINTEND(readability-identifier-naming)

 protected:
  PairingData data_{};
  uint8_t salt_[SPAKE2P_SALT_SIZE];
};

static CHIP_ERROR copy_string(const char *value, char *buf, size_t buf_size) {
  // Limited rather than rejected, because names from the YAML config can be longer than Matter allows
  size_t length = strnlen(value, buf_size - 1);
  memcpy(buf, value, length);
  buf[length] = '\0';
  return CHIP_NO_ERROR;
}

class ESPHomeDeviceInstanceInfoProvider : public chip::DeviceLayer::DeviceInstanceInfoProvider {
 public:
  // NOLINTBEGIN(readability-identifier-naming)
  CHIP_ERROR GetVendorName(char *buf, size_t size) override { return copy_string(MATTER_VENDOR_NAME, buf, size); }
  CHIP_ERROR GetVendorId(uint16_t &vendor_id) override {
    vendor_id = CHIP_DEVICE_CONFIG_DEVICE_VENDOR_ID;
    return CHIP_NO_ERROR;
  }
  CHIP_ERROR GetProductName(char *buf, size_t size) override { return copy_string(MATTER_PRODUCT_NAME, buf, size); }
  CHIP_ERROR GetProductId(uint16_t &product_id) override {
    product_id = CHIP_DEVICE_CONFIG_DEVICE_PRODUCT_ID;
    return CHIP_NO_ERROR;
  }
  CHIP_ERROR GetPartNumber(char *buf, size_t size) override { return copy_string("", buf, size); }
  CHIP_ERROR GetProductURL(char *buf, size_t size) override { return copy_string("https://esphome.io", buf, size); }
  CHIP_ERROR GetProductLabel(char *buf, size_t size) override { return copy_string("", buf, size); }
  CHIP_ERROR GetSerialNumber(char *buf, size_t size) override {
    char mac[MAC_ADDRESS_BUFFER_SIZE];
    get_mac_address_into_buffer(mac);
    return copy_string(mac, buf, size);
  }
  CHIP_ERROR GetManufacturingDate(uint16_t &, uint8_t &, uint8_t &) override { return CHIP_ERROR_NOT_IMPLEMENTED; }
  CHIP_ERROR GetHardwareVersion(uint16_t &version) override {
    version = 0;
    return CHIP_NO_ERROR;
  }
  CHIP_ERROR GetHardwareVersionString(char *buf, size_t size) override {
    return copy_string(ESPHOME_VARIANT, buf, size);
  }
  CHIP_ERROR GetRotatingDeviceIdUniqueId(chip::MutableByteSpan &) override { return CHIP_ERROR_NOT_IMPLEMENTED; }
  // NOLINTEND(readability-identifier-naming)
};

static ESPHomeCommissionableDataProvider s_data_provider;      // NOLINT
static ESPHomeDeviceInstanceInfoProvider s_instance_provider;  // NOLINT

bool setup_commissioning() {
  if (!s_data_provider.load())
    return false;
  esp_matter::set_custom_commissionable_data_provider(&s_data_provider);
  esp_matter::set_custom_device_instance_info_provider(&s_instance_provider);
  return true;
}

// Draws two rows of modules per line with half blocks. The colors are set explicitly, because a QR code has to be dark
// on light, and the colors of the terminal are unknown.
static void draw_qr_code_lines(esp_qrcode_handle_t qr_code) {
  constexpr int BORDER = 4;
  constexpr const char *const BLOCKS[] = {" ", "\u2580", "\u2584", "\u2588"};
  constexpr size_t MAX_SIZE = 25;  // Version 2, more than a Matter code needs
  const int size = esp_qrcode_get_size(qr_code);
  if (size > static_cast<int>(MAX_SIZE))
    return;
  for (int y = -BORDER; y < size + BORDER; y += 2) {
    char line[(MAX_SIZE + 2 * BORDER) * 3 + 1];
    size_t length = 0;
    for (int x = -BORDER; x < size + BORDER; x++) {
      // Coordinates outside of the code are light
      const char *block =
          BLOCKS[esp_qrcode_get_module(qr_code, x, y) | (esp_qrcode_get_module(qr_code, x, y + 1) << 1)];
      const size_t block_length = strlen(block);
      memcpy(line + length, block, block_length);
      length += block_length;
    }
    line[length] = '\0';
    ESP_LOGCONFIG(TAG, "  \033[0;30;47m%s\033[0m", line);
  }
}

void dump_commissioning_config(bool draw_qr_code) {
  chip::PayloadContents payload;
  payload.vendorID = CHIP_DEVICE_CONFIG_DEVICE_VENDOR_ID;
  payload.productID = CHIP_DEVICE_CONFIG_DEVICE_PRODUCT_ID;
  payload.commissioningFlow = chip::CommissioningFlow::kStandard;
#ifdef USE_MATTER_BLUETOOTH
  payload.rendezvousInformation.SetValue(chip::RendezvousInformationFlags(chip::RendezvousInformationFlag::kBLE,
                                                                          chip::RendezvousInformationFlag::kOnNetwork));
#else
  payload.rendezvousInformation.SetValue(chip::RendezvousInformationFlag::kOnNetwork);
#endif
  payload.discriminator.SetLongValue(s_data_provider.data().discriminator);
  payload.setUpPINCode = s_data_provider.data().passcode;

  char manual_code[chip::kManualSetupLongCodeCharLength + 1] = {};
  chip::MutableCharSpan manual_code_span(manual_code);
  if (chip::ManualSetupPayloadGenerator(payload).payloadDecimalStringRepresentation(manual_code_span) ==
      CHIP_NO_ERROR) {
    ESP_LOGCONFIG(TAG, "  Pairing code: %.4s-%.3s-%.4s", manual_code, manual_code + 4, manual_code + 7);
  }

  char qr_code[chip::QRCodeBasicSetupPayloadGenerator::kMaxQRCodeBase38RepresentationLength + 1] = {};
  chip::MutableCharSpan qr_code_span(qr_code);
  if (chip::QRCodeBasicSetupPayloadGenerator(payload).payloadBase38Representation(qr_code_span) == CHIP_NO_ERROR) {
    ESP_LOGCONFIG(TAG,
                  "  QR code: %s\n"
                  "    https://project-chip.github.io/connectedhomeip/qrcode.html?data=%s",
                  qr_code, qr_code);
    if (draw_qr_code) {
      ESP_LOGCONFIG(TAG, "  Scan this code with your phone to add the device, or open the link if it is hard to read:");
      esp_qrcode_config_t config = ESP_QRCODE_CONFIG_DEFAULT();
      config.display_func = draw_qr_code_lines;
      config.max_qrcode_version = 2;
      if (esp_qrcode_generate(&config, qr_code) != ESP_OK) {
        ESP_LOGW(TAG, "  Failed to draw the QR code");
      }
    }
  }
}

}  // namespace esphome::matter
#endif
