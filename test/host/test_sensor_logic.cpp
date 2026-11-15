#include <unity.h>

#include "Arduino.h"
#include "readings.h"

#include "domain/co2_calibration.h"
#include "domain/sht30_decode.h"
#include "domain/wind_peak.h"
#include "domain/mhz19_reading.h"
#include "ha_metric.h"

void test_sht30_decodes_a_measurement()
{
  // CRC 0x92 for 0xBEEF is the datasheet's own example.
  const uint8_t humidityPart[2] = {0x80, 0x00};
  const uint8_t data[6] = {0xBE, 0xEF, 0x92, 0x80, 0x00, sht30::crc8(humidityPart, 2)};
  double temperature = 0.0;
  double humidity = 0.0;
  TEST_ASSERT_EQUAL_HEX8(0x92, sht30::crc8(data, 2));
  TEST_ASSERT_TRUE(sht30::decode(data, temperature, humidity));
  TEST_ASSERT_DOUBLE_WITHIN(0.01, 85.52, temperature);
  TEST_ASSERT_DOUBLE_WITHIN(0.01, 50.0, humidity);
}

void test_sht30_refuses_a_bad_crc()
{
  const uint8_t humidityPart[2] = {0x80, 0x00};
  uint8_t data[6] = {0xBE, 0xEF, 0x92, 0x80, 0x00, sht30::crc8(humidityPart, 2)};
  double temperature = 0.0;
  double humidity = 0.0;
  TEST_ASSERT_TRUE(sht30::decode(data, temperature, humidity));
  data[0] ^= 0x01;
  TEST_ASSERT_FALSE(sht30::decode(data, temperature, humidity));
  data[0] ^= 0x01;
  data[4] ^= 0x01;
  TEST_ASSERT_FALSE(sht30::decode(data, temperature, humidity));
  // All ones is what a failed read gives.
  const uint8_t failed[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  TEST_ASSERT_FALSE(sht30::decode(failed, temperature, humidity));
}

void test_wind_peak_comes_from_the_shortest_interval()
{
  // 3 clicks of 2 cm in 100 ms.
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.6, windsensor::peakSpeed(100, 0.02));
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, windsensor::peakSpeed(windsensor::kNoPeakInterval, 0.02));
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, windsensor::peakSpeed(0, 0.02));
}

void test_co2_replug_waits_for_the_sensor_to_settle()
{
  Co2Calibration calibration;
  TEST_ASSERT_FALSE(calibration.isFound());
  calibration.sensorFound(true, 1000);
  TEST_ASSERT_TRUE(calibration.isFound());
  TEST_ASSERT_FALSE(calibration.replugDue(1000 + Co2Calibration::kSettleMs - 1));
  TEST_ASSERT_TRUE(calibration.replugDue(1000 + Co2Calibration::kSettleMs));
  TEST_ASSERT_TRUE(calibration.replugReading(450.0) == Co2Calibration::Decision::calibrate);
}

void test_co2_restart_does_not_calibrate()
{
  Co2Calibration calibration;
  calibration.sensorFound(false, 0);
  TEST_ASSERT_FALSE(calibration.replugDue(Co2Calibration::kSettleMs * 2));
  // An explicit request is still possible.
  TEST_ASSERT_TRUE(calibration.isSettled(Co2Calibration::kSettleMs * 2));
}

void test_co2_replug_skips_air_that_is_not_fresh()
{
  Co2Calibration calibration;
  calibration.sensorFound(true, 0);
  TEST_ASSERT_TRUE(calibration.replugReading(621.0) == Co2Calibration::Decision::skip);
  calibration.sensorFound(true, 0);
  TEST_ASSERT_TRUE(calibration.replugReading(620.0) == Co2Calibration::Decision::calibrate);
  // A sensor that drifted low is what this is for.
  calibration.sensorFound(true, 0);
  TEST_ASSERT_TRUE(calibration.replugReading(300.0) == Co2Calibration::Decision::calibrate);
  calibration.sensorFound(true, 0);
  TEST_ASSERT_TRUE(calibration.replugReading(0.0) == Co2Calibration::Decision::skip);
}

void test_co2_replug_decides_once()
{
  Co2Calibration calibration;
  calibration.sensorFound(true, 0);
  TEST_ASSERT_TRUE(calibration.replugDue(Co2Calibration::kSettleMs));
  calibration.replugReading(450.0);
  TEST_ASSERT_FALSE(calibration.replugDue(Co2Calibration::kSettleMs + 1));
}

void test_co2_reference_has_limits()
{
  TEST_ASSERT_FALSE(Co2Calibration::isValidReference(399));
  TEST_ASSERT_TRUE(Co2Calibration::isValidReference(400));
  TEST_ASSERT_TRUE(Co2Calibration::isValidReference(2000));
  TEST_ASSERT_FALSE(Co2Calibration::isValidReference(2001));
}

void test_co2_request_needs_a_ready_sensor()
{
  sensor::setCo2CalibrationState(sensor::Co2CalibrationState::settling);
  TEST_ASSERT_FALSE(sensor::requestCo2Calibration(420));
  TEST_ASSERT_EQUAL_INT(0, sensor::takeRequestedCo2Ppm());

  sensor::setCo2CalibrationState(sensor::Co2CalibrationState::ready);
  TEST_ASSERT_FALSE(sensor::requestCo2Calibration(399));
  TEST_ASSERT_TRUE(sensor::requestCo2Calibration(450));
  TEST_ASSERT_EQUAL_INT(450, sensor::takeRequestedCo2Ppm());
  TEST_ASSERT_EQUAL_INT(0, sensor::takeRequestedCo2Ppm());
  sensor::setCo2CalibrationState(sensor::Co2CalibrationState::none);
}

void test_mhz19_warm_up_values_are_not_measurements()
{
  TEST_ASSERT_TRUE(mhz19::isMeasurement(true, 756));
  TEST_ASSERT_TRUE(mhz19::isMeasurement(true, 9999));
  TEST_ASSERT_FALSE(mhz19::isMeasurement(true, 10000));
  TEST_ASSERT_FALSE(mhz19::isMeasurement(true, 0));
  TEST_ASSERT_FALSE(mhz19::isMeasurement(true, -1));
  TEST_ASSERT_FALSE(mhz19::isMeasurement(false, 756));
}

void test_rain_is_a_growing_total_in_mm_for_home_assistant()
{
  const ha_metric::Meta rain = ha_metric::metaFor("Rain");
  TEST_ASSERT_EQUAL_STRING("mm", rain.unit);
  TEST_ASSERT_EQUAL_STRING("precipitation", rain.deviceClass);
  TEST_ASSERT_EQUAL_STRING("total_increasing", rain.stateClass);
}

void test_other_metrics_stay_measurements()
{
  const ha_metric::Meta co2 = ha_metric::metaFor("CO2");
  TEST_ASSERT_EQUAL_STRING("ppm", co2.unit);
  TEST_ASSERT_EQUAL_STRING("measurement", co2.stateClass);
  TEST_ASSERT_EQUAL_STRING("temperature", ha_metric::metaFor("Temperature2").deviceClass);
  // Per-interval click counts have no unit or class in Home Assistant.
  const ha_metric::Meta clicks = ha_metric::metaFor("WaterClicks");
  TEST_ASSERT_NULL(clicks.unit);
  TEST_ASSERT_NULL(clicks.deviceClass);
  TEST_ASSERT_EQUAL_STRING("measurement", clicks.stateClass);
}
