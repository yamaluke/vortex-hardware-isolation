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
  const uint32_t tid = vx_thread_id();
  const uint32_t wid = vx_warp_id();
  vortex::gbarrier start(kStartBarrierId);
  vortex::gbarrier finish(kFinishBarrierId);
  auto samples = reinterpret_cast<volatile uint64_t*>(arg->samples_addr);
  volatile uint32_t sink = 0;

  for (uint32_t trial = 0; trial < MSHR_CT_TOTAL_TRIALS; ++trial) {
    // One lane per active warp arrives.  Unlike the original single-warp
    // version, all four resident warps participate, so the global barrier's
    // per-core arrival count remains correct.
    if (tid == 0) {
      start.arrive_and_wait();
    }

    if (normal_world && trial >= MSHR_CT_QUIET_TRIALS) {
#if VX_CFG_MSHR_QUOTA_ENABLED
      // In defense mode, let the secure request claim its reserved entry
      // before this normal-world flood reaches the bank.  The experiment then
      // measures MSHR admission isolation rather than the separate shared
      // memory-port bandwidth effect of a request that was already issued.
      HEAD_START;
#endif
      // Four independent warps continuously present distinct vector loads to
      // the L1/L2 path.  The old attack had one warp only: after its first
      // vector miss filled the two-entry L2 bank, it could not keep pressure
      // on the bank while the secure request waited.  This stream supplies
      // 64 unique lines per trial (4 warps x 4 lanes x 4 loads), allowing
      // normal requests already stalled upstream to refill a freed MSHR.
      // No line is reused, so no load can become an L1 hit or MSHR merge.
      const uint32_t stream = trial - MSHR_CT_QUIET_TRIALS;
      for (uint32_t miss = 0; miss < MSHR_CT_MISSES_PER_THREAD; ++miss) {
        const uint64_t index = ((uint64_t(stream) * MSHR_CT_ATTACK_WARPS + wid)
                              * MSHR_CT_ATTACK_THREADS + tid)
                             * MSHR_CT_MISSES_PER_THREAD + miss;
        auto line = reinterpret_cast<const volatile uint32_t*>(
            arg->attacker_addr + index * VX_CFG_L2_LINE_SIZE);
        sink ^= *line;
      }
    } else if (!normal_world && wid == 0 && tid == 0) {
#if !VX_CFG_MSHR_QUOTA_ENABLED
      HEAD_START;
#endif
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
