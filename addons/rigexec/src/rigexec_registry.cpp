#include "rigexec_registry.h"

#include "rigExecBuiltins/builtins.h"
#include "rigExecRuntime/runtime.h"

#ifdef RIGEXEC_GODOT_WITH_BRAIN
#include "brainRigOps/ops.h"
#endif

#include <mutex>

namespace rigexec {

bool EnsureRegistry(std::string *error) {
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);
    rigExec::RigExecRegistryInit more;
#ifdef RIGEXEC_GODOT_WITH_BRAIN
    more.opLibraries.push_back(brainRigOps::BrainRigOpsLibrary());
#endif
    std::string why;
    if (!rigExec::RigExecEnsureBuiltinRegistry(&why, &more)) {
        if (error) {
            *error = "rigExec's op registry could not be built" +
                     (why.empty() ? std::string() : ": " + why);
        }
        return false;
    }
    return true;
}

std::unique_ptr<rigExec::RigExecRuntimeReader>
OpenReader(const uint8_t *bytes, size_t size, std::string *error) {
    if (!EnsureRegistry(error)) return nullptr;
    return rigExec::RigExecRuntimeReader::Open(bytes, size, error);
}

} // namespace rigexec
