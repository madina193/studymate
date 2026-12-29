#include "ai.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <sstream>
#include <vector>

#include "config.hpp"
#include "http_client.hpp"

namespace studymate::ai {
namespace {

struct ChatResult {
  bool ok = false;
  std::string content;
  double latencyMs = 0.0;
  int httpStatus = 200;
  std::string code;
  std::string message;
};

struct QuizQuestion {
  int id = 0;
  std::string question;
  std::string hint;
  std::string answer;
};

struct QuizSession {
  std::string subject;
  std::string topic;
  std::vector<QuizQuestion> questions;
};

std::mutex g_quizMutex;
std::map<std::string, QuizSession> g_quizzes;

std::string errorText(const std::string& what, const std::string& detail) {
  std::string out = what;
  if (!detail.empty()) out += " " + detail;
  return out;
}

AiResult fail(int status, const std::string& code, const std::string& message, const json& details = json::object()) {
  return {status, {{"error", {{"code", code}, {"message", message}, {"details", details}}}}};
}

AiResult ok(const json& body) { return {200, body}; }

// Drops invalid/truncated UTF-8 sequences (e.g. a cut stream at the last byte).
std::string sanitizeUtf8(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  size_t i = 0;
  while (i < in.size()) {
    unsigned char c = static_cast<unsigned char>(in[i]);
    if (c < 0x80) {
      out += in[i++];
      continue;
    }
    int len = 0;
    if ((c & 0xE0) == 0xC0) len = 2;
    else if ((c & 0xF0) == 0xE0) len = 3;
    else if ((c & 0xF8) == 0xF0) len = 4;
    else { ++i; continue; }  // invalid lead byte — skip
    if (i + static_cast<size_t>(len) > in.size()) break;  // truncated tail — drop
    bool valid = true;
    for (int k = 1; k < len; ++k) {
      if ((static_cast<unsigned char>(in[i + k]) & 0xC0) != 0x80) {
        valid = false;
        break;
      }
    }
    if (!valid) {
      ++i;
      continue;
    }
    out.append(in, i, static_cast<size_t>(len));
    i += static_cast<size_t>(len);
  }
  return out;
}

// Removes/escapes raw control characters inside JSON strings so that
// slightly malformed model output can still be parsed.
std::string sanitizeJsonText(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  bool inString = false;
  bool escaped = false;
  for (char ch : in) {
    unsigned char c = static_cast<unsigned char>(ch);
    if (inString) {
      if (escaped) {
        escaped = false;
        out += ch;
        continue;
      }
      if (ch == '\\') {
        escaped = true;
        out += ch;
        continue;
      }
      if (ch == '"') {
        inString = false;
        out += ch;
        continue;
      }
      if (c < 0x20) {
        if (ch == '\n') out += "\\n";
        else if (ch == '\r') out += "\\r";
        else if (ch == '\t') out += "\\t";
        else {
          static const char* hex = "0123456789abcdef";
          out += "\\u00";
          out += hex[(c >> 4) & 0xF];
          out += hex[c & 0xF];
        }
        continue;
      }
      out += ch;
    } else {
      if (ch == '"') inString = true;
      out += ch;
    }
  }
  return out;
}

// Extract the first balanced JSON object/array from a model response
// (code fences and surrounding prose are tolerated).
json extractJson(const std::string& text) {
  std::string s = text;
  auto fenceStart = s.find("```");
  if (fenceStart != std::string::npos) {
    auto lineEnd = s.find('\n', fenceStart);
    auto fenceEnd = s.find("```", fenceStart + 3);
    if (lineEnd != std::string::npos && fenceEnd != std::string::npos && lineEnd < fenceEnd) {
      s = s.substr(lineEnd + 1, fenceEnd - lineEnd - 1);
    }
  }

  size_t brace = s.find('{');
  size_t bracket = s.find('[');
  size_t start = std::string::npos;
  if (brace != std::string::npos && bracket != std::string::npos) start = std::min(brace, bracket);
  else start = brace != std::string::npos ? brace : bracket;
  if (start == std::string::npos) return json();

  char open = s[start];
  char close = open == '{' ? '}' : ']';
  int depth = 0;
  bool inString = false;
  bool escaped = false;
  size_t end = std::string::npos;
  for (size_t i = start; i < s.size(); ++i) {
    char c = s[i];
    if (inString) {
      if (escaped) escaped = false;
      else if (c == '\\') escaped = true;
      else if (c == '"') inString = false;
      continue;
    }
    if (c == '"') {
      inString = true;
    } else if (c == open) {
      ++depth;
    } else if (c == close) {
      --depth;
      if (depth == 0) {
        end = i;
        break;
      }
    }
  }
  if (end == std::string::npos) return json();

  json parsed = json::parse(sanitizeJsonText(s.substr(start, end - start + 1)), nullptr, false);
  return parsed.is_discarded() ? json() : parsed;
}

std::string trimCopy(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

// SSE (stream=true) answer -> accumulated text of the model.
std::string extractStreamedText(const std::string& body) {
  std::string out;
  std::istringstream ss(body);
  std::string line;
  while (std::getline(ss, line)) {
    if (line.rfind("data:", 0) != 0) continue;
    std::string payload = trimCopy(line.substr(5));
    if (payload.empty() || payload == "[DONE]") continue;
    json j = json::parse(payload, nullptr, false);
    if (j.is_discarded() || !j.contains("choices") || !j["choices"].is_array() || j["choices"].empty()) {
      continue;
    }
    const json& choice = j["choices"][0];
    if (choice.contains("delta") && choice["delta"].contains("content") &&
        choice["delta"]["content"].is_string()) {
      out += choice["delta"]["content"].get<std::string>();
    } else if (choice.contains("message") && choice["message"].contains("content") &&
               choice["message"]["content"].is_string()) {
      out += choice["message"]["content"].get<std::string>();
    }
  }
  return out;
}

ChatResult chatOnce(const std::string& systemPrompt, const std::string& userPrompt,
                    double temperature, int maxTokens) {
  ChatResult out;
  AppSettings cfg = config::current();

  if (cfg.apiKey.empty()) {
    out.code = "no_key";
    out.httpStatus = 400;
    out.message =
        "API-ключ rout.my не задан. Укажите его в «Настройках» или в переменной окружения "
        "ROUTMY_API_KEY (см. .env.example).";
    return out;
  }

  json payload = {
      {"model", cfg.model},
      {"messages", json::array({{{"role", "system"}, {"content", systemPrompt}},
                                {{"role", "user"}, {"content", userPrompt}}})},
      {"temperature", temperature},
      {"max_tokens", maxTokens},
      {"stream", true},
  };

  std::string url = cfg.apiBase + "/chat/completions";
  std::vector<std::pair<std::string, std::string>> headers = {
      {"Content-Type", "application/json"},
      {"Authorization", "Bearer " + cfg.apiKey},
      {"User-Agent", "StudyMate/1.0"},
  };

  auto started = std::chrono::steady_clock::now();
  http::Response resp = http::post(url, headers, payload.dump(), cfg.timeoutMs);
  auto stopped = std::chrono::steady_clock::now();
  out.latencyMs = std::chrono::duration<double, std::milli>(stopped - started).count();

  if (!resp.transportOk) {
    bool timeout = resp.error.find("таймаут") != std::string::npos ||
                   resp.error.find("timeout") != std::string::npos;
    out.code = timeout ? "timeout" : "network";
    out.httpStatus = timeout ? 504 : 502;
    out.message = timeout
                      ? errorText("Сервер rout.my не ответил за отведённое время.",
                                  "Увеличьте таймаут в настройках или проверьте сеть.")
                      : errorText("Не удалось подключиться к rout.my.", resp.error);
    std::cerr << "[AI] transport error: " << out.message << std::endl;
    return out;
  }

  out.httpStatus = (int)resp.status;
  std::cerr << "[AI] HTTP " << resp.status << " body_len=" << resp.body.size()
            << " latency_ms=" << (int)out.latencyMs << std::endl;
  if (resp.status != 200) {
    std::cerr << "[AI] rout.my ответил HTTP " << resp.status << std::endl;
  }
  if (resp.status == 401 || resp.status == 403) {
    out.code = "unauthorized";
    out.message = "Сервер отклонил ключ API (HTTP " + std::to_string(resp.status) +
                  "). Проверьте значение ROUTMY_API_KEY или ключ в настройках.";
    return out;
  }
  if (resp.status == 404) {
    out.code = "not_found";
    out.message =
        "Эндпоинт или модель не найдены (HTTP 404). Проверьте базовый URL и имя модели "
        "(сейчас: " + config::current().apiBase + ", модель " + config::current().model + ").";
    return out;
  }
  if (resp.status == 429) {
    out.code = "rate_limit";
    out.message = "Превышен лимит запросов к rout.my (HTTP 429). Попробуйте позже.";
    return out;
  }
  if (resp.status >= 500) {
    out.code = "server_error";
    out.message = "Сервер rout.my вернул ошибку " + std::to_string(resp.status) + ". Попробуйте позже.";
    return out;
  }
  if (resp.status < 200 || resp.status >= 300) {
    out.code = "bad_status";
    json parsed = json::parse(resp.body, nullptr, false);
    std::string detail;
    if (!parsed.is_discarded() && parsed.contains("error") && parsed["error"].is_object()) {
      detail = parsed["error"].value("message", "");
    }
    out.message = errorText("Неожиданный ответ rout.my (HTTP " + std::to_string(resp.status) + ").", detail);
    return out;
  }

  // A streamed answer must end with the provider's [DONE] marker;
  // otherwise the connection was cut and the model output is incomplete.
  if (resp.body.find("data:") != std::string::npos &&
      resp.body.find("[DONE]") == std::string::npos) {
    out.code = "network";
    out.httpStatus = 502;
    out.message =
        "Потоковый ответ rout.my оборвался до завершения (получено " +
        std::to_string(resp.body.size()) + " байт). Попробуйте ещё раз.";
    std::cerr << "[AI] поток оборван, получено " << resp.body.size() << " байт" << std::endl;
    return out;
  }

  json parsed = json::parse(resp.body, nullptr, false);
  if (parsed.is_discarded() || !parsed.contains("choices") || !parsed["choices"].is_array() ||
      parsed["choices"].empty()) {
    // Streaming response: join delta.content chunks.
    std::string streamed = extractStreamedText(resp.body);
    if (!streamed.empty()) {
      out.ok = true;
      out.content = sanitizeUtf8(streamed);
      return out;
    }
    if (trimCopy(resp.body).empty()) {
      out.code = "empty_response";
      out.message =
          "Провайдер rout.my вернул пустой ответ (обычно временный сбой или перегрузка "
          "сервиса). Подождите минуту и повторите запрос.";
      return out;
    }
    std::string providerMsg;
    if (!parsed.is_discarded() && parsed.contains("error")) {
      if (parsed["error"].is_object()) providerMsg = parsed["error"].value("message", "");
      else if (parsed["error"].is_string()) providerMsg = parsed["error"].get<std::string>();
    }
    std::string snippet = sanitizeUtf8(resp.body.substr(0, 300));
    out.code = "bad_response";
    out.message = "Сервер rout.my вернул ответ в неожиданном формате (нет поля choices).";
    if (!providerMsg.empty()) out.message += " Сообщение провайдера: " + providerMsg;
    out.message += " Фрагмент ответа: " + snippet;
    return out;
  }
  try {
    out.content = sanitizeUtf8(parsed["choices"][0]["message"]["content"].get<std::string>());
  } catch (const std::exception&) {
    out.code = "bad_response";
    out.message = "Не удалось извлечь текст ответа модели из ответа rout.my.";
    return out;
  }
  out.ok = true;
  std::cerr << "[AI] ответ модели: " << out.content.size() << " символов" << std::endl;
  return out;
}

// One automatic retry hides transient network hiccups of the provider.
ChatResult chat(const std::string& systemPrompt, const std::string& userPrompt,
                double temperature, int maxTokens) {
  ChatResult first = chatOnce(systemPrompt, userPrompt, temperature, maxTokens);
  bool retryable = first.ok ? first.content.empty()
                            : (first.code == "timeout" || first.code == "network" ||
                               first.code == "bad_response" || first.code == "empty_response");
  if (!retryable) return first;
  std::cerr << "[AI] повтор запроса (" << (first.code.empty() ? "пустой ответ модели" : first.code) << ")"
            << std::endl;
  ChatResult second = chatOnce(systemPrompt, userPrompt, temperature, maxTokens);
  return second.ok && !second.content.empty() ? second : first;
}

AiResult chatError(const ChatResult& r) {
  return fail(r.httpStatus ? r.httpStatus : 502, r.code.empty() ? "ai_error" : r.code, r.message);
}

std::string makeQuizId() {
  static std::mt19937 rng{std::random_device{}()};
  std::uniform_int_distribution<int> dist(0, 15);
  std::ostringstream os;
  os << "quiz-";
  for (int i = 0; i < 12; ++i) {
    static const char* hex = "0123456789abcdef";
    os << hex[dist(rng)];
  }
  return os.str();
}

}  // namespace

AiResult testConnection() {
  ChatResult r = chat(
      "Ты — проверочный ассистент StudyMate.",
      "Ответь ровно одним словом: ok", 0.0, 16);
  if (!r.ok) return chatError(r);
  AppSettings cfg = config::current();
  return ok({
      {"ok", true},
      {"message", "Соединение с rout.my установлено, модель ответила корректно."},
      {"model", cfg.model},
      {"apiBase", cfg.apiBase},
      {"latencyMs", std::round(r.latencyMs)},
      {"reply", trimCopy(r.content)},
  });
}

AiResult breakdown(const json& body) {
  std::string title = body.value("title", "");
  std::string description = body.value("description", "");
  if (trimCopy(title).empty()) return fail(422, "validation", "Укажите название большой задачи (поле «title»).");
  std::string subject = body.value("subject", "");
  std::string deadline = body.value("deadline", "");

  std::string system =
      "Ты — планировщик учебных задач в приложении StudyMate. Разбивай большую задачу на 3-8 маленьких "
      "конкретных этапов, каждый из которых можно сделать за один присест. Отвечай СТРОГО валидным JSON без "
      "комментариев в формате: {\"steps\":[{\"title\":\"короткий заголовок этапа\","
      "\"description\":\"что конкретно сделать\",\"daysFromNow\":0}]}";
  std::ostringstream user;
  user << "Задача: " << title << "\n";
  if (!description.empty()) user << "Описание: " << description << "\n";
  if (!subject.empty()) user << "Предмет: " << subject << "\n";
  if (!deadline.empty()) user << "Срок сдачи: " << deadline << "\n";
  user << "Разбей задачу на этапы. daysFromNow — целое число дней от сегодня, когда этап логично начать.";

  ChatResult r = chat(system, user.str(), 0.5, 1200);
  if (!r.ok) return chatError(r);

  json parsed = extractJson(r.content);
  json steps = json::array();
  if (parsed.is_object() && parsed.contains("steps") && parsed["steps"].is_array()) {
    for (const auto& s : parsed["steps"]) {
      std::string t = s.value("title", "");
      if (t.empty()) continue;
      int days = 0;
      if (s.contains("daysFromNow") && s["daysFromNow"].is_number_integer()) days = s["daysFromNow"].get<int>();
      steps.push_back({
          {"title", t},
          {"description", s.value("description", "")},
          {"daysFromNow", days},
      });
    }
  }
  if (steps.empty()) {
    // Fallback: treat the answer as a plain numbered list.
    std::istringstream is(r.content);
    std::string line;
    int idx = 0;
    while (std::getline(is, line)) {
      std::string t = trimCopy(line);
      if (t.empty()) continue;
      while (!t.empty() && (isdigit((unsigned char)t[0]) || t[0] == '-' || t[0] == '*' || t[0] == '.' || t[0] == ' ')) {
        t.erase(t.begin());
      }
      t = trimCopy(t);
      if (t.empty()) continue;
      steps.push_back({{"title", sanitizeUtf8(t.substr(0, 200))}, {"description", ""}, {"daysFromNow", idx}});
      ++idx;
      if (idx >= 8) break;
    }
  }
  if (steps.empty()) return fail(502, "bad_response", "Модель вернула ответ, который не удалось разобрать на этапы.");
  return ok({{"steps", steps}, {"model", config::current().model}});
}

AiResult explain(const json& body) {
  std::string topic = body.value("topic", "");
  std::string subject = body.value("subject", "");
  std::string level = body.value("level", "студент");
  if (trimCopy(topic).empty()) return fail(422, "validation", "Укажите тему для объяснения (поле «topic»).");

  std::ostringstream user;
  user << "Объясни тему простым и понятным языком для уровня: " << level << ".\n";
  if (!subject.empty()) user << "Предмет: " << subject << "\n";
  user << "Тема: " << topic << "\n"
       << "Структура ответа: 1) суть в 2-3 предложениях, 2) ключевые понятия списком, "
          "3) простой пример, 4) типичные ошибки при подготовке, 5) короткий итог. "
          "Используй обычный текст с маркированными пунктами, без HTML.";

  ChatResult r = chat(
      "Ты — преподаватель-ассистент StudyMate. Объясняй ясно, по-русски, без воды.", user.str(), 0.6, 1500);
  if (!r.ok) return chatError(r);
  return ok({{"text", r.content}, {"topic", topic}, {"model", config::current().model}});
}

AiResult quizGenerate(const json& body) {
  std::string topic = body.value("topic", body.value("title", ""));
  std::string subject = body.value("subject", "");
  int count = body.value("count", 5);
  if (trimCopy(topic).empty()) return fail(422, "validation", "Укажите тему для самопроверки (поле «topic»).");
  if (count < 2) count = 2;
  if (count > 10) count = 10;

  std::ostringstream user;
  user << "Составь " << count << " вопросов для самопроверки";
  if (!subject.empty()) user << " по предмету: " << subject;
  user << ". Тема: " << topic
       << ". Вопросы должны быть разной сложности и проверять понимание, а не заучивание. "
          "Ответь СТРОГО валидным JSON: {\"questions\":[{\"question\":\"...\",\"hint\":\"подсказка\","
          "\"answer\":\"эталонный ответ\"}]}";

  ChatResult r = chat(
      "Ты — составитель тестов StudyMate. Отвечай только JSON без пояснений.", user.str(), 0.7, 1800);
  if (!r.ok) return chatError(r);

  json parsed = extractJson(r.content);
  if (!parsed.is_object() || !parsed.contains("questions") || !parsed["questions"].is_array()) {
    // Diagnostics for the coursework demo: keep the raw model output for inspection.
    {
      std::ofstream dbg(config::dataDir() + "/debug_last_ai_response.txt", std::ios::binary | std::ios::trunc);
      dbg << r.content;
    }
    std::cerr << "[AI] разбор JSON не удался, ответ модели: " << sanitizeUtf8(r.content.substr(0, 3000))
              << std::endl;
    return fail(502, "bad_response",
                "Модель вернула ответ, который не удалось разобрать в список вопросов. "
                "Фрагмент ответа модели: " + sanitizeUtf8(r.content.substr(0, 400)));
  }

  QuizSession session;
  session.subject = subject;
  session.topic = topic;
  json publicQuestions = json::array();
  int id = 1;
  for (const auto& q : parsed["questions"]) {
    std::string text = q.value("question", "");
    if (text.empty()) continue;
    QuizQuestion item;
    item.id = id;
    item.question = text;
    item.hint = q.value("hint", "");
    item.answer = q.value("answer", "");
    session.questions.push_back(item);
    publicQuestions.push_back({{"id", id}, {"question", text}, {"hint", item.hint}});
    ++id;
    if (id > 10) break;
  }
  if (session.questions.empty()) {
    return fail(502, "bad_response", "Модель не вернула ни одного вопроса.");
  }

  std::string quizId = makeQuizId();
  {
    std::lock_guard<std::mutex> lock(g_quizMutex);
    if (g_quizzes.size() > 50) g_quizzes.clear();
    g_quizzes[quizId] = session;
  }
  return ok({{"quizId", quizId}, {"subject", subject}, {"topic", topic}, {"questions", publicQuestions}});
}

AiResult quizCheck(const json& body) {
  std::string quizId = body.value("quizId", "");
  std::string answer = body.value("answer", "");
  if (trimCopy(answer).empty()) return fail(422, "validation", "Введите ответ перед проверкой.");
  if (!body.contains("questionId") || !body["questionId"].is_number_integer()) {
    return fail(422, "validation", "Не передан идентификатор вопроса (questionId).");
  }
  int questionId = body["questionId"].get<int>();

  const QuizQuestion* found = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_quizMutex);
    auto it = g_quizzes.find(quizId);
    if (it == g_quizzes.end()) {
      return fail(404, "not_found", "Сессия проверки не найдена. Сгенерируйте вопросы заново.");
    }
    for (const auto& q : it->second.questions) {
      if (q.id == questionId) {
        found = &q;
        break;
      }
    }
  }
  if (!found) return fail(404, "not_found", "Вопрос с таким идентификатором не найден в сессии.");
  QuizQuestion q = *found;

  std::ostringstream user;
  user << "Вопрос: " << q.question << "\n"
       << "Эталонный ответ: " << q.answer << "\n"
       << "Ответ студента: " << answer << "\n"
       << "Оцени ответ студента. Ответь СТРОГО валидным JSON: "
          "{\"verdict\":\"correct|partial|wrong\",\"feedback\":\"короткий комментарий по-русски\"}";

  ChatResult r = chat(
      "Ты — проверяющий преподаватель StudyMate. Оценивай справедливо: частично верный ответ — partial.",
      user.str(), 0.2, 1200);

  if (!r.ok) {
    // Be honest: without the model we cannot grade a free-form answer.
    return fail(r.httpStatus ? r.httpStatus : 502, r.code.empty() ? "ai_error" : r.code, r.message);
  }

  json parsed = extractJson(r.content);
  std::string verdict = "partial";
  std::string feedback = r.content;

  if (parsed.is_object()) {
    std::string rawVerdict;
    for (const char* key : {"verdict", "result", "status", "оценка", "verdictRu"}) {
      if (parsed.contains(key) && parsed[key].is_string()) {
        rawVerdict = parsed[key].get<std::string>();
        break;
      }
    }
    for (const char* key : {"feedback", "comment", "explanation", "message", "feedbackRu"}) {
      if (parsed.contains(key) && parsed[key].is_string()) {
        feedback = parsed[key].get<std::string>();
        break;
      }
    }

    auto norm = [](std::string s) {
      std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
      return trimCopy(s);
    };
    std::string v = norm(rawVerdict);
    bool looksCorrect = (v == "correct" || v == "ok" || v == "true" || v == "верно" || v == "правильно") ||
                        (v.find("верн") != std::string::npos && v.find("невер") == std::string::npos);
    bool looksWrong = v == "wrong" || v == "false" || v == "неверно" ||
                      v.find("невер") != std::string::npos || v.find("wrong") != std::string::npos;
    if (looksCorrect) verdict = "correct";
    else if (looksWrong) verdict = "wrong";
    else verdict = "partial";
  }

  return ok({{"verdict", verdict},
             {"feedback", feedback},
             {"question", q.question},
             {"correctAnswer", q.answer}});
}

}  // namespace studymate::ai