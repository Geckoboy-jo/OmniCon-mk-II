#include "OracleDB.hpp"

#include <cassert>
#include <iostream>
#include <mysql/mysql.h>
#include <sstream>

namespace {
MYSQL connection{};
MYSQL_RES queryResult{};
struct FakeClient {
  bool initFailure = false;
  bool optionFailure = false;
  bool connectionFailure = false;
  bool resultFailure = false;
  unsigned int error = 0;
  size_t failQuery = 0;
  size_t cancelQuery = 0;
  std::atomic<bool> *cancel = nullptr;
  size_t connections = 0;
  size_t closed = 0;
  size_t freed = 0;
  std::vector<mysql_option> options;
  std::vector<std::string> queries;
} fake;
} // namespace

extern "C" {
MYSQL *__wrap_mysql_init(MYSQL *value) {
  assert(!value);
  return fake.initFailure ? nullptr : &connection;
}
int __wrap_mysql_options(MYSQL *value, mysql_option option,
                         const void *argument) {
  assert(value == &connection &&
         *static_cast<const unsigned int *>(argument) == 2);
  fake.options.push_back(option);
  return fake.optionFailure ? 1 : 0;
}
MYSQL *__wrap_mysql_real_connect(MYSQL *value, const char *, const char *,
                                 const char *, const char *database,
                                 unsigned int port, const char *,
                                 unsigned long flags) {
  assert(value == &connection && std::string(database) == "omnicon" &&
         port == 13306 && flags == 0);
  ++fake.connections;
  return fake.connectionFailure ? nullptr : &connection;
}
int __wrap_mysql_real_query(MYSQL *value, const char *query,
                            unsigned long length) {
  assert(value == &connection);
  const std::string sql(query, length);
  assert(sql.rfind("SELECT ", 0) == 0 || sql.rfind("EXPLAIN INSERT ", 0) == 0 ||
         sql.rfind("EXPLAIN UPDATE ", 0) == 0);
  assert(sql.find("ANALYZE") == std::string::npos &&
         sql.find(';') == std::string::npos);
  fake.queries.push_back(sql);
  if (fake.cancel && fake.cancelQuery == fake.queries.size())
    *fake.cancel = true;
  return fake.failQuery == fake.queries.size() ? 1 : 0;
}
MYSQL_RES *__wrap_mysql_store_result(MYSQL *value) {
  assert(value == &connection);
  return fake.resultFailure ? nullptr : &queryResult;
}
void __wrap_mysql_free_result(MYSQL_RES *result) {
  assert(result == &queryResult);
  ++fake.freed;
}
void __wrap_mysql_close(MYSQL *value) {
  assert(value == &connection);
  ++fake.closed;
}
unsigned int __wrap_mysql_errno(MYSQL *value) {
  assert(value == &connection);
  return fake.error;
}
}

int main() {
  OracleDBConfig cfg;
  cfg.host = "database.test";
  cfg.user = "test-user";
  cfg.password = "synthetic-password-not-for-logs";
  std::atomic<bool> cancel{false};
  std::ostringstream diagnostics;
  auto *oldErrors = std::cerr.rdbuf(diagnostics.rdbuf());
  const auto run = [&] {
    const auto result = checkDatabaseAccess(cfg, cancel);
    assert(result.detail.find(cfg.password) == std::string::npos &&
           diagnostics.str().empty());
    return result;
  };
  auto result = run();
  assert(result.state == DatabaseAccessState::Ready && fake.closed == 1 &&
         fake.freed == 3 && fake.queries.size() == 3);
  assert(fake.queries[0].find("LIMIT 0") != std::string::npos);
  assert(fake.options == std::vector<mysql_option>({MYSQL_OPT_CONNECT_TIMEOUT,
                                                    MYSQL_OPT_READ_TIMEOUT,
                                                    MYSQL_OPT_WRITE_TIMEOUT}));

  fake = {};
  const auto password = cfg.password;
  cfg.password.clear();
  assert(checkDatabaseAccess(cfg, cancel).state ==
             DatabaseAccessState::Unconfigured &&
         fake.connections == 0);
  cfg.password = password;
  cfg.port = 65536;
  assert(run().state == DatabaseAccessState::Denied && fake.connections == 0);
  cfg.port = 13306;
  cancel = true;
  assert(run().state == DatabaseAccessState::Cancelled &&
         fake.connections == 0);
  cancel = false;

  for (unsigned int error : {1045u, 2003u}) {
    fake = {};
    fake.connectionFailure = true;
    fake.error = error;
    result = run();
    assert(result.state == (error == 1045 ? DatabaseAccessState::Denied
                                          : DatabaseAccessState::Unavailable));
    assert(fake.closed == 1 && fake.queries.empty() &&
           result.detail.find(std::to_string(error)) != std::string::npos);
  }
  for (size_t query : {size_t{1}, size_t{2}, size_t{3}}) {
    fake = {};
    fake.failQuery = query;
    fake.error = 1142;
    result = run();
    assert(result.state == DatabaseAccessState::Denied && fake.closed == 1 &&
           fake.queries.size() == query && fake.freed == query - 1);
  }
  fake = {};
  fake.failQuery = 2;
  fake.error = 1064;
  assert(run().state == DatabaseAccessState::Unverified &&
         fake.queries.size() == 2);
  fake = {};
  fake.optionFailure = true;
  assert(run().state != DatabaseAccessState::Ready && fake.closed == 1 &&
         fake.connections == 0);
  fake = {};
  fake.initFailure = true;
  assert(run().state == DatabaseAccessState::Unavailable &&
         fake.connections == 0);
  fake = {};
  fake.resultFailure = true;
  assert(run().state == DatabaseAccessState::Unverified && fake.closed == 1 &&
         fake.freed == 0);
  for (size_t query : {size_t{1}, size_t{3}}) {
    fake = {};
    fake.cancel = &cancel;
    fake.cancelQuery = query;
    assert(run().state == DatabaseAccessState::Cancelled &&
           fake.queries.size() == query && fake.closed == 1);
    cancel = false;
  }
  std::cerr.rdbuf(oldErrors);
  std::cout << "Database readiness tests passed.\n";
}
