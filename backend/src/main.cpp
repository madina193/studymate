#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "api.hpp"
#include "config.hpp"
#include "httplib.h"
#include "store.hpp"

namespace {

std::string resolveDataDir() {
  const char* env = std::getenv("STUDYMATE_DATA");
  if (env && *env) return std::string(env);
  return "data";
}

}  // namespace

int main() {
  using namespace studymate;

  std::string dataDir = resolveDataDir();
  std::error_code ec;
  std::filesystem::create_directories(dataDir, ec);

  config::init(dataDir);
  Store::instance().init(dataDir);

  httplib::Server svr;
  api::mount(svr);

  // Serve the built frontend when frontend/dist exists (production mode).
  std::string staticDir = "frontend/dist";
  if (std::filesystem::exists(staticDir)) {
    svr.set_mount_point("/", staticDir);
    std::cout << "[StudyMate] Статика фронтенда: " << staticDir << std::endl;
  }

  const char* hostEnv = std::getenv("STUDYMATE_HOST");
  std::string host = (hostEnv && *hostEnv) ? hostEnv : "127.0.0.1";
  int port = config::serverPort();

  AppSettings cfg = config::current();
  std::cout << "=============================================\n"
            << " StudyMate backend запущен\n"
            << " API:      http://" << host << ":" << port << "/api\n"
            << " Проверка: http://" << host << ":" << port << "/api/health\n"
            << " API нейросети: " << cfg.apiBase << "\n"
            << " Модель:   " << cfg.model << "\n"
            << " Ключ API: " << (cfg.apiKey.empty() ? "НЕ ЗАДАН (см. Настройки)" : "загружен") << "\n"
            << " Данные:   " << dataDir << "/store.json\n"
            << "=============================================" << std::endl;

  if (!svr.listen(host, port)) {
    std::cerr << "Не удалось запустить сервер на порту " << port
              << ". Порт занят? Задайте STUDYMATE_PORT." << std::endl;
    return 1;
  }
  return 0;
}