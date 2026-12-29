#pragma once

#include "json.hpp"

namespace studymate {

using json = nlohmann::json;

namespace ai {

struct AiResult {
  int status = 200;
  json body = json::object();
};

AiResult testConnection();
AiResult breakdown(const json& body);
AiResult explain(const json& body);
AiResult quizGenerate(const json& body);
AiResult quizCheck(const json& body);

}  // namespace ai
}  // namespace studymate