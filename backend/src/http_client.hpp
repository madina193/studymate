#pragma once

#include <string>
#include <utility>
#include <vector>

namespace studymate::http {

struct Url {
  bool valid = false;
  std::string scheme;
  std::string host;
  std::string path = "/";
  int port = 0;
};

struct Response {
  bool transportOk = false;  // request reached the server
  long status = 0;           // HTTP status code
  std::string body;
  std::string error;         // transport-level error description (Russian)
};

Url parseUrl(const std::string& url);

// POST JSON (or any body) with custom headers. timeoutMs applies to connect/receive.
Response post(const std::string& url,
              const std::vector<std::pair<std::string, std::string>>& headers,
              const std::string& body,
              int timeoutMs);

}  // namespace studymate::http