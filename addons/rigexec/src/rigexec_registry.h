// The process-wide op registry every .rigexec reader of the extension runs
// its op nodes through: rigExec's built-in type and op libraries, plus
// usdBrain's blend ops (clip player, blend space, ...) when the extension is
// built with RigExecBrain. Built once, before the first reader opens.

#ifndef RIGEXEC_REGISTRY_H
#define RIGEXEC_REGISTRY_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace rigExec {
class RigExecRuntimeReader;
}

namespace rigexec {

// True once the registry exists; false with the reason otherwise.
bool EnsureRegistry(std::string *error);

// Opens a .rigexec image through the registry. Null with the reason when
// the registry or the file is refused.
std::unique_ptr<rigExec::RigExecRuntimeReader>
OpenReader(const uint8_t *bytes, size_t size, std::string *error);

} // namespace rigexec

#endif // RIGEXEC_REGISTRY_H
