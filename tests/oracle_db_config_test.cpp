#include "OracleDB.hpp"

#include <arpa/inet.h>
#include <atomic>
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

void clearConfig() {
  for (const char *key :
       {"ORACLE_APP_HOST", "ORACLE_APP_PORT", "ORACLE_APP_USER",
        "ORACLE_APP_SERVICE", "ORACLE_APP_PASSWORD", "DATABASE_PASSWORD"})
    assert(unsetenv(key) == 0);
}

void checkTcpProbe() {
  const int server = socket(AF_INET, SOCK_STREAM, 0);
  assert(server >= 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(bind(server, reinterpret_cast<sockaddr *>(&address),
              sizeof(address)) == 0);
  assert(listen(server, 2) == 0);
  socklen_t addressLength = sizeof(address);
  assert(getsockname(server, reinterpret_cast<sockaddr *>(&address),
                     &addressLength) == 0);

  std::atomic<int> connections{0};
  std::thread acceptor([&] {
    for (int i = 0; i < 2; ++i) {
      pollfd event{server, POLLIN, 0};
      if (poll(&event, 1, 8000) <= 0)
        break;
      const int client = accept(server, nullptr, nullptr);
      if (client < 0)
        break;
      ++connections;
      close(client);
    }
  });

  OracleDBConfig cfg;
  cfg.host = "127.0.0.1";
  cfg.port = ntohs(address.sin_port);
  cfg.password = "test-password";
  assert(!oracleExecute(cfg, "SELECT 1"));
  acceptor.join();
  close(server);
  assert(connections == 2);
}

} // namespace

int main() {
  std::string pathTemplate =
      (std::filesystem::temp_directory_path() / "omnicon-db-test-XXXXXX")
          .string();
  std::vector<char> pathBuffer(pathTemplate.begin(), pathTemplate.end());
  pathBuffer.push_back('\0');
  char *temp = mkdtemp(pathBuffer.data());
  assert(temp != nullptr);
  const std::filesystem::path home(temp);
  const auto ociDir = home / ".oci";
  const auto envFile = ociDir / "omnicon_env";
  assert(std::filesystem::create_directory(ociDir));
  {
    std::ofstream out(envFile);
    assert(out);
    out << "export ORACLE_APP_HOST='file-db'\n"
           "export ORACLE_APP_PORT='43306'\n"
           "export ORACLE_APP_USER='file-user'\n"
           "export ORACLE_APP_SERVICE='file-service'\n"
           "export ORACLE_APP_PASSWORD='file-password'\n";
  }

  clearConfig();
  assert(setenv("HOME", home.c_str(), 1) == 0);
  assert(setenv("DATABASE_PASSWORD", "<runtime-password>", 1) == 0);
  auto cfg = promptOracleConfig();
  assert(cfg.host == "file-db");
  assert(cfg.port == 43306);
  assert(cfg.user == "file-user");
  assert(cfg.service == "file-service");
  assert(cfg.password == "<runtime-password>");

  cfg = promptOracleConfig();
  assert(cfg.password == "<runtime-password>");

  assert(setenv("ORACLE_APP_HOST", "runtime-db", 1) == 0);
  assert(setenv("ORACLE_APP_PASSWORD", "preferred-password", 1) == 0);
  cfg = promptOracleConfig();
  assert(cfg.host == "runtime-db");
  assert(cfg.password == "preferred-password");

  for (const char *port :
       {"0", "65536", "999999999999999999999", "<13306>", "13306invalid"}) {
    assert(setenv("ORACLE_APP_PORT", port, 1) == 0);
    bool invalidPort = false;
    try {
      promptOracleConfig();
    } catch (const std::invalid_argument &) {
      invalidPort = true;
    }
    assert(invalidPort);
  }
  for (const char *port : {"1", "65535"}) {
    assert(setenv("ORACLE_APP_PORT", port, 1) == 0);
    assert(promptOracleConfig().port == std::stoi(port));
  }

  clearConfig();
  cfg = promptOracleConfig();
  assert(cfg.password == "file-password");
  assert(setenv("DATABASE_PASSWORD", "new-runtime-password", 1) == 0);
  cfg = promptOracleConfig();
  assert(cfg.password == "new-runtime-password");

  clearConfig();
  {
    std::ofstream out(envFile);
    assert(out);
    out << "DATABASE_PASSWORD='file-alias-password'\n";
  }
  cfg = promptOracleConfig();
  assert(cfg.password == "file-alias-password");

  clearConfig();
  assert(unsetenv("HOME") == 0);
  assert(setenv("DATABASE_PASSWORD", "runtime-password", 1) == 0);
  cfg = promptOracleConfig();
  assert(cfg.host == "147.224.62.87");
  assert(cfg.port == 13306);
  assert(cfg.user == "omnicon");
  assert(cfg.service == "omnicon");
  assert(cfg.password == "runtime-password");

  clearConfig();
  std::istringstream input("prompted-password\n");
  std::streambuf *original = std::cin.rdbuf(input.rdbuf());
  cfg = promptOracleConfig();
  std::cin.rdbuf(original);
  assert(cfg.password.empty());
  assert(input.peek() == 'p');

  const auto marker = home / "injected";
  cfg.host = "invalid'; touch " + marker.string() + "; #";
  assert(!oracleExecute(cfg, "SELECT 1"));
  assert(!std::filesystem::exists(marker));
  checkTcpProbe();

  assert(std::filesystem::remove(envFile));
  assert(std::filesystem::remove(ociDir));
  assert(std::filesystem::remove(home));
  std::cout << "Database configuration tests passed.\n";
}
