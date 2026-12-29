#pragma once

#include "json.hpp"

namespace studymate {

using json = nlohmann::json;

// All analytics are computed in C++ (no AI involved):
// completion rate, overdue tasks, upcoming deadlines, per-subject progress.
json computeStats(const json& doc);

}  // namespace studymate