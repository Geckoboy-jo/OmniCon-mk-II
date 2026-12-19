#pragma once

#include <string>
#include <cstdint>
#include <optional>
#include <vector>
#include "QueuedDownload.hpp"

struct ShellNotification {
  uint64_t id = 0;
  std::string message;
  std::optional<QueuedDownload> retryDownload;
};

// Messages remain in session history after their notification expires.
void postShellMessage(const std::string &message);
void postShellMessage(const std::string &message, const QueuedDownload &retry);
std::vector<ShellNotification> shellNotificationHistory();
std::string redactShellDiagnostics(const std::string &text);

// Returns true and fills `out` while a message is still fresh.
bool currentShellMessage(std::string &out);
