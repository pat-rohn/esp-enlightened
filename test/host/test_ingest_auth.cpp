#include <unity.h>
#include "domain/ingest_auth.h"

void test_no_ingest_token_sends_no_authorization()
{
    TEST_ASSERT_EQUAL_STRING("", ingest_auth::authorizationHeader("").c_str());
}

void test_ingest_token_is_sent_as_bearer()
{
    TEST_ASSERT_EQUAL_STRING("Bearer s3cret",
                             ingest_auth::authorizationHeader("s3cret").c_str());
}
