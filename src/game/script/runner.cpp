#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {

std::uint32_t run_results(const ConditionContext& ctx, const std::vector<Result>& results, const ResultExecutor& exec,
                          const std::function<void()>& service) {
  std::uint32_t status = 0;
  for (const Result& r : results) {
    if (status != 0) break;
    if (service) service();
    if (r.image.size() <= 0x0b) continue;
    std::int8_t kind = rd_i8(r.image, 0x0b);
    if (kind < 0 || kind > 12) continue;  // original: logs "Synchronization lost! Result type %d is unknown!" and moves on
    status = exec(ctx, r);
  }
  return status;
}

std::uint32_t run_entries(ResultHost& host, const ConditionContext& ctx, std::vector<Entry>& entries, const ResultExecutor& exec,
                          const std::function<void()>& service) {
  std::uint32_t status = 0;
  for (Entry& e : entries) {
    if (status & kStopHere) break;
    if (!e.condition) {
      status = (status & 0xa004) | run_results(ctx, e.results, exec, service) | kPassed;
    } else {
      status = (status & 0xa004) | evaluate_condition(host, ctx, *e.condition);
      if ((status & 0xffff5fff) == 0) status |= run_results(ctx, e.results, exec, service) | kPassed;
    }
  }
  return status;
}

}  // namespace afu::script
