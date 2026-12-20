// Profiling aid for the native Linux build (as Forza 3's FORZA3_ALLOW_PTRACE and FIFA Street 3's): with
// KNIGHTSCONTRACT_ALLOW_PTRACE=1 any process of the same user may attach. SteamOS has
// kernel.yama.ptrace_scope = 1, which otherwise allows only an ancestor, and perf is off for users. That lets
// tools/deck/stacksample.sh (eu-stack) sample a running game. Off unless the variable is set; nothing on Windows.
#include <rex/platform.h>

#if REX_PLATFORM_LINUX
#include <sys/prctl.h>
#include <cstdlib>

namespace {
struct AllowPtraceIfRequested {
  AllowPtraceIfRequested() {
    const char* value = std::getenv("KNIGHTSCONTRACT_ALLOW_PTRACE");
    if (value && value[0] == '1') prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);
  }
} allow_ptrace_if_requested;
}  // namespace
#endif
