#pragma once

#include "types.hpp"

#include <random>
#include <vector>

namespace pogo {

Team draw_team(const std::vector<const Build*>& builds, std::mt19937& rng);

} // namespace pogo
