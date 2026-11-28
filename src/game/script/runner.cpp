#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {

std::uint32_t run_results(const ConditionContext& ctx, std::vector<Result>& results, const ResultExecutor& exec,
                          const std::function<void()>& service) {
  std::uint32_t status = 0;
  for (Result& r : results) {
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

std::uint32_t execute_result(ResultHost& host, const ConditionContext& ctx, Result& r, const std::function<void()>& service) {
  std::span<std::uint8_t> img(r.image);
  switch (rd_i8(r.image, 0x0b)) {
    case 0: return execute_alter(host, ctx, img);
    case 1: return execute_react(host, ctx, img);
    case 2: return execute_command(host, ctx, img);
    case 3: return execute_screen(host, ctx, img);
    case 4: return execute_path(host, ctx, img);
    case 5: return execute_general(host, ctx, img);
    case 6: return execute_conversation(host, ctx, img);
    case 7: return execute_beam_down(host, ctx, img);
    case 8: return execute_trigger(host, ctx, img);
    case 9: return execute_communicate(host, ctx, img);
    case 10: return execute_planet(host, ctx, img);
    case 11:
      return execute_choice(host, ctx, r, [&](std::vector<Result>& list) {
        return run_results(ctx, list, [&](const ConditionContext& c, Result& n) { return execute_result(host, c, n, service); }, service);
      });
    case 12: return execute_encounter(host, ctx, img);
    default: return 0;
  }
}

}  // namespace afu::script
