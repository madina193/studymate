#include "stats.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>
#include <string>
#include <vector>

namespace studymate {
namespace {

constexpr int kWindowDays = 14;

std::string todayStr() {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[16];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
  return std::string(buf);
}

std::string dateStrOffset(const std::string& base, int offsetDays) {
  int y = 0, m = 0, d = 0;
  std::sscanf(base.c_str(), "%d-%d-%d", &y, &m, &d);
  std::tm tm{};
  tm.tm_year = y - 1900;
  tm.tm_mon = m - 1;
  tm.tm_mday = d + offsetDays;
  tm.tm_isdst = -1;
  std::mktime(&tm);
  char buf[16];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
  return std::string(buf);
}

// Days since 1970-01-01 for a "YYYY-MM-DD..." string; -1 when unparsable.
int dayNumber(const std::string& date) {
  if (date.size() < 10) return -1;
  int y = 0, m = 0, d = 0;
  if (std::sscanf(date.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return -1;
  std::tm tm{};
  tm.tm_year = y - 1900;
  tm.tm_mon = m - 1;
  tm.tm_mday = d;
  tm.tm_isdst = -1;
  std::time_t t = std::mktime(&tm);
  if (t < 0) return -1;
  return static_cast<int>(t / 86400);
}

std::string subjectName(const json& doc, int subjectId) {
  if (subjectId <= 0) return "";
  for (const auto& s : doc["subjects"]) {
    if (s.value("id", -1) == subjectId) return s.value("name", "");
  }
  return "";
}

std::string subjectColor(const json& doc, int subjectId) {
  if (subjectId <= 0) return "#64748b";
  for (const auto& s : doc["subjects"]) {
    if (s.value("id", -1) == subjectId) return s.value("color", "#64748b");
  }
  return "#64748b";
}

}  // namespace

json computeStats(const json& doc) {
  const json tasks = doc.contains("tasks") ? doc["tasks"] : json::array();
  const json exams = doc.contains("exams") ? doc["exams"] : json::array();
  const json subjects = doc.contains("subjects") ? doc["subjects"] : json::array();

  const std::string today = todayStr();
  const int todayNum = dayNumber(today);

  int total = 0, done = 0, inProgress = 0, overdue = 0;
  json statusBreakdown = {{"todo", 0}, {"in_progress", 0}, {"done", 0}};
  json priorityBreakdown = {{"low", 0}, {"medium", 0}, {"high", 0}};

  std::map<int, json> bySubject;
  for (const auto& s : subjects) {
    bySubject[s.value("id", 0)] = {
        {"subjectId", s.value("id", 0)},
        {"name", s.value("name", "")},
        {"color", s.value("color", "#4f8cff")},
        {"total", 0},
        {"done", 0},
        {"overdue", 0},
        {"rate", 0.0},
    };
  }
  json ungrouped = {
      {"subjectId", 0}, {"name", "Без предмета"}, {"color", "#64748b"},
      {"total", 0}, {"done", 0}, {"overdue", 0}, {"rate", 0.0}};

  json overdueTasks = json::array();
  std::map<std::string, int> donePerDay;

  for (const auto& t : tasks) {
    ++total;
    std::string status = t.value("status", "todo");
    if (status == "done") ++done;
    else if (status == "in_progress") ++inProgress;

    std::string prio = t.value("priority", "medium");
    if (priorityBreakdown.contains(prio)) priorityBreakdown[prio] = priorityBreakdown[prio].get<int>() + 1;

    int subjectId = t.value("subjectId", 0);
    json& bucket = subjectId > 0 && bySubject.count(subjectId) ? bySubject[subjectId] : ungrouped;
    bucket["total"] = bucket["total"].get<int>() + 1;
    if (status == "done") bucket["done"] = bucket["done"].get<int>() + 1;

    std::string due = t.value("dueDate", "");
    int dueNum = due.empty() ? -1 : dayNumber(due);
    if (status != "done" && dueNum >= 0 && dueNum < todayNum) {
      ++overdue;
      bucket["overdue"] = bucket["overdue"].get<int>() + 1;
      overdueTasks.push_back({
          {"id", t.value("id", 0)},
          {"title", t.value("title", "")},
          {"dueDate", due},
          {"daysOverdue", todayNum - dueNum},
          {"priority", prio},
          {"subjectId", subjectId},
          {"subject", subjectName(doc, subjectId)},
      });
    }

    std::string completed;
    if (t.contains("completedAt") && t["completedAt"].is_string()) {
      completed = t["completedAt"].get<std::string>();
    }
    if (!completed.empty() && completed.size() >= 10) {
      std::string day = completed.substr(0, 10);
      int idx = dayNumber(day);
      if (idx >= 0 && todayNum - idx >= 0 && todayNum - idx < kWindowDays) {
        donePerDay[day] += 1;
      }
    }
  }

  statusBreakdown["todo"] = total - done - inProgress;
  statusBreakdown["in_progress"] = inProgress;
  statusBreakdown["done"] = done;

  // Per-day chart: completed tasks for the last 14 days (incl. empty days).
  json doneLast14Days = json::array();
  for (int i = kWindowDays - 1; i >= 0; --i) {
    std::string day = dateStrOffset(today, -i);
    doneLast14Days.push_back({{"date", day}, {"done", donePerDay.count(day) ? donePerDay[day] : 0}});
  }

  // Upcoming exams/deadlines, sorted by date.
  json upcoming = json::array();
  json past = json::array();
  for (const auto& e : exams) {
    std::string date = e.value("date", "");
    int d = dayNumber(date);
    json item = {
        {"id", e.value("id", 0)},
        {"title", e.value("title", "")},
        {"date", date},
        {"kind", e.value("kind", "deadline")},
        {"subjectId", e.value("subjectId", 0)},
        {"subject", subjectName(doc, e.value("subjectId", 0))},
        {"color", subjectColor(doc, e.value("subjectId", 0))},
        {"daysLeft", d >= 0 ? d - todayNum : 0},
    };
    if (d >= todayNum) upcoming.push_back(item);
    else past.push_back(item);
  }
  auto byDate = [](const json& a, const json& b) {
    return a.value("date", "") < b.value("date", "");
  };
  std::sort(upcoming.begin(), upcoming.end(), byDate);
  std::sort(past.begin(), past.end(), byDate);

  auto overdueLess = [](const json& a, const json& b) {
    return a.value("dueDate", "") < b.value("dueDate", "");
  };
  std::sort(overdueTasks.begin(), overdueTasks.end(), overdueLess);

  json bySubjectList = json::array();
  for (const auto& s : subjects) {
    json b = bySubject[s.value("id", 0)];
    int t = b.value("total", 0);
    b["rate"] = t > 0 ? std::round(b.value("done", 0) * 1000.0 / t) / 10.0 : 0.0;
    bySubjectList.push_back(b);
  }
  if (ungrouped.value("total", 0) > 0) {
    int t = ungrouped.value("total", 0);
    ungrouped["rate"] = std::round(ungrouped.value("done", 0) * 1000.0 / t) / 10.0;
    bySubjectList.push_back(ungrouped);
  }

  json upcomingTop = json::array();
  for (size_t i = 0; i < upcoming.size() && i < 8; ++i) upcomingTop.push_back(upcoming[i]);
  json overdueTop = json::array();
  for (size_t i = 0; i < overdueTasks.size() && i < 8; ++i) overdueTop.push_back(overdueTasks[i]);

  return {
      {"totals", {
          {"tasks", total},
          {"done", done},
          {"inProgress", inProgress},
          {"overdue", overdue},
          {"completionRate", total > 0 ? std::round(done * 1000.0 / total) / 10.0 : 0.0},
      }},
      {"statusBreakdown", statusBreakdown},
      {"priorityBreakdown", priorityBreakdown},
      {"bySubject", bySubjectList},
      {"doneLast14Days", doneLast14Days},
      {"upcomingDeadlines", upcomingTop},
      {"overdueTasks", overdueTop},
      {"nearestDeadline", upcoming.empty() ? json(nullptr) : upcoming[0]},
  };
}

}  // namespace studymate