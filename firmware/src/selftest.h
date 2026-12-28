#ifndef SELFTEST_H
#define SELFTEST_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { TEST_PASS, TEST_FAIL } test_result_t;

typedef struct {
    test_result_t result;
    char note[48]; /* measured value or reason, no line breaks */
} test_report_t;

typedef struct {
    const char *name;
    void (*run)(test_report_t *report);
} test_case_t;

/* All tests that need no operator and no test equipment. */
const test_case_t *selftest_cases(uint32_t *count);

/* Runs everything and prints one line per test plus a summary:
     TEST <name> PASS|FAIL <note>
     RESULT PASS|FAIL <failed>/<total>
   Returns true if all passed. tools/factory_test.py reads this format. */
bool selftest_run(void);

/* Checks for solder bridges between unconnected pins; exposed for testing. */
uint32_t selftest_bridges(uint32_t *first_pin);

#endif
