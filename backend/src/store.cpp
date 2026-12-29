#include "store.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace studymate {
namespace {

std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

void requireObject(const json& body) {
  if (!body.is_object()) throw ApiError{400, "bad_request", "Тело запроса должно быть JSON-объектом."};
}

std::string requireTitle(const json& body) {
  if (!body.contains("title") || !body["title"].is_string()) {
    throw ApiError{422, "validation", "Поле «title» обязательно и должно быть строкой."};
  }
  std::string t = trim(body["title"].get<std::string>());
  if (t.empty()) throw ApiError{422, "validation", "Название не может быть пустым."};
  if (t.size() > 200) throw ApiError{422, "validation", "Название слишком длинное (макс. 200 символов)."};
  return t;
}

std::string optionalString(const json& body, const char* key, size_t maxLen = 2000) {
  if (!body.contains(key) || body[key].is_null()) return "";
  if (!body[key].is_string()) throw ApiError{422, "validation", std::string("Поле «") + key + "» должно быть строкой."};
  std::string v = trim(body[key].get<std::string>());
  if (v.size() > maxLen) throw ApiError{422, "validation", std::string("Поле «") + key + "» слишком длинное."};
  return v;
}

int optionalSubjectId(const json& body) {
  if (!body.contains("subjectId") || body["subjectId"].is_null()) return 0;
  if (body["subjectId"].is_number_integer()) return body["subjectId"].get<int>();
  if (body["subjectId"].is_string()) {
    const std::string& s = body["subjectId"].get<std::string>();
    if (s.empty() || s == "null") return 0;
    try {
      return std::stoi(s);
    } catch (...) {
    }
  }
  throw ApiError{422, "validation", "Поле «subjectId» должно быть целым числом."};
}

bool known(const std::string& v, std::initializer_list<const char*> allowed) {
  return std::find(allowed.begin(), allowed.end(), v) != allowed.end();
}

bool looksLikeDate(const std::string& s) {
  if (s.empty()) return true;
  int y = 0, m = 0, d = 0;
  if (std::sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return false;
  return y >= 2000 && y <= 2100 && m >= 1 && m <= 12 && d >= 1 && d <= 31;
}

}  // namespace

std::string nowIso() {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[32];
  std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tm);
  return std::string(buf);
}

Store& Store::instance() {
  static Store store;
  return store;
}

void Store::init(const std::string& dataDir) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::error_code ec;
  std::filesystem::create_directories(dataDir, ec);
  path_ = dataDir + "/store.json";

  {
    std::ifstream f(path_, std::ios::binary);
    if (f) {
      json parsed = json::parse(f, nullptr, false);
      if (!parsed.is_discarded() && parsed.is_object()) {
        doc_ = parsed;
      }
    }
  }
  ensureDefaultsLocked();
  saveLocked();
}

void Store::ensureDefaultsLocked() {
  if (!doc_.contains("nextId") || !doc_["nextId"].is_object()) doc_["nextId"] = json::object();
  for (const char* key : {"subject", "task", "exam"}) {
    if (!doc_["nextId"].contains(key) || !doc_["nextId"][key].is_number_integer()) {
      doc_["nextId"][key] = 1;
    }
  }
  for (const char* key : {"subjects", "tasks", "exams"}) {
    if (!doc_.contains(key) || !doc_[key].is_array()) doc_[key] = json::array();
  }
}

void Store::saveLocked() {
  std::string tmp = path_ + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) throw ApiError{500, "storage", "Не удалось записать файл данных " + tmp};
    f << doc_.dump(2);
    f.close();
    if (!f) throw ApiError{500, "storage", "Не удалось записать файл данных " + tmp};
  }
  std::error_code ec;
  std::filesystem::rename(tmp, path_, ec);
  if (ec) {
    // Windows cannot atomically replace an existing file: fallback to direct rewrite.
    std::filesystem::remove(path_, ec);
    ec.clear();
    std::filesystem::rename(tmp, path_, ec);
    if (ec) {
      std::ofstream f(path_, std::ios::binary | std::ios::trunc);
      if (!f) throw ApiError{500, "storage", "Не удалось сохранить файл данных " + path_};
      f << doc_.dump(2);
      std::filesystem::remove(tmp, ec);
    }
  }
}

int Store::nextIdLocked(const char* key) {
  int id = doc_["nextId"][key].get<int>();
  doc_["nextId"][key] = id + 1;
  return id;
}

json& Store::findByIdLocked(const char* arrayKey, int id) {
  for (auto& item : doc_[arrayKey]) {
    if (item.value("id", -1) == id) return item;
  }
  throw ApiError{404, "not_found", "Запись с id=" + std::to_string(id) + " не найдена."};
}

json Store::snapshot() {
  std::lock_guard<std::mutex> lock(mutex_);
  return doc_;
}

// ---------------- subjects ----------------

json Store::listSubjects() {
  std::lock_guard<std::mutex> lock(mutex_);
  return doc_["subjects"];
}

json Store::createSubject(const json& body) {
  requireObject(body);
  std::string name = body.contains("name") ? trim(body["name"].is_string() ? body["name"].get<std::string>() : "")
                    : body.contains("title") ? trim(body["title"].is_string() ? body["title"].get<std::string>() : "")
                                             : "";
  if (name.empty()) throw ApiError{422, "validation", "Поле «name» обязательно и должно быть строкой."};
  if (name.size() > 120) throw ApiError{422, "validation", "Название предмета слишком длинное."};
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& s : doc_["subjects"]) {
    if (s.value("name", "") == name) throw ApiError{409, "duplicate", "Предмет с таким названием уже существует."};
  }
  std::string color = optionalString(body, "color", 32);
  if (color.empty()) color = "#4f8cff";
  json subject = {
      {"id", nextIdLocked("subject")},
      {"name", name},
      {"color", color},
      {"description", optionalString(body, "description", 1000)},
  };
  doc_["subjects"].push_back(subject);
  saveLocked();
  return subject;
}

json Store::updateSubject(int id, const json& body) {
  requireObject(body);
  std::lock_guard<std::mutex> lock(mutex_);
  json& item = findByIdLocked("subjects", id);
  if (body.contains("name") || body.contains("title")) {
    std::string name = body.contains("name") ? body["name"].get<std::string>() : body["title"].get<std::string>();
    name = trim(name);
    if (name.empty()) throw ApiError{422, "validation", "Название предмета не может быть пустым."};
    item["name"] = name;
  }
  if (body.contains("color") && body["color"].is_string()) item["color"] = body["color"].get<std::string>();
  if (body.contains("description")) item["description"] = optionalString(body, "description", 1000);
  saveLocked();
  return item;
}

bool Store::deleteSubject(int id) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto& arr = doc_["subjects"];
  auto it = std::find_if(arr.begin(), arr.end(), [id](const json& s) { return s.value("id", -1) == id; });
  if (it == arr.end()) return false;
  arr.erase(it);
  for (auto& task : doc_["tasks"]) {
    if (task.value("subjectId", 0) == id) task["subjectId"] = 0;
  }
  for (auto& exam : doc_["exams"]) {
    if (exam.value("subjectId", 0) == id) exam["subjectId"] = 0;
  }
  saveLocked();
  return true;
}

// ---------------- tasks ----------------

json Store::listTasks(const std::string& subjectFilter, const std::string& statusFilter,
                      const std::string& query) {
  std::lock_guard<std::mutex> lock(mutex_);
  json out = json::array();
  std::string q = query;
  std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return (char)std::tolower(c); });

  for (const auto& t : doc_["tasks"]) {
    if (subjectFilter != "all" && !subjectFilter.empty()) {
      if (std::to_string(t.value("subjectId", 0)) != subjectFilter) continue;
    }
    std::string status = t.value("status", "todo");
    if (statusFilter == "overdue") {
      if (status == "done") continue;
      std::string due = t.value("dueDate", "");
      if (due.empty() || due.substr(0, 10) >= nowIso().substr(0, 10)) continue;
    } else if (statusFilter != "all" && !statusFilter.empty()) {
      if (status != statusFilter) continue;
    }
    if (!q.empty()) {
      std::string hay = t.value("title", "") + " " + t.value("description", "");
      std::transform(hay.begin(), hay.end(), hay.begin(), [](unsigned char c) { return (char)std::tolower(c); });
      if (hay.find(q) == std::string::npos) continue;
    }
    out.push_back(t);
  }
  return out;
}

json Store::createTask(const json& body) {
  requireObject(body);
  std::string title = requireTitle(body);
  std::string priority = optionalString(body, "priority", 16);
  if (priority.empty()) priority = "medium";
  if (!known(priority, {"low", "medium", "high"})) {
    throw ApiError{422, "validation", "priority должен быть low, medium или high."};
  }
  std::string dueDate = optionalString(body, "dueDate", 32);
  if (!looksLikeDate(dueDate)) throw ApiError{422, "validation", "dueDate должна быть в формате ГГГГ-ММ-ДД."};

  std::lock_guard<std::mutex> lock(mutex_);
  json task = {
      {"id", nextIdLocked("task")},
      {"subjectId", optionalSubjectId(body)},
      {"title", title},
      {"description", optionalString(body, "description", 4000)},
      {"dueDate", dueDate},
      {"priority", priority},
      {"status", "todo"},
      {"createdAt", nowIso()},
      {"completedAt", nullptr},
  };
  doc_["tasks"].push_back(task);
  saveLocked();
  return task;
}

json Store::updateTask(int id, const json& body) {
  requireObject(body);
  std::lock_guard<std::mutex> lock(mutex_);
  json& item = findByIdLocked("tasks", id);

  if (body.contains("title")) {
    json tmp = {{"title", body["title"]}};
    item["title"] = requireTitle(tmp);
  }
  if (body.contains("description")) item["description"] = optionalString(body, "description", 4000);
  if (body.contains("dueDate")) {
    std::string due = optionalString(body, "dueDate", 32);
    if (!looksLikeDate(due)) throw ApiError{422, "validation", "dueDate должна быть в формате ГГГГ-ММ-ДД."};
    item["dueDate"] = due;
  }
  if (body.contains("priority")) {
    std::string p = optionalString(body, "priority", 16);
    if (!known(p, {"low", "medium", "high"})) {
      throw ApiError{422, "validation", "priority должен быть low, medium или high."};
    }
    item["priority"] = p;
  }
  if (body.contains("status")) {
    std::string s = optionalString(body, "status", 16);
    if (!known(s, {"todo", "in_progress", "done"})) {
      throw ApiError{422, "validation", "status должен быть todo, in_progress или done."};
    }
    item["status"] = s;
    item["completedAt"] = s == "done" ? nowIso() : nullptr;
  }
  if (body.contains("subjectId")) item["subjectId"] = optionalSubjectId(body);
  saveLocked();
  return item;
}

bool Store::deleteTask(int id) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto& arr = doc_["tasks"];
  auto it = std::find_if(arr.begin(), arr.end(), [id](const json& t) { return t.value("id", -1) == id; });
  if (it == arr.end()) return false;
  arr.erase(it);
  saveLocked();
  return true;
}

json Store::toggleTask(int id) {
  std::lock_guard<std::mutex> lock(mutex_);
  json& item = findByIdLocked("tasks", id);
  if (item.value("status", "todo") == "done") {
    item["status"] = "todo";
    item["completedAt"] = nullptr;
  } else {
    item["status"] = "done";
    item["completedAt"] = nowIso();
  }
  saveLocked();
  return item;
}

// ---------------- exams / deadlines ----------------

json Store::listExams() {
  std::lock_guard<std::mutex> lock(mutex_);
  return doc_["exams"];
}

json Store::createExam(const json& body) {
  requireObject(body);
  std::string title = requireTitle(body);
  std::string date = optionalString(body, "date", 32);
  if (date.empty()) throw ApiError{422, "validation", "Поле «date» обязательно (ГГГГ-ММ-ДД или ГГГГ-ММ-ДДTЧЧ:ММ)."};
  if (!looksLikeDate(date.substr(0, 10))) throw ApiError{422, "validation", "Некорректная дата события."};
  std::string kind = optionalString(body, "kind", 16);
  if (kind.empty()) kind = "deadline";
  if (!known(kind, {"exam", "test", "deadline", "project"})) {
    throw ApiError{422, "validation", "kind должен быть exam, test, deadline или project."};
  }

  std::lock_guard<std::mutex> lock(mutex_);
  json exam = {
      {"id", nextIdLocked("exam")},
      {"subjectId", optionalSubjectId(body)},
      {"title", title},
      {"date", date},
      {"kind", kind},
      {"notes", optionalString(body, "notes", 2000)},
  };
  doc_["exams"].push_back(exam);
  saveLocked();
  return exam;
}

json Store::updateExam(int id, const json& body) {
  requireObject(body);
  std::lock_guard<std::mutex> lock(mutex_);
  json& item = findByIdLocked("exams", id);
  if (body.contains("title")) {
    json tmp = {{"title", body["title"]}};
    item["title"] = requireTitle(tmp);
  }
  if (body.contains("date")) {
    std::string date = optionalString(body, "date", 32);
    if (date.empty() || !looksLikeDate(date.substr(0, 10))) {
      throw ApiError{422, "validation", "Некорректная дата события."};
    }
    item["date"] = date;
  }
  if (body.contains("kind")) {
    std::string kind = optionalString(body, "kind", 16);
    if (!known(kind, {"exam", "test", "deadline", "project"})) {
      throw ApiError{422, "validation", "kind должен быть exam, test, deadline или project."};
    }
    item["kind"] = kind;
  }
  if (body.contains("notes")) item["notes"] = optionalString(body, "notes", 2000);
  if (body.contains("subjectId")) item["subjectId"] = optionalSubjectId(body);
  saveLocked();
  return item;
}

bool Store::deleteExam(int id) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto& arr = doc_["exams"];
  auto it = std::find_if(arr.begin(), arr.end(), [id](const json& e) { return e.value("id", -1) == id; });
  if (it == arr.end()) return false;
  arr.erase(it);
  saveLocked();
  return true;
}

}  // namespace studymate