#pragma once

#include <string>

#include "json.hpp"

namespace studymate {

using json = nlohmann::json;

// Effective application settings: UI-saved values win over environment variables,
// environment variables win over defaults.
struct AppSettings {
  std::string apiBase = "https://api.rout.my/v1";
  std::string model = "google/gemini-helium";
  std::string apiKey;
  int timeoutMs = 120000;

  std::string apiBaseSource = "default";
  std::string modelSource = "default";
  std::string apiKeySource = "none";
  std::string timeoutSource = "default";
};

namespace config {

// Loads .env + environment variables + data/settings.json (in that order).
void init(const std::string& dataDir);

AppSettings current();
std::string dataDir();
int serverPort();

// Information for GET /api/settings (API key is masked, never returned in full).
json describe();

// Applies PUT /api/settings payload and persists overrides to data/settings.json.
void update(const json& body);

}  // namespace config
}  // namespace studymate