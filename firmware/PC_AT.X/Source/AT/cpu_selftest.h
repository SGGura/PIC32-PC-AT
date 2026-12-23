#ifndef CPU_SELFTEST_H
#define CPU_SELFTEST_H

#include <stdint.h>

/* Runs tiny 286 snippets; returns number of failed cases (0 = OK). */
int AT_CpuSelfTest(void);

#endif
