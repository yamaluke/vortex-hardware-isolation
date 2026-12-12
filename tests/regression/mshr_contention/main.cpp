#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>
#include <vortex2.h>
#include <VX_types.h>
#include "common.h"

#define RT_CHECK(expr) do { \
  int ret = (expr); \
  if (ret != 0) { std::cerr << #expr << " failed: " << ret << std::endl; std::exit(1); } \
} while (0)

namespace {

uint64_t median(std::vector<uint64_t> values) {
  std::sort(values.begin(), values.end());
  return values[values.size() / 2];
}

} // namespace

int main() {
#if !VX_CFG_TWO_WORLD_ENABLED || !VX_CFG_L2_ENABLED || VX_CFG_SECURE_CORE_MASK != 2
  std::cout << "SKIPPED: mshr_contention requires two worlds, secure core 1, and L2" << std::endl;
  return 0;
#else
  vx_device_h device = nullptr;
  vx_queue_h queue = nullptr;
  vx_module_h module = nullptr;
  vx_kernel_h kernel = nullptr;
  vx_buffer_h attacker = nullptr, victim = nullptr, results = nullptr;
  vx_event_h launch = nullptr, read = nullptr;

  RT_CHECK(vx_device_open(0, &device));
  vx_queue_info_t qi = {sizeof(qi), nullptr, VX_QUEUE_PRIORITY_NORMAL, 0};
  RT_CHECK(vx_queue_create(device, &qi, &queue));
  uint64_t cores = 0;
  RT_CHECK(vx_device_query(device, VX_CAPS_NUM_CORES, &cores));
  if (cores != 2) {
    std::cout << "SKIPPED: mshr_contention requires exactly two cores, got " << cores << std::endl;
    vx_queue_release(queue);
    vx_device_release(device);
    return 0;
  }

  constexpr uint64_t attacker_lines = MSHR_CT_ATTACK_TRIALS
      * MSHR_CT_ATTACK_WARPS * MSHR_CT_ATTACK_THREADS * MSHR_CT_MISSES_PER_THREAD;
  std::array<uint64_t, MSHR_CT_SAMPLES> samples = {};
  kernel_arg_t args = {};
  RT_CHECK(vx_buffer_create(device, attacker_lines * VX_CFG_L2_LINE_SIZE,
                            VX_MEM_READ_WRITE, &attacker));
  RT_CHECK(vx_buffer_create(device, MSHR_CT_TOTAL_TRIALS * VX_CFG_L2_LINE_SIZE,
                            VX_MEM_READ_WRITE, &victim));
  RT_CHECK(vx_buffer_create(device, sizeof(samples), VX_MEM_READ_WRITE, &results));
  RT_CHECK(vx_buffer_address(attacker, &args.attacker_addr));
  RT_CHECK(vx_buffer_address(victim, &args.victim_addr));
  RT_CHECK(vx_buffer_address(results, &args.samples_addr));
  // Do not upload either miss stream: command-processor DMA can populate L2.
  RT_CHECK(vx_enqueue_write(queue, results, 0, samples.data(), sizeof(samples), 0, nullptr, nullptr));

  RT_CHECK(vx_module_load_file(device, "kernel.vxbin", &module));
  RT_CHECK(vx_module_get_kernel(module, "main", &kernel));
  vx_launch_info_t li = {};
  li.struct_size = sizeof(li);
  li.kernel = kernel;
  li.args_host = &args;
  li.args_size = sizeof(args);
  li.ndim = 1;
  li.grid_dim[0] = 2;
  li.block_dim[0] = MSHR_CT_ATTACK_WARPS * MSHR_CT_ATTACK_THREADS;
  RT_CHECK(vx_enqueue_launch(queue, &li, 0, nullptr, &launch));
  RT_CHECK(vx_enqueue_read(queue, samples.data(), results, 0, sizeof(samples), 1, &launch, &read));
  RT_CHECK(vx_event_wait_value(read, 1, VX_TIMEOUT_INFINITE));

  std::vector<uint64_t> quiet(samples.begin(), samples.begin() + MSHR_CT_QUIET_TRIALS);
  std::vector<uint64_t> attacked(samples.begin() + MSHR_CT_QUIET_TRIALS,
                                 samples.begin() + MSHR_CT_TOTAL_TRIALS);
  const uint64_t quiet_median = median(quiet);
  const uint64_t attacked_median = median(attacked);
  std::cout << "secure miss median: quiet=" << quiet_median
            << " contested=" << attacked_median << std::endl;
  std::cout << "samples quiet:";
  for (auto value : quiet) std::cout << ' ' << value;
  std::cout << " contested:";
  for (auto value : attacked) std::cout << ' ' << value;
  std::cout << std::endl;

  // A few cycles of noise are normal.  Without the defense, a two-entry pool
  // with sixty-four normal requests per trial must delay the secure miss. With
  // its one-entry secure reservation enabled, the same pressure must stay
  // within this margin of the quiet median.
  const bool cores_ok = (samples[MSHR_CT_DIAG_NORMAL_CORE] & 0xffffffffu) == 0
                     && (samples[MSHR_CT_DIAG_SECURE_CORE] & 0xffffffffu) == 1;
#if VX_CFG_MSHR_QUOTA_ENABLED
  if (!cores_ok || attacked_median > quiet_median + 8) {
    std::cerr << "FAILED: secure MSHR reservation did not bound secure cold-miss latency"
              << (cores_ok ? "" : " (CTAs did not run on cores 0/1)") << std::endl;
    return 1;
  }
#else
  if (!cores_ok || attacked_median <= quiet_median + 8) {
    std::cerr << "FAILED: expected normal-world MSHR pressure to increase secure cold-miss latency"
              << (cores_ok ? "" : " (CTAs did not run on cores 0/1)") << std::endl;
    return 1;
  }
#endif

  vx_event_release(read);
  vx_event_release(launch);
  vx_kernel_release(kernel);
  vx_module_release(module);
  vx_buffer_release(results);
  vx_buffer_release(victim);
  vx_buffer_release(attacker);
  vx_queue_release(queue);
  vx_device_release(device);
#if VX_CFG_MSHR_QUOTA_ENABLED
  std::cout << "PASSED! MSHR reservation protected the secure world." << std::endl;
#else
  std::cout << "PASSED! MSHR exhaustion delayed the secure world." << std::endl;
#endif
  return 0;
#endif
}
