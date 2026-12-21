#include "ShellMessage.hpp"

#include <chrono>
#include <deque>
#include <iostream>
#include <mutex>
#include <regex>

namespace {
std::mutex g_mutex;
std::string g_message;
std::chrono::steady_clock::time_point g_postedAt;
constexpr std::chrono::seconds kLifetime{8};
std::deque<ShellNotification> g_history;
uint64_t g_nextId = 1;

void publish(const std::string &message,
             const std::optional<QueuedDownload> &retry,
             const std::optional<ShellRecoveryAction> &recovery,
             const std::optional<SystemType> &launcherSetup) {
  const std::string safeMessage = redactShellDiagnostics(message);
  std::cerr << "[Shell] " << safeMessage << "\n";
  std::lock_guard<std::mutex> lock(g_mutex);
  g_message = safeMessage;
  g_postedAt = std::chrono::steady_clock::now();
  g_history.push_front(
      {g_nextId++, safeMessage, retry, recovery, launcherSetup});
  if (g_history.size() > 100)
    g_history.pop_back();
}
} // namespace

std::string redactShellDiagnostics(const std::string &text) {
  static const std::regex authorization(
      R"((authorization\s*[:=]\s*(?:bearer|basic)\s+)[^\s,;"']+)",
      std::regex::icase);
  static const std::regex credentials(
      R"(((?:[a-z0-9_-]*(?:password|passwd|token|api[\s_-]?key|secret|code[_-]?verifier)|authorization)\s*["']?\s*[:=]\s*)("[^"]*"|'[^']*'|[^&\s,;]+))",
      std::regex::icase);
  static const std::regex userInfo(R"((https?://)[^/\s]+@)", std::regex::icase);
  static const std::regex oauthCode(R"(([?&](?:code|verifier)=)[^&\s]+)",
                                    std::regex::icase);
  std::string safe = std::regex_replace(text, authorization, "$1[redacted]");
  safe = std::regex_replace(safe, credentials, "$1[redacted]");
  safe = std::regex_replace(safe, userInfo, "$1[redacted]@");
  return std::regex_replace(safe, oauthCode, "$1[redacted]");
}

void postShellMessage(const std::string &message) {
  publish(message, std::nullopt, std::nullopt, std::nullopt);
}

void postShellMessage(const std::string &message, const QueuedDownload &retry) {
  publish(message, retry, std::nullopt, std::nullopt);
}

void postShellMessage(const std::string &message,
                      ShellRecoveryAction recovery) {
  publish(message, std::nullopt, recovery, std::nullopt);
}

void postShellMessage(const std::string &message, SystemType launcherSetup) {
  publish(message, std::nullopt, std::nullopt, launcherSetup);
}

std::vector<ShellNotification> shellNotificationHistory() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return {g_history.begin(), g_history.end()};
}

bool currentShellMessage(std::string &out) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_message.empty() ||
      std::chrono::steady_clock::now() - g_postedAt > kLifetime)
    return false;
  out = g_message;
  return true;
}
