#include "config.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

namespace studymate::config {
namespace {

std::mutex g_mutex;
std::string g_dataDir = "data";
json g_overrides = json::object();  // from data/settings.json
std::map<std::string, std::string> g_env;  // from .env + real environment

std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

void loadDotEnv(const std::string& path) {
  std::ifstream f(path);
  if (!f) return;
  std::string line;
  while (std::getline(f, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#') continue;
    auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = trim(line.substr(0, eq));
    std::string value = trim(line.substr(eq + 1));
    if (!value.empty() && (value.front() == '"' || value.front() == '\'') &&
        value.size() >= 2 && value.back() == value.front()) {
      value = value.substr(1, value.size() - 2);
    }
    if (!key.empty()) g_env[key] = value;
  }
}

std::string envOf(const std::string& key) {
  auto it = g_env.find(key);
  return it == g_env.end() ? "" : it->second;
}

void loadEnvironment() {
  // 1) .env in the working directory or its parent (project root).
  loadDotEnv(".env");
  loadDotEnv("../.env");
  // 2) Real environment variables override .env values.
  const char* keys[] = {"ROUTMY_API_KEY", "ROUTMY_API_BASE", "ROUTMY_MODEL",
                        "ROUTMY_TIMEOUT_MS", "STUDYMATE_PORT"};
  for (const char* key : keys) {
    const char* v = std::getenv(key);
    if (v && *v) g_env[key] = v;
  }
}

void loadSettingsFile() {
  std::ifstream f(g_dataDir + "/settings.json");
  if (!f) return;
  json j = json::parse(f, nullptr, false);
  if (!j.is_discarded() && j.is_object()) g_overrides = j;
}

std::string overrideStr(const char* key) {
  if (!g_overrides.contains(key) || !g_overrides[key].is_string()) return "";
  return g_overrides[key].get<std::string>();
}

}  // namespace

void init(const std::string& dataDir) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_dataDir = dataDir;
  std::error_code ec;
  std::filesystem::create_directories(g_dataDir, ec);
  g_env.clear();
  g_overrides = json::object();
  loadEnvironment();
  loadSettingsFile();
}

std::string dataDir() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_dataDir;
}

int serverPort() {
  std::string v = envOf("STUDYMATE_PORT");
  if (!v.empty()) {
    try {
      int p = std::stoi(v);
      if (p > 0 && p < 65536) return p;
    } catch (...) {
    }
  }
  return 8080;
}

AppSettings current() {
  std::lock_guard<std::mutex> lock(g_mutex);
  AppSettings s;

  std::string base = overrideStr("apiBase");
  if (base.empty()) base = envOf("ROUTMY_API_BASE");
  if (base.empty()) base = s.apiBase;
  if (base.back() == '/') base.pop_back();
  s.apiBase = base;
  s.apiBaseSource = overrideStr("apiBase").empty()
                        ? (envOf("ROUTMY_API_BASE").empty() ? "default" : "env")
                        : "settings";

  std::string model = overrideStr("model");
  if (model.empty()) model = envOf("ROUTMY_MODEL");
  if (model.empty()) model = s.model;
  s.model = model;
  s.modelSource = overrideStr("model").empty()
                      ? (envOf("ROUTMY_MODEL").empty() ? "default" : "env")
                      : "settings";

  std::string key = overrideStr("apiKey");
  if (key.empty()) key = envOf("ROUTMY_API_KEY");
  s.apiKey = key;
  s.apiKeySource = !overrideStr("apiKey").empty()
                       ? "settings"
                       : (envOf("ROUTMY_API_KEY").empty() ? "none" : "env");

  if (g_overrides.contains("timeoutMs") && g_overrides["timeoutMs"].is_number_integer()) {
    s.timeoutMs = g_overrides["timeoutMs"].get<int>();
    s.timeoutSource = "settings";
  } else if (!envOf("ROUTMY_TIMEOUT_MS").empty()) {
    try {
      s.timeoutMs = std::stoi(envOf("ROUTMY_TIMEOUT_MS"));
      s.timeoutSource = "env";
    } catch (...) {
    }
  }
  if (s.timeoutMs < 5000) s.timeoutMs = 5000;
  if (s.timeoutMs > 300000) s.timeoutMs = 300000;
  return s;
}

std::string maskKey(const std::string& key) {
  if (key.empty()) return "";
  if (key.size() <= 8) return std::string(key.size(), '*');
  return key.substr(0, 4) + std::string(key.size() - 8, '*') + key.substr(key.size() - 4);
}

json describe() {
  AppSettings s = current();
  return {
      {"apiBase", s.apiBase},
      {"model", s.model},
      {"hasApiKey", !s.apiKey.empty()},
      {"apiKeyMasked", maskKey(s.apiKey)},
      {"timeoutMs", s.timeoutMs},
      {"sources", {{"apiBase", s.apiBaseSource},
                   {"model", s.modelSource},
                   {"apiKey", s.apiKeySource},
                   {"timeoutMs", s.timeoutSource}}},
  };
}

void update(const json& body) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (body.contains("apiBase") && body["apiBase"].is_string()) {
    std::string v = trim(body["apiBase"].get<std::string>());
    if (!v.empty() && v.rfind("http://", 0) != 0 && v.rfind("https://", 0) != 0) {
      throw std::runtime_error("Базовый URL должен начинаться с http:// или https://");
    }
    while (!v.empty() && v.back() == '/') v.pop_back();
    g_overrides["apiBase"] = v;
  }
  if (body.contains("model") && body["model"].is_string()) {
    std::string v = trim(body["model"].get<std::string>());
    if (v.empty()) throw std::runtime_error("Имя модели не может быть пустым");
    g_overrides["model"] = v;
  }
  if (body.contains("apiKey")) {
    if (!body["apiKey"].is_string()) throw std::runtime_error("API-ключ должен быть строкой");
    g_overrides["apiKey"] = trim(body["apiKey"].get<std::string>());
  }
  if (body.contains("timeoutMs")) {
    int t = body["timeoutMs"].get<int>();
    if (t < 5000 || t > 300000) {
      throw std::runtime_error("Таймаут должен быть в диапазоне 5000...300000 мс");
    }
    g_overrides["timeoutMs"] = t;
  }

  std::error_code ec;
  std::filesystem::create_directories(g_dataDir, ec);
  std::ofstream f(g_dataDir + "/settings.json", std::ios::binary | std::ios::trunc);
  if (!f) throw std::runtime_error("Не удалось записать файл настроек");
  f << g_overrides.dump(2);
}

}  // namespace studymate::config