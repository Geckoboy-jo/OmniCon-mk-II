#include "OracleDB.hpp"

#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <mysql/mysql.h>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

// ─── helpers ──────────────────────────────────────────────────────────────

// Passwords stay separate so process environment values take precedence.
static std::pair<std::string, std::string> loadOmniconEnv() {
  std::pair<std::string, std::string> passwords;
  const char *home = std::getenv("HOME");
  if (!home)
    return passwords;
  std::ifstream f(std::string(home) + "/.oci/omnicon_env");
  if (!f)
    return passwords;
  std::string line;
  while (std::getline(f, line)) {
    size_t p = line.find_first_not_of(" \t");
    if (p == std::string::npos || line[p] == '#')
      continue;
    line = line.substr(p);
    if (line.substr(0, 7) == "export ")
      line = line.substr(7);
    auto eq = line.find('=');
    if (eq == std::string::npos)
      continue;
    std::string key = line.substr(0, eq);
    std::string val = line.substr(eq + 1);
    if (val.size() >= 2 && ((val.front() == '\'' && val.back() == '\'') ||
                            (val.front() == '"' && val.back() == '"')))
      val = val.substr(1, val.size() - 2);
    if (key == "ORACLE_APP_PASSWORD")
      passwords.first = val;
    else if (key == "DATABASE_PASSWORD")
      passwords.second = val;
    else if (!std::getenv(key.c_str()))
      setenv(key.c_str(), val.c_str(), 0);
  }
  return passwords;
}

// Returns true if host:port is TCP-reachable within timeout_sec seconds.
static bool mysqlPortOpen(const std::string &host, int port,
                          int timeout_sec = 5) {
  std::string quotedHost = "'";
  for (char c : host)
    quotedHost += c == '\'' ? "'\\''" : std::string(1, c);
  quotedHost += "'";
  std::string cmd = "timeout " + std::to_string(timeout_sec) +
                    " bash -c 'echo > \"/dev/tcp/$1/$2\"' _ " + quotedHost +
                    " " + std::to_string(port) + " 2>/dev/null";
  return std::system(cmd.c_str()) == 0;
}

// Returns true if s is non-empty and not a <placeholder>.
static bool isValidEnvValue(const char *s) {
  if (!s || s[0] == '\0')
    return false;
  std::string v(s);
  return !(v.front() == '<' && v.back() == '>');
}

// Open a MySQL connection. Caller must mysql_close() the result.
static MYSQL *mysqlConnect(const OracleDBConfig &cfg, unsigned int timeout = 5,
                           unsigned int *failure = nullptr) {
  if (failure)
    *failure = 0;
  if (cfg.password.empty()) {
    if (!failure)
      std::cerr << "[MySQL] Database password is not configured; set "
                   "ORACLE_APP_PASSWORD or DATABASE_PASSWORD.\n";
    return nullptr;
  }
  MYSQL *conn = mysql_init(nullptr);
  if (!conn)
    return nullptr;
  if (mysql_options(conn, MYSQL_OPT_CONNECT_TIMEOUT, &timeout) != 0 ||
      mysql_options(conn, MYSQL_OPT_READ_TIMEOUT, &timeout) != 0 ||
      mysql_options(conn, MYSQL_OPT_WRITE_TIMEOUT, &timeout) != 0) {
    if (failure)
      *failure = mysql_errno(conn);
    else
      std::cerr << "[MySQL] Cannot configure connection timeouts.\n";
    mysql_close(conn);
    return nullptr;
  }
  const char *db = cfg.service.empty() ? "omnicon" : cfg.service.c_str();
  if (!mysql_real_connect(conn, cfg.host.c_str(), cfg.user.c_str(),
                          cfg.password.c_str(), db,
                          static_cast<unsigned int>(cfg.port), nullptr, 0)) {
    const unsigned int errNo = mysql_errno(conn);
    if (failure)
      *failure = errNo;
    else
      std::cerr << "[MySQL] Connect failed: " << mysql_error(conn) << "\n";
    if (!failure && errNo == 2013) {
      std::cerr << "[MySQL] The connection was closed or reset during login. "
                   "Check local and network security filters, server logs, "
                   "and account host grants. An administrator can run "
                   "sql/grant_omnicon_remote.sh on the DB server to "
                   "grant access after verifying the password.\n";
    }
    mysql_close(conn);
    return nullptr;
  }
  return conn;
}

DatabaseAccessResult checkDatabaseAccess(const OracleDBConfig &cfg,
                                         const std::atomic<bool> &cancel) {
  if (cancel)
    return {DatabaseAccessState::Cancelled, "Database check cancelled."};
  if (cfg.host.empty() || cfg.user.empty() || cfg.password.empty())
    return {DatabaseAccessState::Unconfigured,
            "Remote library database is not configured. Set ORACLE_APP_HOST, "
            "ORACLE_APP_USER and ORACLE_APP_PASSWORD (or DATABASE_PASSWORD). "
            "Local games and saves do not require it."};
  if (cfg.port < 1 || cfg.port > 65535)
    return {DatabaseAccessState::Denied,
            "Database port must be between 1 and 65535."};
  const auto failureState = [](unsigned int code) {
    switch (code) {
    case 1044:
    case 1045:
    case 1049:
    case 1054:
    case 1142:
    case 1143:
    case 1146:
      return DatabaseAccessState::Denied;
    case 2002:
    case 2003:
    case 2005:
    case 2006:
    case 2013:
      return DatabaseAccessState::Unavailable;
    default:
      return DatabaseAccessState::Unverified;
    }
  };
  const auto start = std::chrono::steady_clock::now();
  unsigned int error = 0;
  std::unique_ptr<MYSQL, decltype(&mysql_close)> connection(
      mysqlConnect(cfg, 2, &error), mysql_close);
  if (!connection)
    return {
        error ? failureState(error) : DatabaseAccessState::Unavailable,
        "Cannot establish database access (client error " +
            std::to_string(error) +
            "). Check configuration, server availability and account grants. "
            "Credentials and server error text are not included."};
  std::ostringstream detail;
  detail << "Authenticated to the configured database. Checking existing GAMES "
            "table permissions; no rows, schema or grants are changed.\n";
  const std::pair<const char *, const char *> probes[] = {
      {"SELECT", "SELECT ID,NAME,DOWNLOAD_URL,COVER_URL,SYSTEM_NAME,STATUS,"
                 "LOCAL_PATH,SIZE_BYTES,LAST_PLAYED FROM GAMES LIMIT 0"},
      {"INSERT", "EXPLAIN INSERT INTO GAMES"
                 "(NAME,DOWNLOAD_URL,COVER_URL,SYSTEM_NAME,STATUS,SIZE_BYTES) "
                 "VALUES('__omnicon_readiness__','','','PC','remote',0)"},
      {"UPDATE",
       "EXPLAIN UPDATE GAMES SET STATUS=STATUS,LOCAL_PATH=LOCAL_PATH,"
       "DOWNLOAD_URL=DOWNLOAD_URL,LAST_PLAYED=LAST_PLAYED WHERE ID=0"}};
  for (const auto &probe : probes) {
    if (cancel)
      return {DatabaseAccessState::Cancelled, "Database check cancelled."};
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(6))
      return {DatabaseAccessState::Unverified,
              detail.str() + "Check budget exhausted; remaining permissions "
                             "are unverified. Refresh to retry."};
    if (mysql_real_query(connection.get(), probe.second,
                         std::strlen(probe.second)) != 0) {
      error = mysql_errno(connection.get());
      return {
          failureState(error),
          detail.str() + probe.first +
              " permission could not be verified (SQL error " +
              std::to_string(error) +
              "). Check grants/table schema. Servers "
              "without EXPLAIN support for this statement (including MariaDB "
              "for INSERT) remain unverified; later probes were not run."};
    }
    std::unique_ptr<MYSQL_RES, decltype(&mysql_free_result)> result(
        mysql_store_result(connection.get()), mysql_free_result);
    if (!result)
      return {DatabaseAccessState::Unverified,
              detail.str() + "Cannot read " + probe.first +
                  " permission-check results."};
    detail << probe.first << ": verified"
           << (std::string(probe.first) == "SELECT"
                   ? " by a zero-row query.\n"
                   : " by EXPLAIN only (not executed).\n");
  }
  if (cancel)
    return {DatabaseAccessState::Cancelled, "Database check cancelled."};
  detail
      << "Checks reflect current effective privileges, including active roles. "
         "CREATE/DELETE grants, future schema changes and server-side "
         "read-only/storage restrictions are not certified.";
  return {DatabaseAccessState::Ready, detail.str()};
}

// ─── public API ───────────────────────────────────────────────────────────

OracleDBConfig promptOracleConfig() {
  const auto file_passwords = loadOmniconEnv();

  OracleDBConfig cfg;
  const char *env_user = std::getenv("ORACLE_APP_USER");
  const char *env_pass = std::getenv("ORACLE_APP_PASSWORD");
  if (!env_pass || !*env_pass)
    env_pass = std::getenv("DATABASE_PASSWORD");
  const char *env_host = std::getenv("ORACLE_APP_HOST");
  const char *env_service = std::getenv("ORACLE_APP_SERVICE");

  const char *env_port = std::getenv("ORACLE_APP_PORT");

  std::cout << "MySQL DB configuration:\n";
  if (isValidEnvValue(env_host)) {
    cfg.host = env_host;
    std::cout << "  Host: " << cfg.host << " (from ORACLE_APP_HOST)\n";
  } else {
    cfg.host = "147.224.62.87";
    std::cout << "  Host: " << cfg.host << " (default)\n";
  }

  if (env_port && *env_port) {
    const char *end = env_port + std::strlen(env_port);
    int port = 0;
    const auto parsed = std::from_chars(env_port, end, port);
    if (parsed.ec != std::errc{} || parsed.ptr != end || port < 1 ||
        port > 65535)
      throw std::invalid_argument(
          "ORACLE_APP_PORT must be an integer between 1 and 65535");
    cfg.port = port;
  }

  if (isValidEnvValue(env_service) && std::string(env_service) != "XE" &&
      std::string(env_service) != "FREE")
    cfg.service = env_service;
  else
    cfg.service = "omnicon";

  if (isValidEnvValue(env_user))
    cfg.user = env_user;
  else
    cfg.user = "omnicon";

  if (env_pass && *env_pass)
    cfg.password = env_pass;
  else if (!file_passwords.first.empty())
    cfg.password = file_passwords.first;
  else if (!file_passwords.second.empty())
    cfg.password = file_passwords.second;
  else
    std::cerr << "[MySQL] No games database password configured; set "
                 "ORACLE_APP_PASSWORD or DATABASE_PASSWORD to enable it.\n";

  return cfg;
}

bool oracleExecute(const OracleDBConfig &cfg, const std::string &sql) {
  if (!mysqlPortOpen(cfg.host, cfg.port)) {
    std::cerr << "[MySQL] " << cfg.host << ":" << cfg.port
              << " unreachable — skipping.\n";
    return false;
  }
  MYSQL *conn = mysqlConnect(cfg);
  if (!conn)
    return false;
  bool ok = (mysql_real_query(conn, sql.c_str(),
                              static_cast<unsigned long>(sql.size())) == 0);
  if (!ok)
    std::cerr << "[MySQL] Execute failed: " << mysql_error(conn) << "\n";
  mysql_close(conn);
  return ok;
}

bool createGamesTable(const OracleDBConfig &cfg) {
  static const char *ddl = "CREATE TABLE IF NOT EXISTS GAMES ("
                           "  ID INT AUTO_INCREMENT PRIMARY KEY,"
                           "  NAME VARCHAR(255),"
                           "  DOWNLOAD_URL TEXT,"
                           "  COVER_URL TEXT,"
                           "  SYSTEM_NAME VARCHAR(255),"
                           "  STATUS VARCHAR(32),"
                           "  LOCAL_PATH VARCHAR(1024),"
                           "  SIZE_BYTES BIGINT,"
                           "  CREATED_AT DATETIME DEFAULT NOW(),"
                           "  LAST_PLAYED DATETIME"
                           ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";
  return oracleExecute(cfg, ddl);
}

bool insertGameEntry(const OracleDBConfig &cfg, const std::string &name,
                     const std::string &download_url,
                     const std::string &cover_url, const std::string &system,
                     long long size_bytes) {
  if (!mysqlPortOpen(cfg.host, cfg.port))
    return false;
  MYSQL *conn = mysqlConnect(cfg);
  if (!conn)
    return false;

  auto esc = [&](const std::string &s) -> std::string {
    std::vector<char> buf(s.size() * 2 + 1);
    mysql_real_escape_string(conn, buf.data(), s.c_str(),
                             static_cast<unsigned long>(s.size()));
    return std::string(buf.data());
  };

  std::ostringstream sql;
  sql << "INSERT INTO "
         "GAMES(NAME,DOWNLOAD_URL,COVER_URL,SYSTEM_NAME,STATUS,SIZE_BYTES)"
         " VALUES('"
      << esc(name) << "','" << esc(download_url) << "','" << esc(cover_url)
      << "','" << esc(system) << "','remote'," << size_bytes << ")";

  const std::string q = sql.str();
  bool ok = (mysql_real_query(conn, q.c_str(),
                              static_cast<unsigned long>(q.size())) == 0);
  if (!ok)
    std::cerr << "[MySQL] Insert failed: " << mysql_error(conn) << "\n";
  mysql_close(conn);
  return ok;
}

bool queryGameImportKeys(const OracleDBConfig &cfg, GameImportKeys &keys) {
  keys.clear();
  if (!mysqlPortOpen(cfg.host, cfg.port)) {
    std::cerr
        << "[MySQL] Cannot check existing imports: database unreachable.\n";
    return false;
  }
  MYSQL *conn = mysqlConnect(cfg);
  if (!conn)
    return false;
  const char *sql = "SELECT IFNULL(SYSTEM_NAME,''),DOWNLOAD_URL FROM GAMES "
                    "WHERE DOWNLOAD_URL IS NOT NULL AND DOWNLOAD_URL <> ''";
  if (mysql_real_query(conn, sql, std::strlen(sql)) != 0) {
    std::cerr << "[MySQL] Cannot check existing imports: " << mysql_error(conn)
              << "\n";
    mysql_close(conn);
    return false;
  }
  MYSQL_RES *result = mysql_store_result(conn);
  if (!result) {
    std::cerr << "[MySQL] Cannot read existing imports: " << mysql_error(conn)
              << "\n";
    mysql_close(conn);
    return false;
  }
  while (MYSQL_ROW row = mysql_fetch_row(result))
    keys.emplace(row[0] ? row[0] : "", row[1] ? row[1] : "");
  const bool ok = mysql_errno(conn) == 0;
  if (!ok) {
    std::cerr << "[MySQL] Existing-import read failed: " << mysql_error(conn)
              << "\n";
    keys.clear();
  }
  mysql_free_result(result);
  mysql_close(conn);
  return ok;
}

bool updateGameLocalPath(const OracleDBConfig &cfg, int id,
                         const std::string &localPath) {
  if (!mysqlPortOpen(cfg.host, cfg.port))
    return false;
  MYSQL *conn = mysqlConnect(cfg);
  if (!conn)
    return false;

  auto esc = [&](const std::string &s) -> std::string {
    std::vector<char> buf(s.size() * 2 + 1);
    mysql_real_escape_string(conn, buf.data(), s.c_str(),
                             static_cast<unsigned long>(s.size()));
    return std::string(buf.data());
  };

  std::ostringstream sql;
  sql << "UPDATE GAMES SET STATUS='downloaded',LOCAL_PATH='" << esc(localPath)
      << "',LAST_PLAYED=NULL WHERE ID=" << id;

  const std::string q = sql.str();
  bool ok = (mysql_real_query(conn, q.c_str(),
                              static_cast<unsigned long>(q.size())) == 0);
  if (!ok)
    std::cerr << "[MySQL] Update failed: " << mysql_error(conn) << "\n";
  mysql_close(conn);
  return ok;
}

bool markGameFailed(const OracleDBConfig &cfg, int id) {
  if (id <= 0)
    return false;
  if (!mysqlPortOpen(cfg.host, cfg.port))
    return false;
  MYSQL *conn = mysqlConnect(cfg);
  if (!conn)
    return false;
  std::ostringstream sql;
  sql << "UPDATE GAMES SET STATUS='failed' WHERE ID=" << id;
  const std::string q = sql.str();
  bool ok = (mysql_real_query(conn, q.c_str(),
                              static_cast<unsigned long>(q.size())) == 0);
  if (!ok)
    std::cerr << "[MySQL] markGameFailed: " << mysql_error(conn) << "\n";
  mysql_close(conn);
  return ok;
}

bool updateGameDownloadUrl(const OracleDBConfig &cfg, int id,
                           const std::string &newUrl) {
  if (id <= 0 || newUrl.empty())
    return false;
  if (!mysqlPortOpen(cfg.host, cfg.port))
    return false;
  MYSQL *conn = mysqlConnect(cfg);
  if (!conn)
    return false;

  auto esc = [&](const std::string &s) -> std::string {
    std::vector<char> buf(s.size() * 2 + 1);
    mysql_real_escape_string(conn, buf.data(), s.c_str(),
                             static_cast<unsigned long>(s.size()));
    return std::string(buf.data());
  };

  std::ostringstream sql;
  sql << "UPDATE GAMES SET DOWNLOAD_URL='" << esc(newUrl)
      << "' WHERE ID=" << id;
  const std::string q = sql.str();
  bool ok = (mysql_real_query(conn, q.c_str(),
                              static_cast<unsigned long>(q.size())) == 0);
  if (!ok)
    std::cerr << "[MySQL] updateGameDownloadUrl: " << mysql_error(conn) << "\n";
  else
    std::cout << "[DB] Updated DOWNLOAD_URL for game id=" << id << "\n";
  mysql_close(conn);
  return ok;
}

bool queryGames(const OracleDBConfig &cfg, std::vector<OracleGameRow> &rows) {
  rows.clear();
  if (!mysqlPortOpen(cfg.host, cfg.port)) {
    std::cerr << "[DB] Cannot reach " << cfg.host << ":" << cfg.port
              << " — Oracle games will not appear in library.\n";
    return false;
  }

  MYSQL *conn = mysqlConnect(cfg);
  if (!conn)
    return false;

  static const char *query =
      "SELECT ID,NAME,IFNULL(DOWNLOAD_URL,''),IFNULL(COVER_URL,''),"
      "IFNULL(SYSTEM_NAME,''),IFNULL(STATUS,'remote'),IFNULL(LOCAL_PATH,'')"
      " FROM GAMES WHERE STATUS!='failed'";

  if (mysql_real_query(conn, query,
                       static_cast<unsigned long>(strlen(query))) != 0) {
    std::cerr << "[DB] Query failed: " << mysql_error(conn) << "\n";
    mysql_close(conn);
    return false;
  }

  MYSQL_RES *res = mysql_use_result(conn);
  if (!res) {
    mysql_close(conn);
    return false;
  }

  MYSQL_ROW mrow;
  while ((mrow = mysql_fetch_row(res))) {
    OracleGameRow r;
    try {
      r.id = std::stoi(mrow[0] ? mrow[0] : "0");
    } catch (...) {
      continue;
    }
    r.name = mrow[1] ? mrow[1] : "";
    r.downloadUrl = mrow[2] ? mrow[2] : "";
    r.coverUrl = mrow[3] ? mrow[3] : "";
    r.systemName = mrow[4] ? mrow[4] : "";
    r.status = mrow[5] ? mrow[5] : "remote";
    r.localPath = mrow[6] ? mrow[6] : "";
    rows.push_back(std::move(r));
  }

  mysql_free_result(res);
  mysql_close(conn);
  std::cout << "[DB] queryGames: fetched " << rows.size() << " row(s).\n";
  return true;
}
