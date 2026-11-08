#include <unity.h>

#include "domain/sht30_decode.h"
#include "domain/wind_peak.h"

void test_wind_peak_comes_from_the_shortest_interval()
{
  // 3 clicks of 2 cm in 100 ms.
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.6, windsensor::peakSpeed(100, 0.02));
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, windsensor::peakSpeed(windsensor::kNoPeakInterval, 0.02));
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, windsensor::peakSpeed(0, 0.02));
}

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
