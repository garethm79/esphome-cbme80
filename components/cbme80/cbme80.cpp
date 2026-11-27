#include "cbme80.h"

#include <cctype>
#include <cmath>
#include <cstdlib>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace cbme80 {

static const char *const TAG = "cbme80";

static const uint8_t STX = 0x02;
static const uint8_t ETX = 0x03;
// A signal profile block is about 1.5 kB; anything much larger means framing was lost.
static const size_t MAX_BLOCK_SIZE = 4096;

static const char *const UNKNOWN = "Unknown";

// Status bit names, d0..d10 (User's Guide section 5.7.4). d14 is reported by the alarm sensor.
static const char *const STATUS_BIT_NAMES[] = {
    "Low laser power",                 // d0
    "Faulty laser current",            // d1
    "Faulty laser temperature",        // d2
    "Abnormal operating temperature",  // d3
    "Faulty reference voltage",        // d4
    "Abnormal supply voltage",         // d5
    "Faulty laser high voltage",       // d6
    "Faulty receiver high voltage",    // d7
    "Abnormal receiver sensitivity",   // d8
    "Solar shutter on",                // d9
    "EEPROM checksum error",           // d10
};
static const size_t NUM_STATUS_BITS = sizeof(STATUS_BIT_NAMES) / sizeof(STATUS_BIT_NAMES[0]);

// Split on spaces, dropping empty tokens (lines may start with a space, e.g. " CBM1").
static std::vector<std::string> split_tokens(const std::string &line) {
  std::vector<std::string> tokens;
  size_t start = 0;
  while (start < line.size()) {
    while (start < line.size() && line[start] == ' ')
      start++;
    size_t end = start;
    while (end < line.size() && line[end] != ' ')
      end++;
    if (end > start)
      tokens.push_back(line.substr(start, end - start));
    start = end;
  }
  return tokens;
}

// Plain decimal field such as "01070". Anything else (e.g. "/////") is no detection or invalid.
static float parse_decimal(const std::string &tok) {
  if (tok.empty())
    return NAN;
  for (char c : tok) {
    if (!std::isdigit(static_cast<unsigned char>(c)))
      return NAN;
  }
  return static_cast<float>(std::strtol(tok.c_str(), nullptr, 10));
}

// Cloud amount in oktas, e.g. "3/8" -> 3, "9/8" (vertical visibility) -> 9. "///" -> invalid.
static float parse_oktas(const std::string &tok) {
  if (tok.empty() || !std::isdigit(static_cast<unsigned char>(tok[0])))
    return NAN;
  if (tok.size() > 1 && tok[1] != '/')
    return NAN;
  return static_cast<float>(tok[0] - '0');
}

static bool is_acronym(const std::string &tok) {
  return !tok.empty() && std::isalpha(static_cast<unsigned char>(tok[0]));
}

static void publish(sensor::Sensor *s, float value) {
  if (s != nullptr)
    s->publish_state(value);
}

// 9/8 means the sky is obscured (vertical visibility), not a ninth okta. Publish it as 8 so
// amounts stay on a 0-8 scale; sky condition reports "Obscured" from the raw value.
static void publish_oktas(sensor::Sensor *s, float value) { publish(s, value > 8.5f ? 8.0f : value); }

static void publish(binary_sensor::BinarySensor *s, bool value) {
  if (s != nullptr)
    s->publish_state(value);
}

static void publish(text_sensor::TextSensor *s, const std::string &value) {
  if (s != nullptr)
    s->publish_state(value);
}

std::string CBME80Component::describe_faults(uint16_t status) {
  std::string out;
  for (size_t bit = 0; bit < NUM_STATUS_BITS; bit++) {
    if (status & (1 << bit)) {
      if (!out.empty())
        out += ", ";
      out += STATUS_BIT_NAMES[bit];
    }
  }
  return out.empty() ? "None" : out;
}

// Bits that indicate a warning. The solar shutter is normal operation when the sun is overhead,
// and it also raises low laser power (d0) and receiver sensitivity (d8), so those are ignored
// while it is on. The alarm bit has its own sensor.
uint16_t CBME80Component::warning_bits(uint16_t status) {
  uint16_t bits = status & ((1 << NUM_STATUS_BITS) - 1) & ~STATUS_SOLAR_SHUTTER;
  if (status & STATUS_SOLAR_SHUTTER)
    bits &= ~(STATUS_LOW_LASER_POWER | STATUS_RECEIVER_SENSITIVITY);
  return bits;
}

// METAR-style sky cover from total oktas.
const char *CBME80Component::sky_condition(float total_amount, bool obscured) {
  if (obscured)
    return "Obscured";
  if (std::isnan(total_amount))
    return UNKNOWN;
  if (total_amount < 0.5f)
    return "Clear";
  if (total_amount < 2.5f)
    return "Few";
  if (total_amount < 4.5f)
    return "Scattered";
  if (total_amount < 7.5f)
    return "Broken";
  if (total_amount < 8.5f)
    return "Overcast";
  return "Obscured";  // 9/8
}

void CBME80Component::setup() { this->set_online_(false); }

void CBME80Component::loop() {
  uint8_t b;
  while (this->available() && this->read_byte(&b))
    this->handle_byte_(b);

  if (this->online_ && millis() - this->last_telegram_ms_ > this->timeout_ms_) {
    ESP_LOGW(TAG, "No valid telegram for %u s, marking ceilometer offline", (unsigned) (this->timeout_ms_ / 1000));
    this->set_online_(false);
    this->invalidate_all_();
  }
}

void CBME80Component::set_online_(bool online) {
  this->online_ = online;
  publish(this->online_bs_, online);
}

void CBME80Component::invalidate_all_() {
  this->alarm_ = false;
  this->vv_ = NAN;
  this->total_amount_val_ = NAN;
  for (size_t i = 0; i < NUM_CLOUDS; i++) {
    publish(this->cloud_height_[i], NAN);
    publish(this->cloud_depth_[i], NAN);
  }
  for (size_t i = 0; i < NUM_LAYERS; i++) {
    this->layer_amount_val_[i] = NAN;
    this->layer_height_val_[i] = NAN;
    publish(this->layer_height_[i], NAN);
    publish(this->layer_amount_[i], NAN);
  }
  publish(this->vertical_visibility_, NAN);
  publish(this->measuring_range_, NAN);
  publish(this->total_amount_, NAN);
  publish(this->cloud_ceiling_, NAN);
  publish(this->status_, UNKNOWN);
  publish(this->faults_, UNKNOWN);
  publish(this->sky_condition_, UNKNOWN);
}

void CBME80Component::handle_byte_(uint8_t b) {
  switch (this->state_) {
    case State::WAIT_STX:
      if (b == STX) {
        this->block_.clear();
        this->lrc_ = 0;  // STX is not part of the checksum
        this->state_ = State::IN_BLOCK;
      }
      break;

    case State::IN_BLOCK:
      if (b == STX) {
        ESP_LOGW(TAG, "STX inside telegram, discarding %u bytes", (unsigned) this->block_.size());
        this->block_.clear();
        this->lrc_ = 0;
        break;
      }
      this->lrc_ ^= b;  // everything after STX up to and including ETX
      if (b == ETX) {
        this->state_ = State::WAIT_LRC;
      } else if (this->block_.size() >= MAX_BLOCK_SIZE) {
        ESP_LOGW(TAG, "Telegram too long without ETX, discarding");
        this->state_ = State::WAIT_STX;
      } else {
        this->block_.push_back(static_cast<char>(b));
      }
      break;

    case State::WAIT_LRC:
      // The LRC can be any byte value, including STX or LF, so it is consumed here unconditionally.
      if (!this->check_lrc_ || b == this->lrc_) {
        this->process_block_();
      } else {
        ESP_LOGW(TAG, "LRC mismatch (got 0x%02X, calculated 0x%02X), telegram ignored", b, this->lrc_);
      }
      this->state_ = State::WAIT_STX;
      break;
  }
}

void CBME80Component::process_block_() {
  this->last_telegram_ms_ = millis();
  if (!this->online_) {
    ESP_LOGI(TAG, "Receiving telegrams, ceilometer online");
    this->set_online_(true);
  }

  std::vector<uint16_t> profile;
  size_t profile_rows = 0;
  bool got_datablock2 = false;

  size_t start = 0;
  while (start <= this->block_.size()) {
    size_t end = this->block_.find('\n', start);
    if (end == std::string::npos)
      end = this->block_.size();
    std::string line = this->block_.substr(start, end - start);
    start = end + 1;

    // Strip CR and stray control characters.
    std::string clean;
    clean.reserve(line.size());
    for (char c : line) {
      if (static_cast<unsigned char>(c) >= 0x20)
        clean.push_back(c);
    }

    auto tokens = split_tokens(clean);
    if (tokens.empty())
      continue;

    if (tokens[0] == "CBM1") {
      ESP_LOGD(TAG, "Datablock 1: %s", clean.c_str());
      this->parse_datablock1_(tokens);
    } else if (tokens.size() == NUM_LAYERS + 1 && tokens[0].find(':') != std::string::npos) {
      ESP_LOGD(TAG, "Datablock 2: %s", clean.c_str());
      this->parse_datablock2_(tokens);
      got_datablock2 = true;
    } else if (this->parse_profile_row_(tokens, profile)) {
      profile_rows++;
    } else {
      ESP_LOGW(TAG, "Unrecognised line: '%s'", clean.c_str());
    }
  }

  if (got_datablock2)
    this->publish_derived_();

  if (profile_rows == 0)
    return;
  if (profile_rows != PROFILE_ROWS) {
    ESP_LOGW(TAG, "Signal profile had %u rows, expected %u; ignored", (unsigned) profile_rows,
             (unsigned) PROFILE_ROWS);
    return;
  }

  std::string json;
  json.reserve(profile.size() * 5 + 2);
  json.push_back('[');
  for (size_t i = 0; i < profile.size(); i++) {
    if (i > 0)
      json.push_back(',');
    json += std::to_string(profile[i]);
  }
  json.push_back(']');

  ESP_LOGD(TAG, "Signal profile received (%u values)", (unsigned) profile.size());
  this->signal_profile_callback_.call(json);
}

// IIIII SSSS HHHHH1 TTTTT1 HHHHH2 TTTTT2 HHHHH3 TTTTT3 VVVVV RRRRR
void CBME80Component::parse_datablock1_(const std::vector<std::string> &t) {
  if (t.size() < 10) {
    ESP_LOGW(TAG, "Datablock 1 has %u fields, expected 10", (unsigned) t.size());
    return;
  }

  publish(this->status_, t[1]);
  char *end = nullptr;
  long status = std::strtol(t[1].c_str(), &end, 16);
  if (t[1].size() == 4 && end != nullptr && *end == '\0') {
    auto sw = static_cast<uint16_t>(status);
    this->alarm_ = (sw & STATUS_ALARM) != 0;
    publish(this->alarm_bs_, this->alarm_);
    publish(this->warning_bs_, warning_bits(sw) != 0);
    publish(this->solar_shutter_bs_, (sw & STATUS_SOLAR_SHUTTER) != 0);
    publish(this->faults_, describe_faults(sw));
    if (this->alarm_)
      ESP_LOGW(TAG, "Ceilometer alarm (status %s): %s", t[1].c_str(), describe_faults(sw).c_str());
  } else {
    // Can't tell whether the measurements are trustworthy, so treat it like an alarm.
    ESP_LOGW(TAG, "Unreadable status word '%s'", t[1].c_str());
    this->alarm_ = true;
    publish(this->faults_, UNKNOWN);
  }

  // During an alarm the ceilometer may send zeros instead of slashes (section 5.7.1).
  for (size_t i = 0; i < NUM_CLOUDS; i++) {
    publish(this->cloud_height_[i], this->alarm_ ? NAN : parse_decimal(t[2 + i * 2]));
    publish(this->cloud_depth_[i], this->alarm_ ? NAN : parse_decimal(t[3 + i * 2]));
  }
  this->vv_ = this->alarm_ ? NAN : parse_decimal(t[8]);
  publish(this->vertical_visibility_, this->vv_);
  publish(this->measuring_range_, parse_decimal(t[9]));
}

// OOO1:LLLLL1 OOO2:LLLLL2 OOO3:LLLLL3 OOO4:LLLLL4 TTTc
void CBME80Component::parse_datablock2_(const std::vector<std::string> &t) {
  bool acronyms = is_acronym(t[NUM_LAYERS]);
  for (size_t i = 0; i < NUM_LAYERS; i++) {
    float amount = NAN, height = NAN;
    size_t colon = t[i].find(':');
    if (colon != std::string::npos) {
      std::string amount_tok = t[i].substr(0, colon);
      acronyms |= is_acronym(amount_tok);
      amount = parse_oktas(amount_tok);
      height = parse_decimal(t[i].substr(colon + 1));
    }
    if (this->alarm_)
      amount = height = NAN;
    this->layer_amount_val_[i] = amount;
    this->layer_height_val_[i] = height;
    publish_oktas(this->layer_amount_[i], amount);
    publish(this->layer_height_[i], height);
  }
  this->total_amount_val_ = this->alarm_ ? NAN : parse_oktas(t[NUM_LAYERS]);
  publish_oktas(this->total_amount_, this->total_amount_val_);

  if (acronyms && !this->warned_acronyms_) {
    ESP_LOGW(TAG, "Cloud amounts are reported as acronyms (CLR/FEW/...); set reportType=1 on the "
                  "ceilometer to get oktas");
    this->warned_acronyms_ = true;
  }
}

// Cloud ceiling: vertical visibility when the sky is obscured, otherwise the lowest layer
// that is broken or overcast (5 oktas or more; a 9/8 layer's height is the vertical
// visibility). Unknown when there is no ceiling.
void CBME80Component::publish_derived_() {
  bool obscured = !std::isnan(this->vv_) || this->total_amount_val_ > 8.5f;
  float ceiling = this->vv_;
  for (size_t i = 0; i < NUM_LAYERS && std::isnan(this->vv_); i++) {
    float amount = this->layer_amount_val_[i];
    float height = this->layer_height_val_[i];
    if (std::isnan(amount) || amount < 4.5f)
      continue;
    if (amount > 8.5f)
      obscured = true;
    if (!std::isnan(height) && (std::isnan(ceiling) || height < ceiling))
      ceiling = height;
  }

  publish(this->cloud_ceiling_, ceiling);
  publish(this->sky_condition_,
          this->alarm_ ? std::string(UNKNOWN) : std::string(sky_condition(this->total_amount_val_, obscured)));
}

// 20 hex values (000-FFF) per row.
bool CBME80Component::parse_profile_row_(const std::vector<std::string> &t, std::vector<uint16_t> &out) {
  if (t.size() != PROFILE_COLS)
    return false;
  uint16_t row[PROFILE_COLS];
  for (size_t i = 0; i < PROFILE_COLS; i++) {
    if (t[i].size() != 3)
      return false;
    char *end = nullptr;
    long v = std::strtol(t[i].c_str(), &end, 16);
    if (end == nullptr || *end != '\0')
      return false;
    row[i] = static_cast<uint16_t>(v);
  }
  out.insert(out.end(), row, row + PROFILE_COLS);
  return true;
}

void CBME80Component::dump_config() {
  ESP_LOGCONFIG(TAG, "CBME80 ceilometer:");
  ESP_LOGCONFIG(TAG, "  Check LRC: %s", YESNO(this->check_lrc_));
  ESP_LOGCONFIG(TAG, "  Timeout: %u s", (unsigned) (this->timeout_ms_ / 1000));
  for (size_t i = 0; i < NUM_CLOUDS; i++) {
    LOG_SENSOR("  ", "Cloud height", this->cloud_height_[i]);
    LOG_SENSOR("  ", "Cloud depth", this->cloud_depth_[i]);
  }
  for (size_t i = 0; i < NUM_LAYERS; i++) {
    LOG_SENSOR("  ", "Layer height", this->layer_height_[i]);
    LOG_SENSOR("  ", "Layer amount", this->layer_amount_[i]);
  }
  LOG_SENSOR("  ", "Vertical visibility", this->vertical_visibility_);
  LOG_SENSOR("  ", "Measuring range", this->measuring_range_);
  LOG_SENSOR("  ", "Total amount", this->total_amount_);
  LOG_SENSOR("  ", "Cloud ceiling", this->cloud_ceiling_);
  LOG_TEXT_SENSOR("  ", "Status", this->status_);
  LOG_TEXT_SENSOR("  ", "Faults", this->faults_);
  LOG_TEXT_SENSOR("  ", "Sky condition", this->sky_condition_);
  LOG_BINARY_SENSOR("  ", "Alarm", this->alarm_bs_);
  LOG_BINARY_SENSOR("  ", "Warning", this->warning_bs_);
  LOG_BINARY_SENSOR("  ", "Solar shutter", this->solar_shutter_bs_);
  LOG_BINARY_SENSOR("  ", "Online", this->online_bs_);
}

}  // namespace cbme80
}  // namespace esphome
