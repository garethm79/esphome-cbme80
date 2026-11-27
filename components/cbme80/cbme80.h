#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/uart/uart.h"

namespace esphome {
namespace cbme80 {

static const size_t NUM_CLOUDS = 3;
static const size_t NUM_LAYERS = 4;
static const size_t PROFILE_ROWS = 18;
static const size_t PROFILE_COLS = 20;

// Status word bits (User's Guide section 5.7.4).
static const uint16_t STATUS_LOW_LASER_POWER = 1 << 0;
static const uint16_t STATUS_RECEIVER_SENSITIVITY = 1 << 8;
static const uint16_t STATUS_SOLAR_SHUTTER = 1 << 9;
static const uint16_t STATUS_ALARM = 1 << 14;

// Reads Message Format 2 (Graphic Format) telegrams from an Eliasson CBME80
// ceilometer. See section 5.6.4 of the CBME80 User's Guide. Each telegram is
// framed as <STX> ... <ETX><LRC>:
//   <STX><CR><LF> DATABLOCK 1<CR><LF>DATABLOCK 2<CR><LF><ETX><LRC>
//   <STX><CR><LF>SIGNAL PROFILE BLOCK<ETX><LRC>
class CBME80Component : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_check_lrc(bool check) { this->check_lrc_ = check; }
  void set_timeout(uint32_t timeout_ms) { this->timeout_ms_ = timeout_ms; }

  void set_cloud_height_sensor(size_t i, sensor::Sensor *s) { this->cloud_height_[i] = s; }
  void set_cloud_depth_sensor(size_t i, sensor::Sensor *s) { this->cloud_depth_[i] = s; }
  void set_layer_height_sensor(size_t i, sensor::Sensor *s) { this->layer_height_[i] = s; }
  void set_layer_amount_sensor(size_t i, sensor::Sensor *s) { this->layer_amount_[i] = s; }
  void set_vertical_visibility_sensor(sensor::Sensor *s) { this->vertical_visibility_ = s; }
  void set_measuring_range_sensor(sensor::Sensor *s) { this->measuring_range_ = s; }
  void set_total_amount_sensor(sensor::Sensor *s) { this->total_amount_ = s; }
  void set_cloud_ceiling_sensor(sensor::Sensor *s) { this->cloud_ceiling_ = s; }

  void set_status_text_sensor(text_sensor::TextSensor *s) { this->status_ = s; }
  void set_faults_text_sensor(text_sensor::TextSensor *s) { this->faults_ = s; }
  void set_sky_condition_text_sensor(text_sensor::TextSensor *s) { this->sky_condition_ = s; }

  void set_alarm_binary_sensor(binary_sensor::BinarySensor *s) { this->alarm_bs_ = s; }
  void set_warning_binary_sensor(binary_sensor::BinarySensor *s) { this->warning_bs_ = s; }
  void set_solar_shutter_binary_sensor(binary_sensor::BinarySensor *s) { this->solar_shutter_bs_ = s; }
  void set_online_binary_sensor(binary_sensor::BinarySensor *s) { this->online_bs_ = s; }

  // Called with the 360 signal values as a JSON array string, e.g. "[0,0,57,...]".
  void add_on_signal_profile_callback(std::function<void(const std::string &)> &&callback) {
    this->signal_profile_callback_.add(std::move(callback));
  }

  // Exposed for testing.
  static std::string describe_faults(uint16_t status);
  static uint16_t warning_bits(uint16_t status);
  static const char *sky_condition(float total_amount, bool obscured);

 protected:
  enum class State : uint8_t { WAIT_STX, IN_BLOCK, WAIT_LRC };

  void handle_byte_(uint8_t b);
  void process_block_();
  void parse_datablock1_(const std::vector<std::string> &tokens);
  void parse_datablock2_(const std::vector<std::string> &tokens);
  bool parse_profile_row_(const std::vector<std::string> &tokens, std::vector<uint16_t> &out);
  void publish_derived_();
  void set_online_(bool online);
  void invalidate_all_();

  State state_{State::WAIT_STX};
  std::string block_;
  uint8_t lrc_{0};
  bool check_lrc_{true};
  bool warned_acronyms_{false};

  uint32_t timeout_ms_{300000};
  uint32_t last_telegram_ms_{0};
  bool online_{false};

  // Values from the most recent telegram, used for alarm gating and derived sensors.
  bool alarm_{false};
  float vv_{NAN};
  float layer_amount_val_[NUM_LAYERS]{NAN, NAN, NAN, NAN};
  float layer_height_val_[NUM_LAYERS]{NAN, NAN, NAN, NAN};
  float total_amount_val_{NAN};

  sensor::Sensor *cloud_height_[NUM_CLOUDS]{};
  sensor::Sensor *cloud_depth_[NUM_CLOUDS]{};
  sensor::Sensor *layer_height_[NUM_LAYERS]{};
  sensor::Sensor *layer_amount_[NUM_LAYERS]{};
  sensor::Sensor *vertical_visibility_{nullptr};
  sensor::Sensor *measuring_range_{nullptr};
  sensor::Sensor *total_amount_{nullptr};
  sensor::Sensor *cloud_ceiling_{nullptr};

  text_sensor::TextSensor *status_{nullptr};
  text_sensor::TextSensor *faults_{nullptr};
  text_sensor::TextSensor *sky_condition_{nullptr};

  binary_sensor::BinarySensor *alarm_bs_{nullptr};
  binary_sensor::BinarySensor *warning_bs_{nullptr};
  binary_sensor::BinarySensor *solar_shutter_bs_{nullptr};
  binary_sensor::BinarySensor *online_bs_{nullptr};

  CallbackManager<void(const std::string &)> signal_profile_callback_;
};

class SignalProfileTrigger : public Trigger<std::string> {
 public:
  explicit SignalProfileTrigger(CBME80Component *parent) {
    parent->add_on_signal_profile_callback([this](const std::string &profile) { this->trigger(profile); });
  }
};

}  // namespace cbme80
}  // namespace esphome
