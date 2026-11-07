#include <unity.h>
#include "domain/retry_backoff.h"

void test_backoff_is_ready_before_any_failure()
{
  timing::RetryBackoff backoff(1000, 10000);
  TEST_ASSERT_TRUE(backoff.ready(0));
  TEST_ASSERT_TRUE(backoff.ready(12345));
  TEST_ASSERT_EQUAL_UINT32(0, backoff.failures());
}

void test_backoff_doubles_up_to_the_cap()
{
  timing::RetryBackoff backoff(1000, 10000);
  const uint32_t expected[] = {1000, 2000, 4000, 8000, 10000, 10000};
  for (uint32_t delay : expected)
  {
    backoff.fail(0);
    TEST_ASSERT_EQUAL_UINT32(delay, backoff.delayMs());
  }
  TEST_ASSERT_EQUAL_UINT32(6, backoff.failures());
}

void test_backoff_waits_the_delay_after_a_failure()
{
  timing::RetryBackoff backoff(1000, 10000);
  backoff.fail(500);
  TEST_ASSERT_FALSE(backoff.ready(500));
  TEST_ASSERT_FALSE(backoff.ready(1499));
  TEST_ASSERT_TRUE(backoff.ready(1500));
}

void test_backoff_success_starts_over()
{
  timing::RetryBackoff backoff(1000, 10000);
  backoff.fail(0);
  backoff.fail(0);
  backoff.succeed();
  TEST_ASSERT_TRUE(backoff.ready(0));
  TEST_ASSERT_EQUAL_UINT32(0, backoff.failures());
  backoff.fail(0);
  TEST_ASSERT_EQUAL_UINT32(1000, backoff.delayMs());
}

void test_backoff_survives_millis_rollover()
{
  timing::RetryBackoff backoff(1000, 10000);
  backoff.fail(0xFFFFFF00U);
  TEST_ASSERT_FALSE(backoff.ready(0xFFFFFFFFU));
  TEST_ASSERT_FALSE(backoff.ready(0x000002E7U));
  TEST_ASSERT_TRUE(backoff.ready(0x000002E8U));
}

void test_backoff_cap_below_the_minimum_uses_the_minimum()
{
  timing::RetryBackoff backoff(5000, 1000);
  backoff.fail(0);
  backoff.fail(0);
  TEST_ASSERT_EQUAL_UINT32(5000, backoff.delayMs());
}
