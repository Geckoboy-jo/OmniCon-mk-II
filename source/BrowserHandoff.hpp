#pragma once

#include <string>
#include <sys/types.h>

namespace browser_handoff {
enum class Status { Opening, Accepted, Failed };
pid_t open(const std::string &url, std::string &error);
Status poll(pid_t pid, std::string &error);
} // namespace browser_handoff
