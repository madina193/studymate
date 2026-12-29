#include "http_client.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <array>
#include <unistd.h>
#endif

namespace studymate::http {
namespace {

std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

std::string envValue(const char* name) {
  const char* v = std::getenv(name);
  return v ? trim(v) : std::string();
}

std::string firstEnv(std::initializer_list<const char*> names) {
  for (const char* name : names) {
    std::string v = envValue(name);
    if (!v.empty()) return v;
  }
  return {};
}

// HTTP(S)_PROXY, NO_PROXY semantics are the same as in curl / Node.js.
std::string proxyFor(const Url& u) {
  std::string proxy = firstEnv({"HTTPS_PROXY", "https_proxy", "HTTP_PROXY", "http_proxy"});
  if (proxy.empty()) return {};

  std::string noProxy = firstEnv({"NO_PROXY", "no_proxy"});
  for (std::string entry : [&noProxy]() {
           std::vector<std::string> out;
           std::stringstream ss(noProxy);
           std::string item;
           while (std::getline(ss, item, ',')) {
             item = trim(item);
             if (!item.empty()) out.push_back(item);
           }
           return out;
         }()) {
    if (entry == "*") return {};
    if (entry == u.host) return {};
    if (u.host.size() > entry.size() &&
        u.host.compare(u.host.size() - entry.size() - 1, entry.size() + 1, "." + entry) == 0) {
      return {};
    }
  }

  // Accept both "host:port" and "scheme://host:port".
  std::string p = proxy;
  if (p.rfind("http://", 0) == 0) p = p.substr(7);
  else if (p.rfind("https://", 0) == 0) p = p.substr(8);
  while (!p.empty() && p.back() == '/') p.pop_back();
  return p;
}

}  // namespace

Url parseUrl(const std::string& url) {
  Url u;
  auto schemeEnd = url.find("://");
  if (schemeEnd == std::string::npos) return u;
  u.scheme = url.substr(0, schemeEnd);
  if (u.scheme != "http" && u.scheme != "https") return u;

  auto hostStart = schemeEnd + 3;
  auto pathStart = url.find('/', hostStart);
  std::string hostPort = url.substr(hostStart, pathStart == std::string::npos
                                                   ? std::string::npos
                                                   : pathStart - hostStart);
  if (hostPort.empty()) return u;
  u.path = pathStart == std::string::npos ? "/" : url.substr(pathStart);

  auto colon = hostPort.find(':');
  if (colon == std::string::npos) {
    u.host = hostPort;
    u.port = u.scheme == "https" ? 443 : 80;
  } else {
    u.host = hostPort.substr(0, colon);
    try {
      u.port = std::stoi(hostPort.substr(colon + 1));
    } catch (...) {
      return u;
    }
  }
  u.valid = true;
  return u;
}

#ifdef _WIN32

namespace {

std::wstring widen(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
  return out;
}

std::string narrow(const wchar_t* s, int len) {
  if (len <= 0) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, s, len, nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s, len, &out[0], n, nullptr, nullptr);
  return out;
}

Response postWinHttp(const Url& u,
                     const std::vector<std::pair<std::string, std::string>>& headers,
                     const std::string& body,
                     int timeoutMs) {
  Response r;

  HINTERNET session =
      WinHttpOpen(L"StudyMate/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session) {
    r.error = "Не удалось инициализировать HTTP-клиент WinHTTP (код " +
              std::to_string(GetLastError()) + ").";
    return r;
  }
  WinHttpSetTimeouts(session, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

  // Honour HTTP(S)_PROXY / NO_PROXY environment variables (same semantics as curl).
  std::string proxy = proxyFor(u);
  std::wstring proxyWide;
  if (!proxy.empty()) {
    proxyWide = widen(proxy);
    WINHTTP_PROXY_INFO info{};
    info.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
    info.lpszProxy = &proxyWide[0];
    WinHttpSetOption(session, WINHTTP_OPTION_PROXY, &info, sizeof(info));
  }
  std::string viaProxy = proxy.empty() ? "" : " (через прокси " + proxy + ")";

  HINTERNET conn = WinHttpConnect(session, widen(u.host).c_str(),
                                  static_cast<INTERNET_PORT>(u.port), 0);
  if (!conn) {
    r.error = "Не удалось подключиться к серверу " + u.host + viaProxy + " (код " +
              std::to_string(GetLastError()) + ").";
    WinHttpCloseHandle(session);
    return r;
  }

  std::wstring path = widen(u.path);
  DWORD flags = u.scheme == "https" ? WINHTTP_FLAG_SECURE : 0;
  HINTERNET req = WinHttpOpenRequest(conn, L"POST", path.c_str(), nullptr,
                                     WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
  if (!req) {
    r.error = "Не удалось сформировать запрос к " + u.host + " (код " +
              std::to_string(GetLastError()) + ").";
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return r;
  }

  for (const auto& h : headers) {
    std::wstring line = widen(h.first + ": " + h.second);
    WinHttpAddRequestHeaders(req, line.c_str(),
                             static_cast<DWORD>(-1L), WINHTTP_ADDREQ_FLAG_ADD);
  }

  BOOL sent = WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                 (LPVOID)body.data(), (DWORD)body.size(),
                                 (DWORD)body.size(), 0);
  if (!sent || !WinHttpReceiveResponse(req, nullptr)) {
    DWORD code = GetLastError();
    if (code == ERROR_WINHTTP_TIMEOUT) {
      r.error = "Сервер не ответил за отведённое время (таймаут " +
                std::to_string(timeoutMs) + " мс)" + viaProxy + ".";
    } else if (code == ERROR_WINHTTP_CANNOT_CONNECT || code == ERROR_WINHTTP_NAME_NOT_RESOLVED) {
      r.error = "Нет соединения с сервером " + u.host + viaProxy +
                " (код " + std::to_string(code) + "). Проверьте интернет и адрес API.";
    } else {
      r.error = "Сетевая ошибка при обращении к " + u.host + viaProxy + " (код " +
                std::to_string(code) + ").";
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return r;
  }

  DWORD status = 0;
  DWORD statusSize = sizeof(status);
  WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                      WINHTTP_NO_HEADER_INDEX);
  r.status = static_cast<long>(status);

  // Expected body length (if the server provided one) helps detect truncation.
  DWORD expected = 0;
  bool hasExpected = WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                         WINHTTP_HEADER_NAME_BY_INDEX, &expected, &statusSize,
                                         WINHTTP_NO_HEADER_INDEX) != FALSE;

  std::string out;
  std::string chunk(8192, '\0');
  bool readFailed = false;
  DWORD readError = 0;
  for (;;) {
    DWORD read = 0;
    if (!WinHttpReadData(req, &chunk[0], (DWORD)chunk.size(), &read)) {
      readFailed = true;
      readError = GetLastError();
      break;
    }
    if (read == 0) break;
    out.append(chunk, 0, read);
  }

  if (readFailed) {
    r.error = "Обрыв соединения при чтении ответа сервера (код " + std::to_string(readError) + ")" +
              viaProxy + ".";
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return r;
  }
  if (hasExpected && expected > 0 && out.size() < (size_t)expected) {
    r.error = "Ответ сервера обрезан: получено " + std::to_string(out.size()) + " из " +
              std::to_string(expected) + " байт" + viaProxy + ".";
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return r;
  }

  r.body = out;
  r.transportOk = true;

  WinHttpCloseHandle(req);
  WinHttpCloseHandle(conn);
  WinHttpCloseHandle(session);
  return r;
}

}  // namespace

#else

namespace {

std::string shellQuote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  out += "'";
  return out;
}

Response postCurl(const Url& u,
                  const std::vector<std::pair<std::string, std::string>>& headers,
                  const std::string& body,
                  int timeoutMs) {
  Response r;
  std::string tmp = "/tmp/studymate_request.json";
  {
    std::ofstream f(tmp, std::ios::binary);
    if (!f) {
      r.error = "Не удалось создать временный файл для запроса.";
      return r;
    }
    f << body;
  }

  std::ostringstream cmd;
  cmd << "curl -sS --max-time " << (timeoutMs / 1000 + 1) << " -X POST";
  for (const auto& h : headers) {
    cmd << " -H " << shellQuote(h.first + ": " + h.second);
  }
  cmd << " --data-binary @" << tmp << " -w '\\n%{http_code}' " << shellQuote(u.scheme + "://" + u.host + (u.port == 80 || u.port == 443 ? "" : ":" + std::to_string(u.port)) + u.path);

  std::string output;
  FILE* pipe = popen(cmd.str().c_str(), "r");
  if (!pipe) {
    r.error = "Не удалось запустить curl для внешнего запроса.";
    return r;
  }
  std::array<char, 4096> buf{};
  while (fgets(buf.data(), (int)buf.size(), pipe)) output += buf.data();
  int code = pclose(pipe);
  (void)code;

  auto nl = output.rfind('\n');
  if (nl == std::string::npos) {
    r.error = "Пустой ответ внешнего HTTP-клиента (curl).";
    return r;
  }
  try {
    r.status = std::stol(output.substr(nl + 1));
  } catch (...) {
    r.status = 0;
  }
  r.body = output.substr(0, nl);
  if (r.status == 0) {
    r.error = "Не удалось разобрать ответ curl. Проверьте подключение к сети.";
    return r;
  }
  r.transportOk = true;
  return r;
}

#endif

Response post(const std::string& url,
              const std::vector<std::pair<std::string, std::string>>& headers,
              const std::string& body,
              int timeoutMs) {
  Url u = parseUrl(url);
  Response r;
  if (!u.valid) {
    r.error = "Некорректный URL API: " + url;
    return r;
  }
  if (timeoutMs <= 0) timeoutMs = 60000;
#ifdef _WIN32
  return postWinHttp(u, headers, body, timeoutMs);
#else
  return postCurl(u, headers, body, timeoutMs);
#endif
}

}  // namespace studymate::http