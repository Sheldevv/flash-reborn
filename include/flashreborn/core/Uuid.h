#pragma once

#include <string>

namespace fbr::ids {

// Returns a short random identifier such as "obj_3fa9c2d1".
std::string generate(const std::string& prefix);

} // namespace fbr::ids
