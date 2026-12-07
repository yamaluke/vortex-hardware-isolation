#include <vx_spawn2.h>
#include <vx_intrinsics.h>
#include <vx_barrier.h>
#include "common.h"

static constexpr uint32_t kStartBarrierId = 1;
static constexpr uint32_t kFinishBarrierId = 2;

// Give the normal core's vector load stream a head start.  The experiment
// deliberately uses an L2 with one bank and two MSHRs (see Makefile), so the
// secure miss below must wait for an entry while these unique lines are live.
#define HEAD_START \
  __asm__ volatile ("nop; nop; nop; nop; nop; nop; nop; nop;" ::: "memory")

__kernel void kernel_main(kernel_arg_t* __UNIFORM__ arg) {
  const bool normal_world = blockIdx.x == 0;
  const uint32_t tid = threadIdx.x;
  vortex::gbarrier start(kStartBarrierId);
  vortex::gbarrier finish(kFinishBarrierId);
  auto samples = reinterpret_cast<volatile uint64_t*>(arg->samples_addr);
  volatile uint32_t sink = 0;

  for (uint32_t trial = 0; trial < MSHR_CT_TOTAL_TRIALS; ++trial) {
    // Only lane zero enters the global barrier.  SIMT reconvergence holds the
    // other lanes at this branch until that lane returns, so the following
    // vector load has a common two-CTA starting point.
    if (tid == 0) {
      start.arrive_and_wait();
    }

    if (normal_world && trial >= MSHR_CT_QUIET_TRIALS) {
      // Every lane accesses a different cache line.  These are never reused,
      // ensuring that each request is a fresh L2 miss rather than an MSHR
      // merge or a private-L1 hit.
      const uint32_t stream = trial - MSHR_CT_QUIET_TRIALS;
      for (uint32_t miss = 0; miss < MSHR_CT_MISSES_PER_THREAD; ++miss) {
        const uint64_t index = (uint64_t(stream) * MSHR_CT_ATTACK_THREADS
                              + tid) * MSHR_CT_MISSES_PER_THREAD + miss;
        auto line = reinterpret_cast<const volatile uint32_t*>(
            arg->attacker_addr + index * VX_CFG_L2_LINE_SIZE);
        sink ^= *line;
      }
    } else if (!normal_world && tid == 0) {
      HEAD_START;
      auto line = reinterpret_cast<const volatile uint32_t*>(
          arg->victim_addr + uint64_t(trial) * VX_CFG_L2_LINE_SIZE);
      const uint64_t begin = vx_rdcycle_sync();
      sink ^= *line;
      const uint64_t end = vx_rdcycle_sync();
      samples[trial] = end - begin;
    }

    if (tid == 0) {
      finish.arrive_and_wait();
    }
  }

  if (tid == 0) {
    samples[normal_world ? MSHR_CT_DIAG_NORMAL_CORE : MSHR_CT_DIAG_SECURE_CORE]
        = vx_core_id() | (uint64_t(sink) << 32);
  }
}
