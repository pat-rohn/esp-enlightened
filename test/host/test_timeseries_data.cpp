#include <unity.h>
#include "timeseries_data.h"

void test_series_keeps_readings_in_order()
{
  timeseries::CTimeseriesData data("co2");
  data.addValue(400, "t1");
  data.addValue(410, "t2");
  TEST_ASSERT_EQUAL_UINT32(2, data.m_DataSeries.size());
  TEST_ASSERT_EQUAL_STRING("t1", data.m_DataSeries.front().Timestamp.c_str());
  TEST_ASSERT_EQUAL_STRING("t2", data.m_DataSeries.back().Timestamp.c_str());
}

void test_series_skips_readings_without_a_timestamp()
{
  timeseries::CTimeseriesData data("co2");
  data.addValue(400, "");
  TEST_ASSERT_EQUAL_UINT32(0, data.m_DataSeries.size());
}

void test_full_series_drops_the_oldest_reading()
{
  timeseries::CTimeseriesData data("co2");
  const size_t max = timeseries::CTimeseriesData::kMaxPoints;
  for (size_t i = 0; i < max + 5; i++)
  {
    data.addValue(static_cast<double>(i), String(std::to_string(i)));
  }
  TEST_ASSERT_EQUAL_UINT32(max, data.m_DataSeries.size());
  TEST_ASSERT_EQUAL_DOUBLE(5.0, data.m_DataSeries.front().Value);
  TEST_ASSERT_EQUAL_DOUBLE(static_cast<double>(max + 4), data.m_DataSeries.back().Value);
}
