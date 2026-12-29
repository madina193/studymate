#pragma once

#include "httplib.h"

namespace studymate::api {

// Registers all REST routes on the HTTP server.
void mount(httplib::Server& svr);

}  // namespace studymate::api