/* slack.h - how much slower than usual the machine may be: every wait in a test that is a deadline (not a fixed pause) is
 * multiplied by this. CHS_TEST_SLACK (a whole number, default 4; the E2E_SLACK of tests/e2e is read as the same thing when
 * CHS_TEST_SLACK is not set) - a loaded build machine can raise it, a deadline that is reached early costs nothing. */
#ifndef CHS_TEST_SLACK_H
#define CHS_TEST_SLACK_H
#include <stdlib.h>

static int chs_test_slack(void)
{
  static int v;
  if (!v) {
    const char *s = getenv("CHS_TEST_SLACK");
    if (!s || !*s) s = getenv("E2E_SLACK");
    v = s ? atoi(s) : 4;
    if (v < 1) v = 1;
  }
  return v;
}

#endif
