#pragma once

#include <exception>
#include <mutex>
#include <string>

#include "json.hpp"

namespace studymate {

using json = nlohmann::json;

// JSON-file backed storage (data/store.json), created automatically on start.
class Store {
 public:
  static Store& instance();

  void init(const std::string& dataDir);
  json snapshot();

  json listSubjects();
  json createSubject(const json& body);
  json updateSubject(int id, const json& body);
  bool deleteSubject(int id);

  json listTasks(const std::string& subjectFilter, const std::string& statusFilter,
                 const std::string& query);
  json createTask(const json& body);
  json updateTask(int id, const json& body);
  bool deleteTask(int id);
  json toggleTask(int id);

  json listExams();
  json createExam(const json& body);
  json updateExam(int id, const json& body);
  bool deleteExam(int id);

 private:
  Store() = default;

  void saveLocked();
  void ensureDefaultsLocked();
  int nextIdLocked(const char* key);
  json& findByIdLocked(const char* arrayKey, int id);

  json doc_ = json::object();
  std::string path_;
  std::mutex mutex_;
};

// Thrown by CRUD helpers; converted to an HTTP error in api.cpp.
struct ApiError : std::exception {
  int status = 400;
  std::string code = "bad_request";
  std::string message;

  ApiError(int s, std::string c, std::string m)
      : status(s), code(std::move(c)), message(std::move(m)) {}
  const char* what() const noexcept override { return message.c_str(); }
};

std::string nowIso();

}  // namespace studymate