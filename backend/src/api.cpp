#include "api.hpp"

#include <functional>

#include "ai.hpp"
#include "config.hpp"
#include "stats.hpp"
#include "store.hpp"

namespace studymate::api {
namespace {

using Handler = std::function<void(const httplib::Request&, httplib::Response&)>;

void sendJson(httplib::Response& res, int status, const json& j) {
  try {
    res.status = status;
    res.set_content(j.dump(2), "application/json; charset=utf-8");
  } catch (const std::exception&) {
    res.status = 500;
    res.set_content(
        R"({"error":{"code":"internal","message":"Не удалось сериализовать ответ сервера."}})",
        "application/json; charset=utf-8");
  }
}

void sendError(httplib::Response& res, int status, const std::string& code,
               const std::string& message) {
  sendJson(res, status, {{"error", {{"code", code}, {"message", message}}}});
}

json parseBody(const httplib::Request& req) {
  if (req.body.empty()) return json::object();
  json j = json::parse(req.body, nullptr, false);
  if (j.is_discarded() || !j.is_object()) {
    throw ApiError{400, "bad_request", "Тело запроса должно быть корректным JSON-объектом."};
  }
  return j;
}

int pathId(const httplib::Request& req) {
  if (req.matches.size() < 2) throw ApiError{400, "bad_request", "Не передан идентификатор в адресе запроса."};
  try {
    return std::stoi(req.matches[1].str());
  } catch (...) {
    throw ApiError{400, "bad_request", "Некорректный идентификатор в адресе запроса."};
  }
}

Handler safe(Handler h) {
  return [h](const httplib::Request& req, httplib::Response& res) {
    try {
      h(req, res);
    } catch (const ApiError& e) {
      sendError(res, e.status, e.code, e.message);
    } catch (const std::exception& e) {
      sendError(res, 500, "internal", std::string("Внутренняя ошибка сервера: ") + e.what());
    }
  };
}

void sendAi(httplib::Response& res, const ai::AiResult& result) {
  sendJson(res, result.status, result.body);
}

}  // namespace

void mount(httplib::Server& svr) {
  svr.set_default_headers({{"Access-Control-Allow-Origin", "*"},
                           {"Access-Control-Allow-Headers", "Content-Type, Authorization"},
                           {"Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS"}});

  svr.Options(R"(/api/.*)", [](const httplib::Request&, httplib::Response& res) {
    res.status = 204;
    res.set_content("", "text/plain");
  });

  // ---------- health ----------
  svr.Get("/api/health", safe([](const httplib::Request&, httplib::Response& res) {
            AppSettings cfg = config::current();
            sendJson(res, 200, {
                                  {"ok", true},
                                  {"app", "StudyMate"},
                                  {"version", "1.0.0"},
                                  {"apiBase", cfg.apiBase},
                                  {"model", cfg.model},
                                  {"hasApiKey", !cfg.apiKey.empty()},
                              });
          }));

  // ---------- subjects ----------
  svr.Get("/api/subjects", safe([](const httplib::Request&, httplib::Response& res) {
            sendJson(res, 200, {{"subjects", Store::instance().listSubjects()}});
          }));

  svr.Post("/api/subjects", safe([](const httplib::Request& req, httplib::Response& res) {
             sendJson(res, 201, {{"subject", Store::instance().createSubject(parseBody(req))}});
           }));

  svr.Put(R"(/api/subjects/(\d+))", safe([](const httplib::Request& req, httplib::Response& res) {
            sendJson(res, 200, {{"subject", Store::instance().updateSubject(pathId(req), parseBody(req))}});
          }));

  svr.Delete(R"(/api/subjects/(\d+))", safe([](const httplib::Request& req, httplib::Response& res) {
               bool removed = Store::instance().deleteSubject(pathId(req));
               if (!removed) throw ApiError{404, "not_found", "Предмет не найден."};
               sendJson(res, 200, {{"ok", true}});
             }));

  // ---------- tasks ----------
  svr.Get("/api/tasks", safe([](const httplib::Request& req, httplib::Response& res) {
            std::string subject = req.get_param_value("subjectId");
            std::string status = req.get_param_value("status");
            std::string q = req.get_param_value("q");
            if (subject.empty()) subject = "all";
            if (status.empty()) status = "all";
            sendJson(res, 200, {{"tasks", Store::instance().listTasks(subject, status, q)}});
          }));

  svr.Post("/api/tasks", safe([](const httplib::Request& req, httplib::Response& res) {
             sendJson(res, 201, {{"task", Store::instance().createTask(parseBody(req))}});
           }));

  svr.Put(R"(/api/tasks/(\d+))", safe([](const httplib::Request& req, httplib::Response& res) {
            sendJson(res, 200, {{"task", Store::instance().updateTask(pathId(req), parseBody(req))}});
          }));

  svr.Post(R"(/api/tasks/(\d+)/toggle)", safe([](const httplib::Request& req, httplib::Response& res) {
             sendJson(res, 200, {{"task", Store::instance().toggleTask(pathId(req))}});
           }));

  svr.Delete(R"(/api/tasks/(\d+))", safe([](const httplib::Request& req, httplib::Response& res) {
               if (!Store::instance().deleteTask(pathId(req))) {
                 throw ApiError{404, "not_found", "Задача не найдена."};
               }
               sendJson(res, 200, {{"ok", true}});
             }));

  // ---------- exams / deadlines ----------
  svr.Get("/api/exams", safe([](const httplib::Request&, httplib::Response& res) {
            sendJson(res, 200, {{"exams", Store::instance().listExams()}});
          }));

  svr.Post("/api/exams", safe([](const httplib::Request& req, httplib::Response& res) {
             sendJson(res, 201, {{"exam", Store::instance().createExam(parseBody(req))}});
           }));

  svr.Put(R"(/api/exams/(\d+))", safe([](const httplib::Request& req, httplib::Response& res) {
            sendJson(res, 200, {{"exam", Store::instance().updateExam(pathId(req), parseBody(req))}});
          }));

  svr.Delete(R"(/api/exams/(\d+))", safe([](const httplib::Request& req, httplib::Response& res) {
               if (!Store::instance().deleteExam(pathId(req))) {
                 throw ApiError{404, "not_found", "Событие не найдено."};
               }
               sendJson(res, 200, {{"ok", true}});
             }));

  // ---------- statistics (computed in C++) ----------
  svr.Get("/api/stats", safe([](const httplib::Request&, httplib::Response& res) {
            sendJson(res, 200, computeStats(Store::instance().snapshot()));
          }));

  // ---------- settings ----------
  svr.Get("/api/settings", safe([](const httplib::Request&, httplib::Response& res) {
            sendJson(res, 200, config::describe());
          }));

  svr.Put("/api/settings", safe([](const httplib::Request& req, httplib::Response& res) {
            try {
              config::update(parseBody(req));
            } catch (const std::runtime_error& e) {
              throw ApiError{422, "validation", e.what()};
            }
            sendJson(res, 200, config::describe());
          }));

  svr.Post("/api/settings/test", safe([](const httplib::Request&, httplib::Response& res) {
             ai::AiResult r = ai::testConnection();
             sendJson(res, r.status, r.body);
           }));

  // ---------- AI helpers (requests to rout.my go through this backend) ----------
  svr.Post("/api/ai/breakdown", safe([](const httplib::Request& req, httplib::Response& res) {
             sendAi(res, ai::breakdown(parseBody(req)));
           }));

  svr.Post("/api/ai/explain", safe([](const httplib::Request& req, httplib::Response& res) {
             sendAi(res, ai::explain(parseBody(req)));
           }));

  svr.Post("/api/ai/quiz/generate", safe([](const httplib::Request& req, httplib::Response& res) {
             sendAi(res, ai::quizGenerate(parseBody(req)));
           }));

  svr.Post("/api/ai/quiz/check", safe([](const httplib::Request& req, httplib::Response& res) {
             sendAi(res, ai::quizCheck(parseBody(req)));
           }));
}

}  // namespace studymate::api