#ifndef MSHR_CONTENTION_COMMON_H
#define MSHR_CONTENTION_COMMON_H

#include <stdint.h>

// Keep the experiment small enough to run quickly, but issue substantially
// more unique misses than the test configuration's two L2 MSHR entries.
#define MSHR_CT_QUIET_TRIALS 8u
#define MSHR_CT_ATTACK_TRIALS 8u
#define MSHR_CT_TOTAL_TRIALS (MSHR_CT_QUIET_TRIALS + MSHR_CT_ATTACK_TRIALS)
#define MSHR_CT_ATTACK_THREADS 4u
#define MSHR_CT_ATTACK_WARPS 4u
#define MSHR_CT_MISSES_PER_THREAD 4u
#define MSHR_CT_SAMPLES (MSHR_CT_TOTAL_TRIALS + 2u)
#define MSHR_CT_DIAG_NORMAL_CORE MSHR_CT_TOTAL_TRIALS
#define MSHR_CT_DIAG_SECURE_CORE (MSHR_CT_TOTAL_TRIALS + 1u)

typedef struct {
  uint64_t attacker_addr;
  uint64_t victim_addr;
  uint64_t samples_addr;
} kernel_arg_t;

#endif
