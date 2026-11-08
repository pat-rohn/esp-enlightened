#include <unity.h>

#include "domain/wind_peak.h"

void test_wind_peak_comes_from_the_shortest_interval()
{
  // 3 clicks of 2 cm in 100 ms.
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.6, windsensor::peakSpeed(100, 0.02));
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, windsensor::peakSpeed(windsensor::kNoPeakInterval, 0.02));
  TEST_ASSERT_DOUBLE_WITHIN(0.0001, 0.0, windsensor::peakSpeed(0, 0.02));
}
