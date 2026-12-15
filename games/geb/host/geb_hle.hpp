#pragma once

#include "mhf/psp/abi.hpp"
#include <span>

namespace geb {

std::span<const mhf::psp::HleFunction> extra_hle_functions();

} // namespace geb
