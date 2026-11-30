#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace filescope::dev::testing {

// Overrides are local to the calling thread and apply only to new requests.
void set_devices(std::map<std::string, std::uint64_t> devices);

void set_git_limits(std::chrono::milliseconds timeout, std::size_t output_bytes);
void reset_git_limits();

} // namespace filescope::dev::testing
