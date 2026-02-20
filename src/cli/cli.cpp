// src/cli/cli.cpp
// SchichtID CLI — Identity Fabric Control Plane v2.0
// 110+ commands for managing all SchichtID microservices.
//
// Build: cmake --build build --target schichtid
// Usage:
//   ./schichtid                      # interactive REPL
//   ./schichtid --env file.env       # load env file
//   ./schichtid status               # one-shot command
//   ./schichtid --json status        # JSON output

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include <pqxx/pqxx>

#if !defined(_WIN32)
  #include <unistd.h>
  #include <csignal>
#endif

// =====================
// Globals
// =====================
static bool g_color   = true;
static bool g_json    = false;
static bool g_verbose = false;
static std::atomic<bool> g_running{true};

// =====================
// ANSI helpers
// =====================
static bool is_tty() {
#if defined(_WIN32)
  return true;
#else
  return ::isatty(STDOUT_FILENO);
#endif
}

static std::string ansi(const std::string& s, const char* code) {
  if (!g_color) return s;
  return std::string("\033[") + code + "m" + s + "\033[0m";
}
static std::string bold(const std::string& s)    { return ansi(s, "1"); }
static std::string dim(const std::string& s)     { return ansi(s, "2"); }
static std::string red(const std::string& s)     { return ansi(s, "31"); }
static std::string green(const std::string& s)   { return ansi(s, "32"); }
static std::string yellow(const std::string& s)  { return ansi(s, "33"); }
static std::string blue(const std::string& s)    { return ansi(s, "34"); }
static std::string magenta(const std::string& s) { return ansi(s, "35"); }
static std::string cyan(const std::string& s)    { return ansi(s, "36"); }

static std::string clear_screen_seq() { return g_color ? "\033[2J\033[H" : ""; }

// =====================
// Utils
// =====================
static std::string trim(std::string s) {
  auto is_ws = [](unsigned char c){ return std::isspace(c); };
  while (!s.empty() && is_ws((unsigned char)s.front())) s.erase(s.begin());
  while (!s.empty() && is_ws((unsigned char)s.back())) s.pop_back();
  return s;
}

static std::vector<std::string> split_ws(const std::string& line) {
  std::istringstream iss(line);
  std::vector<std::string> parts;
  std::string x;
  while (iss >> x) parts.push_back(x);
  return parts;
}

static std::vector<std::string> split_char(const std::string& s, char delim) {
  std::vector<std::string> out;
  std::istringstream iss(s);
  std::string tok;
  while (std::getline(iss, tok, delim)) out.push_back(trim(tok));
  return out;
}

static std::string join_from(const std::vector<std::string>& parts, size_t i) {
  std::string out;
  for (size_t k = i; k < parts.size(); k++) {
    if (k > i) out += " ";
    out += parts[k];
  }
  return out;
}

static std::string pad_right(const std::string& s, size_t w) {
  if (s.size() >= w) return s;
  return s + std::string(w - s.size(), ' ');
}

static int sh(const std::string& cmd) {
  return std::system(cmd.c_str());
}

static std::string exec_capture(const std::string& cmd) {
  std::string out;
#if defined(_WIN32)
  FILE* p = _popen(cmd.c_str(), "r");
#else
  FILE* p = popen(cmd.c_str(), "r");
#endif
  if (!p) return out;
  char buf[4096];
  while (std::fgets(buf, sizeof(buf), p)) out += buf;
#if defined(_WIN32)
  _pclose(p);
#else
  pclose(p);
#endif
  return out;
}

static double to_double_safe(const std::string& s, double def = 0.0) {
  try { return std::stod(s); } catch (...) { return def; }
}

static std::string getenv_s(const std::string& k) {
  const char* v = std::getenv(k.c_str());
  return (v && *v) ? std::string(v) : std::string();
}

static std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c){ return (char)std::tolower(c); });
  return s;
}

static int safe_stoi(const std::string& s, int def = 0) {
  try { return s.empty() ? def : std::stoi(s); } catch (...) { return def; }
}

// =====================
// Env file loader
// =====================
static std::map<std::string, std::string> load_env_file_optional(const std::string& path) {
  std::map<std::string, std::string> env;
  std::ifstream f(path);
  if (!f) return env;
  std::string line;
  while (std::getline(f, line)) {
    // Strip inline comments after value (e.g. VALUE=foo  # comment)
    auto hash = line.find('#');
    if (hash != std::string::npos) {
      // Only strip if it's not inside quotes
      bool in_q = false;
      for (size_t i = 0; i < hash; i++)
        if (line[i] == '"' || line[i] == '\'') in_q = !in_q;
      if (!in_q) line = line.substr(0, hash);
    }
    line = trim(line);
    if (line.empty()) continue;
    auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = trim(line.substr(0, eq));
    std::string v = trim(line.substr(eq + 1));
    if (k.empty()) continue;
    // Strip surrounding quotes
    if (v.size() >= 2 &&
        ((v.front() == '"' && v.back() == '"') ||
         (v.front() == '\'' && v.back() == '\'')))
      v = v.substr(1, v.size() - 2);
    env[k] = v;
  }
  return env;
}

// Look up key: file_env first, then process env, then default
static std::string getv(const std::map<std::string, std::string>& file_env,
                        const std::string& k, const std::string& def = "") {
  auto it = file_env.find(k);
  if (it != file_env.end() && !it->second.empty()) return it->second;
  auto pv = getenv_s(k);
  if (!pv.empty()) return pv;
  return def;
}

// Multi-key lookup: try each key in order, return first non-empty
static std::string getv_multi(const std::map<std::string, std::string>& fe,
                               std::initializer_list<const char*> keys,
                               const std::string& def = "") {
  for (auto k : keys) {
    auto v = getv(fe, k);
    if (!v.empty()) return v;
  }
  return def;
}

// =====================
// Services registry
// =====================
struct Svc {
  std::string key;
  std::string label;       // display label
  std::string container;
  std::string port_env;
  std::string def_port;
};

static std::vector<Svc> services() {
  return {
    {"auth",     "Auth",     "schichtid-auth",     "SCHICHTID_AUTH_PORT",     "18081"},
    {"identity", "Identity", "schichtid-identity", "SCHICHTID_IDENTITY_PORT", "18082"},
    {"totp",     "TOTP",     "schichtid-totp",     "SCHICHTID_TOTP_PORT",     "18083"},
    {"oauth",    "OAuth",    "schichtid-oauth",    "SCHICHTID_OAUTH_PORT",    "18084"},
    {"keys",     "Keys",     "schichtid-keys",     "SCHICHTID_KEYS_PORT",     "18085"},
    {"audit",    "Audit",    "schichtid-audit",    "SCHICHTID_AUDIT_PORT",    "18086"},
    {"mail",     "Mail",     "schichtid-mail",     "SCHICHTID_MAIL_PORT",     "1888"},
    {"login",    "Login UI", "schichtid-login",    "SCHICHTID_LOGIN_PORT",    "18088"},
  };
}

// =====================
// Docker state
// =====================
struct StateInfo { std::string state; std::string health; };

static StateInfo inspect_state(const std::string& container) {
  StateInfo si;
  std::string cmd =
    "docker inspect -f '{{.State.Status}}|{{if .State.Health}}{{.State.Health.Status}}{{else}}none{{end}}' "
    + container + " 2>/dev/null";
  auto out = trim(exec_capture(cmd));
  if (out.empty()) { si.state = "missing"; si.health = "none"; return si; }
  auto bar = out.find('|');
  if (bar == std::string::npos) { si.state = out; si.health = "none"; return si; }
  si.state  = out.substr(0, bar);
  si.health = out.substr(bar + 1);
  return si;
}

static std::string badge_state(const StateInfo& si) {
  if (si.state == "running") return green("RUNNING");
  if (si.state == "exited" || si.state == "dead") return red("DOWN   ");
  if (si.state == "missing") return red("MISSING");
  if (si.state == "created") return yellow("CREATED");
  if (si.state == "paused")  return yellow("PAUSED ");
  return yellow("OTHER  ");
}

static std::string badge_health(const StateInfo& si) {
  if (si.health == "healthy")   return green("HEALTHY  ");
  if (si.health == "unhealthy") return red("UNHEALTHY");
  if (si.health == "starting")  return yellow("STARTING ");
  return dim("NONE     ");
}

// =====================
// HTTP health probe
// =====================
struct ProbeResult { std::string http_code; double time_sec; bool ok; };

static ProbeResult http_probe(const std::string& url, int timeout_sec = 3) {
  ProbeResult r{"000", 0.0, false};
  std::string cmd = "curl -m " + std::to_string(timeout_sec)
    + " -o /dev/null -sS -w \"%{http_code} %{time_total}\" \""
    + url + "\" 2>/dev/null";
  auto out = trim(exec_capture(cmd));
  if (out.empty()) return r;
  std::istringstream iss(out);
  iss >> r.http_code >> r.time_sec;
  r.ok = (r.http_code == "200");
  return r;
}

static std::string badge_probe(const ProbeResult& p) {
  if (!p.ok) return red("FAIL");
  if (p.time_sec >= 1.0) return yellow("SLOW");
  return green("OK  ");
}

// =====================
// DB connection
// =====================
struct DbUrl { std::string user, pass, host, port, db; };

static DbUrl parse_db_url(std::string url) {
  DbUrl d;
  auto pos_scheme = url.find("://");
  if (pos_scheme != std::string::npos) url = url.substr(pos_scheme + 3);
  auto q = url.find('?');
  if (q != std::string::npos) url = url.substr(0, q);
  auto slash = url.find('/');
  std::string left = url;
  if (slash != std::string::npos) { left = url.substr(0, slash); d.db = url.substr(slash + 1); }
  auto at = left.find('@');
  std::string auth_part = "", hostport = left;
  if (at != std::string::npos) { auth_part = left.substr(0, at); hostport = left.substr(at + 1); }
  if (!auth_part.empty()) {
    auto col = auth_part.find(':');
    if (col != std::string::npos) { d.user = auth_part.substr(0, col); d.pass = auth_part.substr(col + 1); }
    else d.user = auth_part;
  }
  auto col2 = hostport.rfind(':');
  if (col2 != std::string::npos && col2 + 1 < hostport.size()) {
    d.host = hostport.substr(0, col2); d.port = hostport.substr(col2 + 1);
  } else d.host = hostport;
  return d;
}

// Build libpqxx connection string from env file.
// Priority: DATABASE_URL → SCHICHTID_DB_* → PGHOST/PGPORT/...
static std::string db_conninfo_from_env(const std::map<std::string, std::string>& file_env) {
  std::string dburl = getv(file_env, "DATABASE_URL");
  if (!dburl.empty()) {
    DbUrl d = parse_db_url(dburl);
    std::ostringstream ss;
    if (!d.host.empty()) ss << "host=" << d.host << " ";
    if (!d.port.empty()) ss << "port=" << d.port << " ";
    if (!d.db.empty())   ss << "dbname=" << d.db << " ";
    if (!d.user.empty()) ss << "user=" << d.user << " ";
    if (!d.pass.empty()) ss << "password=" << d.pass << " ";
    return ss.str();
  }
  // Use SCHICHTID_DB_* first (native env format), fall back to PG* vars
  std::string host = getv_multi(file_env, {"SCHICHTID_DB_HOST", "PGHOST"}, "127.0.0.1");
  std::string port = getv_multi(file_env, {"SCHICHTID_DB_PORT", "PGPORT"}, "5432");
  std::string db   = getv_multi(file_env, {"SCHICHTID_DB_NAME", "PGDATABASE"}, "schichtid");
  std::string user = getv_multi(file_env, {"SCHICHTID_DB_USER", "PGUSER"}, "schichtid");
  std::string pass = getv_multi(file_env, {"SCHICHTID_DB_PASS", "PGPASSWORD"}, "");
  std::string ssl  = getv_multi(file_env, {"SCHICHTID_DB_SSLMODE", "PGSSLMODE"}, "disable");
  std::ostringstream ss;
  ss << "host=" << host << " port=" << port << " dbname=" << db
     << " user=" << user << " sslmode=" << ssl;
  if (!pass.empty()) ss << " password=" << pass;
  return ss.str();
}

// =====================
// Result table printer
// =====================
static void print_result_table(const pqxx::result& r, size_t max_rows = 50) {
  if (r.empty()) { std::cout << dim("(no rows)") << "\n"; return; }
  std::vector<size_t> w(r.columns(), 0);
  for (pqxx::row::size_type c = 0; c < r.columns(); c++)
    w[c] = std::max<size_t>(w[c], std::string(r.column_name(c)).size());
  size_t rows = std::min<size_t>(static_cast<size_t>(r.size()), max_rows);
  for (size_t i = 0; i < rows; i++)
    for (pqxx::row::size_type c = 0; c < r.columns(); c++) {
      auto v = r[i][c].is_null() ? "NULL" : r[i][c].c_str();
      w[c] = std::max<size_t>(w[c], std::string(v).size());
    }
  for (pqxx::row::size_type c = 0; c < r.columns(); c++)
    std::cout << bold(pad_right(r.column_name(c), w[c])) << (c + 1 < r.columns() ? "  " : "\n");
  for (pqxx::row::size_type c = 0; c < r.columns(); c++)
    std::cout << dim(std::string(w[c], '-')) << (c + 1 < r.columns() ? "  " : "\n");
  for (size_t i = 0; i < rows; i++)
    for (pqxx::row::size_type c = 0; c < r.columns(); c++) {
      auto v = r[i][c].is_null() ? "NULL" : r[i][c].c_str();
      std::cout << pad_right(v, w[c]) << (c + 1 < r.columns() ? "  " : "\n");
    }
  if (static_cast<size_t>(r.size()) > rows)
    std::cout << dim("... (" + std::to_string(r.size() - rows) + " more rows)") << "\n";
  std::cout << dim("(" + std::to_string(r.size()) + " row" + (r.size() == 1 ? "" : "s") + ")") << "\n";
}

// =====================
// Context
// =====================
struct Ctx {
  std::string env_file;
  std::string repo_root;
  std::map<std::string, std::string> file_env;
  std::unordered_map<std::string, std::string> aliases;
  std::vector<std::string> history;
};

static std::string compose_cmd(const std::string& repo_root, const std::string& args) {
  return "docker compose -f \"" + repo_root + "/docker-compose.yml\" " + args;
}

// =====================
// DB exec helper
// =====================
static int db_exec(const Ctx& ctx, const std::string& sql,
                   bool table = true, size_t max_rows = 200) {
  try {
    std::string conninfo = db_conninfo_from_env(ctx.file_env);
    pqxx::connection c(conninfo);
    pqxx::work w(c);
    auto head = lower(trim(sql));
    bool looks_query = (head.rfind("select", 0) == 0 ||
                        head.rfind("with", 0) == 0 ||
                        head.rfind("show", 0) == 0);
    if (looks_query || table) {
      auto r = w.exec(sql);
      w.commit();
      print_result_table(r, max_rows);
    } else {
      pqxx::result r = w.exec(sql);
      w.commit();
      std::cout << green("OK") << " (" << r.affected_rows() << " row"
                << (r.affected_rows() == 1 ? "" : "s") << " affected)\n";
    }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << red("DB ERROR") << "  " << e.what() << "\n";
    return 2;
  }
}

// =====================
// Banner
// =====================
static void hacker_entrance() {
  std::cout << clear_screen_seq();
  const char* art[] = {
    " ____  ____ _  _ _  _ ____ ___ _ ___  ",
    "[__   |     |__| |  | |     |  | |  \\ ",
    "___]  |___  |  | |__| |___  |  | |__/ ",
  };
  std::cout << "\n";
  std::cout << cyan(" ┌────────────────────────────────────────────────────────────────────────┐\n");
  std::cout << cyan(" │ ") << bold("SCHICHTID") << dim(" — Identity Fabric Control Plane")
            << cyan("                                  │\n");
  std::cout << cyan(" │ ") << dim("Open-source Auth Platform · OAuth2/OIDC · Social Login · Passwordless")
            << cyan("   │\n");
  std::cout << cyan(" └────────────────────────────────────────────────────────────────────────┘\n\n");
  for (auto& line : art) std::cout << magenta(line) << "\n";
  std::cout << "\n" << dim("Type ") << bold("help") << dim(" for 110+ commands. ")
            << dim("Type ") << bold("exit") << dim(" or ") << bold("Ctrl-D") << dim(" to quit.") << "\n\n";
}

static void prompt_line() { std::cout << cyan("schichtid") << dim(" ▶ ") << std::flush; }

// =====================
// CORE COMMANDS
// =====================
static int cmd_status(const Ctx& ctx) {
  if (g_json) {
    std::cout << "{\"services\":[";
    bool first = true;
    for (auto& s : services()) {
      auto port  = getv(ctx.file_env, s.port_env, s.def_port);
      auto st    = inspect_state(s.container);
      auto probe = http_probe("http://127.0.0.1:" + port + "/health", 2);
      if (!first) std::cout << ",";
      first = false;
      std::cout << "{\"key\":\"" << s.key
                << "\",\"port\":\"" << port
                << "\",\"state\":\"" << st.state
                << "\",\"health\":\"" << st.health
                << "\",\"http\":\"" << probe.http_code << "\"}";
    }
    std::cout << "]}\n";
    return 0;
  }

  std::cout << bold("  SERVICE STATUS DASHBOARD") << "\n\n";
  std::cout << dim("  ") << bold(pad_right("SERVICE", 12))
            << bold(pad_right("CONTAINER", 22))
            << bold(pad_right("PORT", 8))
            << bold(pad_right("STATE", 12))
            << bold(pad_right("HEALTH", 12))
            << bold("HTTP") << "\n";
  std::cout << dim("  " + std::string(70, '─')) << "\n";

  int up = 0, down = 0, missing = 0;
  for (auto& s : services()) {
    std::string port  = getv(ctx.file_env, s.port_env, s.def_port);
    StateInfo   st    = inspect_state(s.container);
    ProbeResult probe = http_probe("http://127.0.0.1:" + port + "/health", 2);

    if (st.state == "running") up++;
    else if (st.state == "missing") missing++;
    else down++;

    std::string http_badge = probe.ok
      ? green("200 OK")
      : (probe.http_code == "000" ? dim("no conn") : red(probe.http_code));

    std::cout << "  " << pad_right(s.label, 12)
              << pad_right(s.container, 22)
              << pad_right(":" + port, 8)
              << pad_right(badge_state(st), 20)
              << pad_right(badge_health(st), 18)
              << http_badge << "\n";
  }
  std::cout << "\n  "
            << green(std::to_string(up) + " running") << "  "
            << red(std::to_string(down) + " down") << "  "
            << yellow(std::to_string(missing) + " missing") << "\n";
  return 0;
}

static int cmd_health(const Ctx& ctx) {
  if (g_json) {
    std::cout << "{\"checks\":[";
    bool first = true;
    for (auto& s : services()) {
      std::string port  = getv(ctx.file_env, s.port_env, s.def_port);
      std::string url   = "http://127.0.0.1:" + port + "/health";
      ProbeResult probe = http_probe(url, 3);
      if (!first) std::cout << ",";
      first = false;
      std::cout << "{\"service\":\"" << s.key
                << "\",\"http\":\"" << probe.http_code
                << "\",\"ok\":" << (probe.ok ? "true" : "false")
                << ",\"latency_ms\":" << (int)(probe.time_sec * 1000)
                << ",\"url\":\"" << url << "\"}";
    }
    std::cout << "]}\n";
    return 0;
  }

  std::cout << bold("  HEALTH PROBES") << "\n\n";
  std::cout << dim("  ") << bold(pad_right("STATUS", 8))
            << bold(pad_right("SERVICE", 12))
            << bold(pad_right("HTTP", 8))
            << bold(pad_right("LATENCY", 10))
            << bold("URL") << "\n";
  std::cout << dim("  " + std::string(65, '─')) << "\n";

  int ok = 0, warn = 0, fail = 0;
  for (auto& s : services()) {
    std::string port  = getv(ctx.file_env, s.port_env, s.def_port);
    std::string url   = "http://127.0.0.1:" + port + "/health";
    ProbeResult probe = http_probe(url, 3);
    std::string tms   = std::to_string((int)(probe.time_sec * 1000)) + "ms";

    if (probe.ok && probe.time_sec >= 1.0) { warn++; }
    else if (probe.ok) { ok++; }
    else { fail++; }

    std::cout << "  " << pad_right(badge_probe(probe), 12)
              << pad_right(s.label, 12)
              << pad_right(probe.http_code, 8)
              << pad_right(tms, 10)
              << dim(url) << "\n";
  }
  std::cout << "\n  "
            << green(std::to_string(ok) + " OK") << "  "
            << yellow(std::to_string(warn) + " SLOW") << "  "
            << red(std::to_string(fail) + " FAIL") << "\n";
  return (fail == 0) ? 0 : 2;
}

// =====================
// DB COMMANDS (26)
// =====================
static int cmd_db_ping(const Ctx& ctx) {
  try {
    std::string conninfo = db_conninfo_from_env(ctx.file_env);
    if (g_verbose) std::cout << dim("conninfo: " + conninfo) << "\n";
    pqxx::connection c(conninfo);
    pqxx::work w(c);
    auto r = w.exec("select now() as now, current_database() as db, current_user as \"user\", version() as version;");
    w.commit();
    std::cout << green("DB OK") << "  " << dim(conninfo) << "\n";
    print_result_table(r, 10);
    return 0;
  } catch (const std::exception& e) {
    std::cerr << red("DB FAILED") << "  " << e.what() << "\n";
    return 2;
  }
}
static int cmd_db_sql(const Ctx& ctx, const std::string& sql) {
  if (trim(sql).empty()) { std::cerr << red("usage: ") << "db:sql <SQL>\n"; return 1; }
  return db_exec(ctx, sql, true, 500);
}
static int cmd_db_tables(const Ctx& ctx) {
  return db_exec(ctx, "select table_schema, table_name from information_schema.tables where table_type='BASE TABLE' and table_schema not in ('pg_catalog','information_schema') order by 1,2;", true, 500);
}
static int cmd_db_schemas(const Ctx& ctx) {
  return db_exec(ctx, "select schema_name from information_schema.schemata order by 1;");
}
static int cmd_db_describe(const Ctx& ctx, const std::string& tbl) {
  if (trim(tbl).empty()) { std::cerr << red("usage: ") << "db:describe <table>\n"; return 1; }
  return db_exec(ctx, "select column_name, data_type, is_nullable, column_default from information_schema.columns where table_name='" + tbl + "' order by ordinal_position;");
}
static int cmd_db_count(const Ctx& ctx, const std::string& tbl) {
  if (trim(tbl).empty()) { std::cerr << red("usage: ") << "db:count <table>\n"; return 1; }
  return db_exec(ctx, "select count(*)::bigint as count from " + tbl + ";");
}
static int cmd_db_stats(const Ctx& ctx) {
  return db_exec(ctx, "select relname as table, n_live_tup as live_rows, n_dead_tup as dead_rows, pg_size_pretty(pg_total_relation_size(relid)) as size from pg_stat_user_tables order by pg_total_relation_size(relid) desc;");
}
static int cmd_db_indexes(const Ctx& ctx, const std::string& tbl) {
  if (trim(tbl).empty()) { std::cerr << red("usage: ") << "db:indexes <table>\n"; return 1; }
  return db_exec(ctx, "select indexname, indexdef from pg_indexes where tablename='" + tbl + "' order by indexname;");
}
static int cmd_db_constraints(const Ctx& ctx, const std::string& tbl) {
  if (trim(tbl).empty()) { std::cerr << red("usage: ") << "db:constraints <table>\n"; return 1; }
  return db_exec(ctx, "select conname, contype, pg_get_constraintdef(c.oid) as definition from pg_constraint c join pg_class t on t.oid=c.conrelid where t.relname='" + tbl + "' order by conname;");
}
static int cmd_db_sessions(const Ctx& ctx) {
  return db_exec(ctx, "select pid, usename, datname, client_addr, state, now()-query_start as age, left(query,120) as query from pg_stat_activity where pid <> pg_backend_pid() order by query_start desc;");
}
static int cmd_db_locks(const Ctx& ctx) {
  return db_exec(ctx, "select locktype, mode, granted, pid, relation::regclass as relation from pg_locks left join pg_class on pg_locks.relation=pg_class.oid order by granted desc, pid;");
}
static int cmd_db_kill(const Ctx& ctx, const std::string& pid) {
  if (trim(pid).empty()) { std::cerr << red("usage: ") << "db:kill <pid>\n"; return 1; }
  return db_exec(ctx, "select pg_terminate_backend(" + pid + ") as terminated;");
}
static int cmd_db_vacuum(const Ctx& ctx, const std::string& what) {
  std::string t = trim(what);
  if (t.empty()) { std::cerr << red("usage: ") << "db:vacuum <table|all>\n"; return 1; }
  return db_exec(ctx, t == "all" ? "vacuum (analyze, verbose);" : "vacuum (analyze, verbose) " + t + ";", false);
}
static int cmd_db_analyze(const Ctx& ctx, const std::string& what) {
  std::string t = trim(what);
  if (t.empty()) { std::cerr << red("usage: ") << "db:analyze <table|all>\n"; return 1; }
  return db_exec(ctx, t == "all" ? "analyze;" : "analyze " + t + ";", false);
}
static int cmd_db_top(const Ctx& ctx, const std::string& s) {
  int sec = safe_stoi(s, 5);
  std::cout << dim("Sampling pg_stat_statements for ") << bold(std::to_string(sec)) << dim("s...\n");
#if !defined(_WIN32)
  ::sleep((unsigned)sec);
#endif
  return db_exec(ctx, "select calls, round(total_exec_time::numeric,2) as total_ms, round(mean_exec_time::numeric,2) as mean_ms, left(query,120) as query from pg_stat_statements order by total_exec_time desc limit 20;");
}
static int cmd_db_psql(const Ctx& ctx) {
  std::string dburl = getv(ctx.file_env, "DATABASE_URL");
  if (!dburl.empty()) return sh("psql \"" + dburl + "\"");
  std::string ci = db_conninfo_from_env(ctx.file_env);
  return sh("psql \"" + ci + "\"");
}
static int cmd_db_size(const Ctx& ctx) {
  return db_exec(ctx, "select pg_size_pretty(pg_database_size(current_database())) as db_size;");
}
static int cmd_db_extensions(const Ctx& ctx) {
  return db_exec(ctx, "select extname, extversion from pg_extension order by extname;");
}
static int cmd_db_roles(const Ctx& ctx) {
  return db_exec(ctx, "select rolname, rolsuper, rolcreatedb, rolcreaterole, rolcanlogin from pg_roles order by rolname;");
}
static int cmd_db_uptime(const Ctx& ctx) {
  return db_exec(ctx, "select now() - pg_postmaster_start_time() as uptime, pg_postmaster_start_time() as started;");
}
static int cmd_db_version(const Ctx& ctx) {
  return db_exec(ctx, "select version();");
}
static int cmd_db_connections(const Ctx& ctx) {
  return db_exec(ctx, "select count(*) as total, count(*) filter (where state='active') as active, count(*) filter (where state='idle') as idle, count(*) filter (where state='idle in transaction') as idle_in_tx from pg_stat_activity;");
}
static int cmd_db_slow(const Ctx& ctx, const std::string& ms) {
  int threshold = safe_stoi(ms, 100);
  return db_exec(ctx, "select pid, now()-query_start as duration, state, left(query,120) from pg_stat_activity where state='active' and now()-query_start > interval '" + std::to_string(threshold) + " milliseconds' order by query_start;");
}
static int cmd_db_bloat(const Ctx& ctx) {
  return db_exec(ctx, "select schemaname, tablename, pg_size_pretty(pg_total_relation_size(schemaname||'.'||tablename)) as total, n_dead_tup, n_live_tup, round(n_dead_tup::numeric/greatest(n_live_tup,1)*100, 2) as dead_pct from pg_stat_user_tables where n_dead_tup > 0 order by n_dead_tup desc limit 20;");
}
static int cmd_db_cache(const Ctx& ctx) {
  return db_exec(ctx, "select sum(heap_blks_read) as heap_read, sum(heap_blks_hit) as heap_hit, round(sum(heap_blks_hit)::numeric / greatest(sum(heap_blks_hit)+sum(heap_blks_read),1) * 100, 2) as hit_ratio from pg_statio_user_tables;");
}
static int cmd_db_replication(const Ctx& ctx) {
  return db_exec(ctx, "select client_addr, state, sent_lsn, write_lsn, flush_lsn, replay_lsn from pg_stat_replication;");
}

// =====================
// USERS (12)
// =====================
static int cmd_users_list(const Ctx& ctx, const std::string& s) {
  return db_exec(ctx, "select id, email, whatsappnumber, display_name, status, created_at from users order by created_at desc limit " + std::to_string(safe_stoi(s, 20)) + ";");
}
static int cmd_users_count(const Ctx& ctx) {
  return db_exec(ctx, "select count(*) as total, count(*) filter (where status='active') as active, count(*) filter (where status='disabled') as disabled from users;");
}
static int cmd_users_find(const Ctx& ctx, const std::string& q) {
  if (q.empty()) { std::cerr << red("usage: ") << "users:find <query>\n"; return 1; }
  return db_exec(ctx, "select id, email, whatsappnumber, display_name, status from users where email ilike '%" + q + "%' or whatsappnumber ilike '%" + q + "%' or display_name ilike '%" + q + "%' limit 20;");
}
static int cmd_users_show(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "users:show <uuid>\n"; return 1; }
  return db_exec(ctx, "select * from users where id='" + id + "';");
}
static int cmd_users_disable(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "users:disable <uuid>\n"; return 1; }
  return db_exec(ctx, "update users set status='disabled', updated_at=now() where id='" + id + "';", false);
}
static int cmd_users_enable(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "users:enable <uuid>\n"; return 1; }
  return db_exec(ctx, "update users set status='active', updated_at=now() where id='" + id + "';", false);
}
static int cmd_users_delete(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "users:delete <uuid>\n"; return 1; }
  std::cout << yellow("WARNING: ") << "This will permanently delete user " << id << ". Confirm (yes/no): ";
  std::string ans; std::getline(std::cin, ans);
  if (trim(lower(ans)) != "yes") { std::cout << dim("Aborted.\n"); return 0; }
  return db_exec(ctx, "delete from users where id='" + id + "';", false);
}
static int cmd_users_create(const Ctx& ctx, const std::string& email) {
  if (email.empty()) { std::cerr << red("usage: ") << "users:create <email>\n"; return 1; }
  return db_exec(ctx, "insert into users (email, status) values (lower('" + email + "'), 'active') on conflict (email) do nothing returning id, email, created_at;");
}
static int cmd_users_roles(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "users:roles <uuid>\n"; return 1; }
  return db_exec(ctx, "select r.name, r.description, ur.granted_at from user_roles ur join roles r on r.id=ur.role_id where ur.user_id='" + id + "';");
}
static int cmd_users_sessions(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "users:sessions <uuid>\n"; return 1; }
  return db_exec(ctx, "select id, ip, created_at, exp, revoked_at is not null as revoked from user_sessions where user_id='" + id + "' order by created_at desc limit 20;");
}
static int cmd_users_recent(const Ctx& ctx) {
  return db_exec(ctx, "select id, email, whatsappnumber, created_at from users order by created_at desc limit 10;");
}
static int cmd_users_active_today(const Ctx& ctx) {
  return db_exec(ctx, "select count(distinct user_id) as active_today from user_sessions where created_at > current_date;");
}

// =====================
// SESSIONS (5)
// =====================
static int cmd_sessions_active(const Ctx& ctx) {
  return db_exec(ctx, "select s.id, s.user_id, u.email, s.ip, s.created_at, s.exp from user_sessions s left join users u on u.id=s.user_id where s.revoked_at is null and s.exp > now() order by s.created_at desc limit 20;");
}
static int cmd_sessions_expired(const Ctx& ctx) {
  return db_exec(ctx, "select count(*) as expired from user_sessions where exp < now() and revoked_at is null;");
}
static int cmd_sessions_revoke(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "sessions:revoke <uuid>\n"; return 1; }
  return db_exec(ctx, "update user_sessions set revoked_at=now() where id='" + id + "';", false);
}
static int cmd_sessions_cleanup(const Ctx& ctx) {
  return db_exec(ctx, "delete from user_sessions where exp < now() - interval '7 days';", false);
}
static int cmd_sessions_count(const Ctx& ctx) {
  return db_exec(ctx, "select count(*) as total, count(*) filter (where revoked_at is null and exp > now()) as active, count(*) filter (where revoked_at is not null) as revoked, count(*) filter (where exp < now()) as expired from user_sessions;");
}

// =====================
// CHALLENGES (3)
// =====================
static int cmd_challenges_active(const Ctx& ctx) {
  return db_exec(ctx, "select challenge_id, identifier, attempts, ip, exp, created_at from auth_challenges where exp > now() order by created_at desc limit 20;");
}
static int cmd_challenges_cleanup(const Ctx& ctx) {
  return db_exec(ctx, "delete from auth_challenges where exp < now();", false);
}
static int cmd_challenges_count(const Ctx& ctx) {
  return db_exec(ctx, "select count(*) as total, count(*) filter (where exp > now()) as active, count(*) filter (where exp < now()) as expired from auth_challenges;");
}

// =====================
// ROLES & PERMS (6)
// =====================
static int cmd_roles_list(const Ctx& ctx) {
  return db_exec(ctx, "select r.id, r.name, r.description, count(ur.user_id) as members from roles r left join user_roles ur on ur.role_id=r.id group by r.id order by r.name;");
}
static int cmd_roles_create(const Ctx& ctx, const std::string& n) {
  if (n.empty()) { std::cerr << red("usage: ") << "roles:create <name>\n"; return 1; }
  return db_exec(ctx, "insert into roles (name) values ('" + n + "') on conflict do nothing returning id, name;", false);
}
static int cmd_roles_delete(const Ctx& ctx, const std::string& n) {
  if (n.empty()) { std::cerr << red("usage: ") << "roles:delete <name>\n"; return 1; }
  return db_exec(ctx, "delete from roles where name='" + n + "';", false);
}
static int cmd_roles_members(const Ctx& ctx, const std::string& n) {
  if (n.empty()) { std::cerr << red("usage: ") << "roles:members <name>\n"; return 1; }
  return db_exec(ctx, "select u.id, u.email, u.display_name, ur.granted_at from user_roles ur join users u on u.id=ur.user_id join roles r on r.id=ur.role_id where r.name='" + n + "';");
}
static int cmd_perms_list(const Ctx& ctx) {
  return db_exec(ctx, "select name, description from permissions order by name;");
}
static int cmd_perms_role(const Ctx& ctx, const std::string& r) {
  if (r.empty()) { std::cerr << red("usage: ") << "perms:role <name>\n"; return 1; }
  return db_exec(ctx, "select p.name, p.description from role_permissions rp join permissions p on p.id=rp.permission_id join roles r on r.id=rp.role_id where r.name='" + r + "' order by p.name;");
}

// =====================
// OAUTH (7 + create)
// =====================
static int cmd_oauth_clients(const Ctx& ctx) {
  return db_exec(ctx, "select client_id, name, client_type, allowed_grants, disabled_at is not null as disabled, created_at from oauth_clients order by created_at desc;");
}
static int cmd_oauth_client_show(const Ctx& ctx, const std::string& cid) {
  if (cid.empty()) { std::cerr << red("usage: ") << "oauth:client <client_id>\n"; return 1; }
  return db_exec(ctx, "select * from oauth_clients where client_id='" + cid + "';");
}
static int cmd_oauth_scopes(const Ctx& ctx) {
  return db_exec(ctx, "select scope, description from oauth_scopes order by scope;");
}
static int cmd_oauth_consents(const Ctx& ctx, const std::string& uid) {
  if (uid.empty()) { std::cerr << red("usage: ") << "oauth:consents <user_uuid>\n"; return 1; }
  return db_exec(ctx, "select c.client_id, oc.name, c.scopes, c.updated_at from oauth_consents c join oauth_clients oc on oc.id=c.client_id where c.user_id='" + uid + "';");
}
static int cmd_oauth_tokens(const Ctx& ctx) {
  return db_exec(ctx, "select id, user_id, client_id, scopes, revoked_at is not null as revoked, expires_at, created_at from oauth_refresh_tokens order by created_at desc limit 20;");
}
static int cmd_oauth_codes(const Ctx& ctx) {
  return db_exec(ctx, "select left(code_hash,16) as code, client_id, user_id, consumed_at is not null as consumed, expires_at from oauth_auth_codes order by expires_at desc limit 20;");
}
static int cmd_oauth_devices(const Ctx& ctx) {
  return db_exec(ctx, "select user_code, client_id, status, user_id, expires_at from oauth_device_codes order by created_at desc limit 20;");
}

// =====================
// KEYS (3)
// =====================
static int cmd_keys_list(const Ctx& ctx) {
  return db_exec(ctx, "select kid, alg, status, not_before, expires_at from signing_keys order by not_before desc;");
}
static int cmd_keys_active(const Ctx& ctx) {
  return db_exec(ctx, "select kid, alg, not_before, expires_at from signing_keys where status='active' order by not_before desc limit 1;");
}
static int cmd_keys_rotate(const Ctx& ctx) {
  std::string port = getv(ctx.file_env, "SCHICHTID_KEYS_PORT", "18085");
  std::string out  = exec_capture("curl -sS -X POST http://127.0.0.1:" + port + "/v1/keys/rotate 2>/dev/null");
  if (out.empty()) { std::cerr << red("FAIL") << "  Keys service unreachable on port " << port << "\n"; return 2; }
  std::cout << green("OK") << "  " << out << "\n";
  return 0;
}

// =====================
// TOTP (2)
// =====================
static int cmd_totp_users(const Ctx& ctx) {
  return db_exec(ctx, "select t.user_id, u.email, t.enabled, t.created_at, t.enabled_at from mfa_totp t join users u on u.id=t.user_id order by t.created_at desc;");
}
static int cmd_totp_recovery(const Ctx& ctx, const std::string& uid) {
  if (uid.empty()) { std::cerr << red("usage: ") << "totp:recovery <user_uuid>\n"; return 1; }
  return db_exec(ctx, "select count(*) filter (where used_at is null) as remaining, count(*) filter (where used_at is not null) as used from totp_recovery_codes where user_id='" + uid + "';");
}

// =====================
// AUDIT (6)
// =====================
static int cmd_audit_recent(const Ctx& ctx, const std::string& s) {
  return db_exec(ctx, "select id, event_type, user_id, ip, created_at from audit_logs order by created_at desc limit " + std::to_string(safe_stoi(s, 20)) + ";");
}
static int cmd_audit_types(const Ctx& ctx) {
  return db_exec(ctx, "select event_type, count(*) as cnt from audit_logs group by event_type order by cnt desc;");
}
static int cmd_audit_user(const Ctx& ctx, const std::string& uid) {
  if (uid.empty()) { std::cerr << red("usage: ") << "audit:user <uuid>\n"; return 1; }
  return db_exec(ctx, "select event_type, ip, details, created_at from audit_logs where user_id='" + uid + "' order by created_at desc limit 30;");
}
static int cmd_audit_stats(const Ctx& ctx, const std::string& s) {
  int d = safe_stoi(s, 7);
  return db_exec(ctx, "select date_trunc('day', created_at)::date as day, count(*) as events from audit_logs where created_at > now() - interval '" + std::to_string(d) + " days' group by day order by day desc;");
}
static int cmd_audit_purge(const Ctx& ctx, const std::string& s) {
  int d = safe_stoi(s, 90);
  std::cout << yellow("WARNING: ") << "Will delete audit logs older than " << d << " days. Confirm (yes/no): ";
  std::string ans; std::getline(std::cin, ans);
  if (trim(lower(ans)) != "yes") { std::cout << dim("Aborted.\n"); return 0; }
  return db_exec(ctx, "delete from audit_logs where created_at < now() - interval '" + std::to_string(d) + " days';", false);
}
static int cmd_audit_count(const Ctx& ctx) {
  return db_exec(ctx, "select count(*) as total from audit_logs;");
}

// =====================
// API KEYS / WEBHOOKS / LOGINS / RATE (6)
// =====================
static int cmd_apikeys_list(const Ctx& ctx) {
  return db_exec(ctx, "select id, user_id, name, key_prefix, scopes, revoked_at is not null as revoked, last_used_at, created_at from api_keys order by created_at desc;");
}
static int cmd_apikeys_revoke(const Ctx& ctx, const std::string& id) {
  if (id.empty()) { std::cerr << red("usage: ") << "apikeys:revoke <uuid>\n"; return 1; }
  return db_exec(ctx, "update api_keys set revoked_at=now() where id='" + id + "';", false);
}
static int cmd_webhooks_list(const Ctx& ctx) {
  return db_exec(ctx, "select id, user_id, url, events, active, created_at from webhooks order by created_at desc;");
}
static int cmd_login_history(const Ctx& ctx, const std::string& uid) {
  if (uid.empty()) { std::cerr << red("usage: ") << "logins <user_uuid>\n"; return 1; }
  return db_exec(ctx, "select ip, method, success, failure_reason, created_at from login_history where user_id='" + uid + "' order by created_at desc limit 20;");
}
static int cmd_rate_limits(const Ctx& ctx) {
  return db_exec(ctx, "select key, window_start, hit_count from rate_limits order by window_start desc limit 30;");
}
static int cmd_rate_cleanup(const Ctx& ctx) {
  return db_exec(ctx, "delete from rate_limits where window_start < now() - interval '1 hour';", false);
}

// =====================
// SOCIAL / EXTERNAL ACCOUNTS (3)
// =====================
static int cmd_social_list(const Ctx& ctx) {
  return db_exec(ctx, "select ea.user_id, u.email, ea.provider, ea.provider_user_id, ea.display_name, ea.created_at from external_accounts ea join users u on u.id=ea.user_id order by ea.created_at desc limit 30;");
}
static int cmd_social_user(const Ctx& ctx, const std::string& uid) {
  if (uid.empty()) { std::cerr << red("usage: ") << "social:user <user_uuid>\n"; return 1; }
  return db_exec(ctx, "select provider, provider_user_id, email, display_name, created_at from external_accounts where user_id='" + uid + "';");
}
static int cmd_social_unlink(const Ctx& ctx, const std::string& uid, const std::string& provider) {
  if (uid.empty() || provider.empty()) { std::cerr << red("usage: ") << "social:unlink <user_uuid> <provider>\n"; return 1; }
  return db_exec(ctx, "delete from external_accounts where user_id='" + uid + "' and provider='" + provider + "';", false);
}

// =====================
// ENV COMMANDS (4)
// =====================
static int cmd_env_show(const Ctx& ctx) {
  std::cout << bold("  ENVIRONMENT VARIABLES") << "\n";
  std::cout << dim("  Source: ") << ctx.env_file << "  (" << ctx.file_env.size() << " vars loaded)\n\n";

  // Group by prefix
  auto show_group = [&](const std::string& title, std::vector<std::string> keys) {
    std::cout << cyan("  " + title) << "\n";
    for (auto& k : keys) {
      std::string val = getv(ctx.file_env, k, "");
      std::string shown = val;
      std::string lk = lower(k);
      bool is_secret = (lk.find("pass") != std::string::npos ||
                        lk.find("secret") != std::string::npos ||
                        lk.find("key") != std::string::npos ||
                        lk.find("token") != std::string::npos);
      if (is_secret && !shown.empty()) shown = "••••••••";
      std::cout << "  " << pad_right(k, 38) << " = "
                << (shown.empty() ? dim("(not set)") : shown) << "\n";
    }
    std::cout << "\n";
  };

  show_group("Database", {"SCHICHTID_DB_HOST", "SCHICHTID_DB_PORT", "SCHICHTID_DB_NAME",
                           "SCHICHTID_DB_USER", "SCHICHTID_DB_PASS", "SCHICHTID_DB_SSLMODE"});
  show_group("Service Ports", {"SCHICHTID_AUTH_PORT", "SCHICHTID_IDENTITY_PORT",
                                "SCHICHTID_TOTP_PORT", "SCHICHTID_OAUTH_PORT",
                                "SCHICHTID_KEYS_PORT", "SCHICHTID_AUDIT_PORT",
                                "SCHICHTID_MAIL_PORT", "SCHICHTID_LOGIN_PORT"});
  show_group("Security & Tokens", {"SCHICHTID_JWT_SECRET", "SCHICHTID_JWT_ALG",
                                    "SCHICHTID_TOKEN_ISSUER", "SCHICHTID_ACCESS_TOKEN_TTL",
                                    "SCHICHTID_REFRESH_TOKEN_TTL", "SCHICHTID_SESSION_TTL_SECONDS",
                                    "SCHICHTID_CSRF_SECRET"});
  show_group("OAuth / OIDC", {"SCHICHTID_OAUTH_ENABLED", "SCHICHTID_OIDC_ENABLED",
                               "SCHICHTID_OAUTH_REQUIRE_PKCE", "SCHICHTID_CORS_ORIGINS"});
  show_group("Social Providers", {"SCHICHTID_GOOGLE_ENABLED", "SCHICHTID_APPLE_ENABLED",
                                   "SCHICHTID_FACEBOOK_ENABLED", "SCHICHTID_GITHUB_ENABLED",
                                   "SCHICHTID_MICROSOFT_ENABLED", "SCHICHTID_DISCORD_ENABLED",
                                   "SCHICHTID_LINKEDIN_ENABLED", "SCHICHTID_TWITTER_ENABLED"});
  show_group("URLs & Domains", {"BASE_URL", "PUBLIC_LOGIN_URL", "COOKIE_DOMAIN",
                                 "SCHICHTID_MAIL_BASE_URL"});
  return 0;
}

static int cmd_env_check(const Ctx& ctx) {
  std::cout << bold("  ENV CHECK") << "\n\n";
  bool all_ok = true;

  auto check = [&](const std::string& label, const std::string& key, bool required = true) {
    std::string val = getv(ctx.file_env, key, "");
    bool ok = !val.empty();
    if (!ok && required) all_ok = false;
    std::cout << "  " << (ok ? green("✔") : (required ? red("✘") : yellow("–")))
              << " " << pad_right(label, 35) << " " << key << "\n";
  };

  std::cout << cyan("  Database:\n");
  check("DB Host",     "SCHICHTID_DB_HOST");
  check("DB Port",     "SCHICHTID_DB_PORT");
  check("DB Name",     "SCHICHTID_DB_NAME");
  check("DB User",     "SCHICHTID_DB_USER");
  check("DB Password", "SCHICHTID_DB_PASS");

  std::cout << cyan("\n  Security:\n");
  check("JWT Secret",   "SCHICHTID_JWT_SECRET");
  check("Token Issuer", "SCHICHTID_TOKEN_ISSUER", false);
  check("CSRF Secret",  "SCHICHTID_CSRF_SECRET", false);

  std::cout << cyan("\n  Ports:\n");
  for (auto& s : services())
    check(s.label + " Port", s.port_env, false);

  std::cout << cyan("\n  Mail:\n");
  check("Mail Base URL", "SCHICHTID_MAIL_BASE_URL", false);
  check("SMTP Host",     "SMTP_HOST", false);

  std::cout << "\n  " << (all_ok ? green("✔ ENV OK") : red("✘ Missing required variables")) << "\n";
  return all_ok ? 0 : 1;
}

static int cmd_env_diff(const Ctx& ctx) {
  std::cout << bold("  FILE vs PROCESS ENV DIFF") << "\n\n";
  int diffs = 0;
  for (auto& kv : ctx.file_env) {
    std::string pv = getenv_s(kv.first);
    if (!pv.empty() && pv != kv.second) {
      std::cout << "  " << yellow(kv.first) << "\n"
                << "    file:    " << kv.second << "\n"
                << "    process: " << pv << "\n\n";
      diffs++;
    }
  }
  if (diffs == 0) std::cout << dim("  (no differences)\n");
  return 0;
}

static int cmd_env_reload(Ctx& ctx) {
  auto old_size = ctx.file_env.size();
  ctx.file_env = load_env_file_optional(ctx.env_file);
  std::cout << green("Reloaded ") << ctx.file_env.size() << " vars from " << ctx.env_file
            << dim(" (was " + std::to_string(old_size) + ")") << "\n";
  return 0;
}

// =====================
// CONFIG SHOW
// =====================
static int cmd_config_show(const Ctx& ctx) {
  std::cout << bold("  RESOLVED CONFIGURATION") << "\n\n";
  auto show = [&](const std::string& key, const std::string& def = "") {
    std::string val = getv(ctx.file_env, key, def);
    std::string lk  = lower(key);
    bool is_secret  = (lk.find("pass") != std::string::npos ||
                       lk.find("secret") != std::string::npos);
    std::cout << "  " << cyan(pad_right(key, 38)) << " = "
              << (is_secret && !val.empty() ? "••••••••" : val)
              << (val == def && !def.empty() ? dim("  (default)") : "") << "\n";
  };
  show("SCHICHTID_DB_HOST",       "127.0.0.1");
  show("SCHICHTID_DB_PORT",       "5432");
  show("SCHICHTID_DB_NAME",       "schichtid");
  show("SCHICHTID_DB_USER",       "schichtid");
  show("SCHICHTID_DB_PASS");
  show("SCHICHTID_AUTH_PORT",     "18081");
  show("SCHICHTID_IDENTITY_PORT", "18082");
  show("SCHICHTID_TOTP_PORT",     "18083");
  show("SCHICHTID_OAUTH_PORT",    "18084");
  show("SCHICHTID_KEYS_PORT",     "18085");
  show("SCHICHTID_AUDIT_PORT",    "18086");
  show("SCHICHTID_MAIL_PORT",     "1888");
  show("SCHICHTID_LOGIN_PORT",    "18088");
  show("SCHICHTID_JWT_SECRET");
  show("SCHICHTID_JWT_ALG",       "EdDSA");
  show("SCHICHTID_TOKEN_ISSUER",  "https://id.theschicht.com");
  show("SCHICHTID_ACCESS_TOKEN_TTL", "900");
  show("SCHICHTID_OAUTH_ENABLED", "1");
  show("SCHICHTID_OIDC_ENABLED",  "1");
  show("BASE_URL");
  show("COOKIE_DOMAIN");
  return 0;
}

// =====================
// COMPOUND COMMANDS
// =====================
static int cmd_doctor(Ctx& ctx) {
  std::cout << bold("  SYSTEM DOCTOR") << "\n\n";

  std::cout << cyan("  Docker Engine:\n");
  std::cout << "    " << (sh("docker info >/dev/null 2>&1") == 0 ? green("OK") : red("NOT RUNNING")) << "\n";

  std::cout << cyan("\n  Database:\n");
  try {
    pqxx::connection c(db_conninfo_from_env(ctx.file_env));
    pqxx::work w(c);
    auto r = w.exec("select version()");
    w.commit();
    std::cout << "    " << green("OK") << "  " << dim(r[0][0].c_str()) << "\n";
  } catch (const std::exception& e) {
    std::cout << "    " << red("FAILED") << "  " << e.what() << "\n";
  }

  std::cout << cyan("\n  Docker Containers:\n");
  for (auto& s : services()) {
    auto st = inspect_state(s.container);
    std::cout << "    " << pad_right(s.label, 12) << badge_state(st) << "\n";
  }

  std::cout << cyan("\n  HTTP Health Endpoints:\n");
  for (auto& s : services()) {
    std::string port  = getv(ctx.file_env, s.port_env, s.def_port);
    std::string url   = "http://127.0.0.1:" + port + "/health";
    ProbeResult probe = http_probe(url, 2);
    std::cout << "    " << pad_right(s.label, 12)
              << (probe.ok ? green("200 OK") : red(probe.http_code.empty() ? "no conn" : probe.http_code))
              << "  " << dim(url) << "\n";
  }

  std::cout << cyan("\n  Environment:\n");
  bool db_ok = !getv(ctx.file_env, "SCHICHTID_DB_HOST").empty();
  bool jwt_ok = !getv(ctx.file_env, "SCHICHTID_JWT_SECRET").empty();
  std::cout << "    " << (db_ok  ? green("OK") : yellow("WARN")) << "  SCHICHTID_DB_HOST\n";
  std::cout << "    " << (jwt_ok ? green("OK") : yellow("WARN")) << "  SCHICHTID_JWT_SECRET\n";
  return 0;
}

static int cmd_metrics(const Ctx& ctx) {
  std::cout << bold("  SYSTEM METRICS") << "\n\n";
  return db_exec(ctx,
    "select 'users_total'            as metric, count(*)::text as value from users "
    "union all "
    "select 'users_active',           count(*)::text from users where status='active' "
    "union all "
    "select 'sessions_active',        count(*)::text from user_sessions where revoked_at is null and exp > now() "
    "union all "
    "select 'auth_challenges_live',   count(*)::text from auth_challenges where exp > now() "
    "union all "
    "select 'oauth_clients_active',   count(*)::text from oauth_clients where disabled_at is null "
    "union all "
    "select 'oauth_tokens_active',    count(*)::text from oauth_refresh_tokens where revoked_at is null and expires_at > now() "
    "union all "
    "select 'signing_keys_active',    count(*)::text from signing_keys where status='active' "
    "union all "
    "select 'audit_events_24h',       count(*)::text from audit_logs where created_at > now() - interval '24 hours' "
    "union all "
    "select 'totp_enrolled',          count(*)::text from mfa_totp where enabled=true "
    "union all "
    "select 'external_accounts',      count(*)::text from external_accounts "
    "union all "
    "select 'api_keys_active',        count(*)::text from api_keys where revoked_at is null "
    "order by metric;"
  );
}

static int cmd_migrate(const Ctx& ctx) {
  std::cout << bold("Running migrations...\n");
  try {
    pqxx::connection c(db_conninfo_from_env(ctx.file_env));
    std::vector<std::string> files = {
      "sql/init/001_init.sql",
      "sql/init/002_extensions.sql",
      "sql/init/003_social_accounts.sql",
    };
    for (auto& f : files) {
      std::string path = ctx.repo_root + "/" + f;
      std::ifstream ifs(path);
      if (!ifs) { std::cout << dim("  skip ") << f << " (not found)\n"; continue; }
      std::string sql((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
      pqxx::nontransaction n(c);
      n.exec(sql);
      std::cout << green("  OK   ") << f << "\n";
    }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << red("MIGRATE FAILED") << "  " << e.what() << "\n";
    return 2;
  }
}

// =====================
// WATCH (2)
// =====================
static int cmd_watch_status(Ctx& ctx, int sec) {
  if (sec < 1) sec = 2;
  while (g_running.load()) {
    std::cout << clear_screen_seq();
    hacker_entrance();
    cmd_status(ctx);
    std::cout << "\n" << dim("  Refreshing every " + std::to_string(sec) + "s · Ctrl-C to stop\n");
#if !defined(_WIN32)
    ::sleep((unsigned)sec);
#else
    break;
#endif
  }
  return 0;
}
static int cmd_watch_health(Ctx& ctx, int sec) {
  if (sec < 1) sec = 2;
  while (g_running.load()) {
    std::cout << clear_screen_seq();
    hacker_entrance();
    cmd_health(ctx);
    std::cout << "\n" << dim("  Refreshing every " + std::to_string(sec) + "s · Ctrl-C to stop\n");
#if !defined(_WIN32)
    ::sleep((unsigned)sec);
#else
    break;
#endif
  }
  return 0;
}

// =====================
// ALIASES + HISTORY
// =====================
static int cmd_alias_add(Ctx& ctx, const std::vector<std::string>& p) {
  if (p.size() < 3) { std::cerr << red("usage: ") << "alias:add <name> <command>\n"; return 1; }
  ctx.aliases[p[1]] = join_from(p, 2);
  std::cout << green("alias added: ") << p[1] << " → " << join_from(p, 2) << "\n";
  return 0;
}
static int cmd_alias_list(Ctx& ctx) {
  if (ctx.aliases.empty()) { std::cout << dim("  (no custom aliases)\n"); return 0; }
  for (auto& kv : ctx.aliases)
    std::cout << "  " << bold(pad_right(kv.first, 16)) << " → " << dim(kv.second) << "\n";
  return 0;
}
static int cmd_alias_rm(Ctx& ctx, const std::vector<std::string>& p) {
  if (p.size() < 2) { std::cerr << red("usage: ") << "alias:rm <name>\n"; return 1; }
  ctx.aliases.erase(p[1]);
  std::cout << green("removed\n");
  return 0;
}
static int cmd_history(const Ctx& ctx) {
  for (size_t i = 0; i < ctx.history.size(); i++)
    std::cout << dim("  " + std::to_string(i + 1)) << "  " << ctx.history[i] << "\n";
  return 0;
}

// =====================
// HELP
// =====================
static void cmd_help(const std::string& topic = "") {
  if (!topic.empty() && topic != "help") {
    // Per-command help
    std::unordered_map<std::string, std::string> docs = {
      {"db:ping",    "Test database connectivity and show server info."},
      {"db:sql",     "db:sql <SQL>  — Execute arbitrary SQL and display results."},
      {"db:describe","db:describe <table>  — Show columns and types for a table."},
      {"status",     "Show all services: docker state + HTTP health probe side by side."},
      {"health",     "Probe each service's /health endpoint and show HTTP status + latency."},
      {"doctor",     "Full system diagnostic: Docker, DB, containers, health endpoints."},
      {"metrics",    "Show live platform metrics from the database."},
      {"migrate",    "Apply SQL migration files from sql/init/ to the database."},
      {"env:show",   "Display all env variables loaded from the env file, grouped by section."},
      {"env:check",  "Validate required env variables are set."},
      {"env:reload", "Reload env file without restarting the REPL."},
      {"config:show","Show all resolved config values (with fallback defaults)."},
      {"users:create","users:create <email>  — Create a new user directly in the database."},
      {"keys:rotate", "Call the keys service API to rotate signing keys."},
      {"social:list", "List all external (social) account links."},
      {"social:user", "social:user <uuid>  — Show social accounts linked to a user."},
      {"social:unlink","social:unlink <uuid> <provider>  — Unlink a social account."},
    };
    auto it = docs.find(topic);
    if (it != docs.end()) { std::cout << bold(topic) << "\n  " << it->second << "\n"; return; }
    std::cout << yellow("No help for: ") << topic << "\n";
    return;
  }

  std::cout << "\n" << bold("  SCHICHTID CLI v2.0") << "  " << dim("110+ commands") << "\n\n";
  auto sec = [](const std::string& t) { std::cout << "\n  " << cyan(t) << "\n    "; };
  auto cmd = [](const std::string& c) { std::cout << bold(c) << " "; };

  sec("CORE");
  for (auto& c : {"help","status","health","doctor","metrics","migrate","config:show","version","clear","exit","history"}) cmd(c);

  sec("DOCKER");
  for (auto& c : {"up","down","build","restart","logs","ps","ps:all","images","net","vol","prune","compose:config","compose:pull","compose:recreate","compose:down-v"}) cmd(c);

  sec("DATABASE (26)");
  for (auto& c : {"db:ping","db:sql","db:tables","db:schemas","db:describe","db:count","db:stats","db:indexes","db:constraints","db:sessions","db:locks","db:kill","db:vacuum","db:analyze","db:top","db:psql","db:size","db:extensions","db:roles","db:uptime","db:version","db:connections","db:slow","db:bloat","db:cache","db:replication"}) cmd(c);

  sec("USERS (12)");
  for (auto& c : {"users:list","users:count","users:find","users:show","users:create","users:disable","users:enable","users:delete","users:roles","users:sessions","users:recent","users:active-today"}) cmd(c);

  sec("SESSIONS (5)");
  for (auto& c : {"sessions:active","sessions:expired","sessions:revoke","sessions:cleanup","sessions:count"}) cmd(c);

  sec("CHALLENGES (3)");
  for (auto& c : {"challenges:active","challenges:cleanup","challenges:count"}) cmd(c);

  sec("ROLES & PERMISSIONS (6)");
  for (auto& c : {"roles:list","roles:create","roles:delete","roles:members","perms:list","perms:role"}) cmd(c);

  sec("OAUTH (7)");
  for (auto& c : {"oauth:clients","oauth:client","oauth:scopes","oauth:consents","oauth:tokens","oauth:codes","oauth:devices"}) cmd(c);

  sec("SIGNING KEYS (3)");
  for (auto& c : {"keys:list","keys:active","keys:rotate"}) cmd(c);

  sec("TOTP / MFA (2)");
  for (auto& c : {"totp:users","totp:recovery"}) cmd(c);

  sec("AUDIT (6)");
  for (auto& c : {"audit:recent","audit:types","audit:user","audit:stats","audit:purge","audit:count"}) cmd(c);

  sec("API KEYS / WEBHOOKS / RATE (6)");
  for (auto& c : {"apikeys:list","apikeys:revoke","webhooks:list","logins","rate:limits","rate:cleanup"}) cmd(c);

  sec("SOCIAL LOGIN (3)");
  for (auto& c : {"social:list","social:user","social:unlink"}) cmd(c);

  sec("ENVIRONMENT (4)");
  for (auto& c : {"env:show","env:check","env:diff","env:reload"}) cmd(c);

  sec("WATCH");
  for (auto& c : {"watch:status","watch:health"}) cmd(c);

  sec("ALIASES & HISTORY");
  for (auto& c : {"alias:add","alias:list","alias:rm","history"}) cmd(c);

  sec("SETTINGS");
  for (auto& c : {"set:color","set:json","set:verbose"}) cmd(c);

  std::cout << "\n\n  " << dim("Use 'help <command>' for details on a specific command.\n\n");
}

// =====================
// DISPATCHER
// =====================
static std::vector<std::string> expand_alias(Ctx& ctx, std::vector<std::string> parts) {
  if (parts.empty()) return parts;
  auto it = ctx.aliases.find(parts[0]);
  if (it != ctx.aliases.end()) {
    auto t = split_ws(it->second);
    for (size_t i = 1; i < parts.size(); i++) t.push_back(parts[i]);
    return t;
  }
  return parts;
}

static int run_cmd(Ctx& ctx, std::vector<std::string> parts) {
  parts = expand_alias(ctx, std::move(parts));
  if (parts.empty()) return 0;
  const std::string& cmd = parts[0];
  auto arg = [&](size_t i) -> std::string { return (i < parts.size()) ? parts[i] : ""; };

  // Core
  if (cmd == "help" || cmd == "h" || cmd == "?") { cmd_help(arg(1)); return 0; }
  if (cmd == "exit" || cmd == "quit")             { g_running = false; return 0; }
  if (cmd == "clear" || cmd == "cls")             { std::cout << clear_screen_seq(); return 0; }
  if (cmd == "history")   return cmd_history(ctx);
  if (cmd == "version")   { std::cout << bold("schichtid-cli") << " v2.0\n"; return 0; }
  if (cmd == "set:color")   { g_color   = (lower(arg(1)) != "off" && arg(1) != "0"); return 0; }
  if (cmd == "set:json")    { g_json    = (lower(arg(1)) == "on"  || arg(1) == "1"); return 0; }
  if (cmd == "set:verbose") { g_verbose = (lower(arg(1)) == "on"  || arg(1) == "1"); return 0; }
  if (cmd == "status" || cmd == "st")  return cmd_status(ctx);
  if (cmd == "health" || cmd == "hl")  return cmd_health(ctx);
  if (cmd == "doctor")     return cmd_doctor(ctx);
  if (cmd == "metrics" || cmd == "m")  return cmd_metrics(ctx);
  if (cmd == "migrate")    return cmd_migrate(ctx);
  if (cmd == "config:show") return cmd_config_show(ctx);

  // Docker
  if (cmd == "up")     return sh(compose_cmd(ctx.repo_root, "up -d"));
  if (cmd == "down")   return sh(compose_cmd(ctx.repo_root, "down"));
  if (cmd == "build")  return sh(compose_cmd(ctx.repo_root, "build"));
  if (cmd == "restart") {
    auto t = arg(1);
    return sh(compose_cmd(ctx.repo_root, t.empty() || t == "all" ? "restart" : "restart schichtid-" + t));
  }
  if (cmd == "logs") {
    auto t = arg(1);
    if (t.empty()) { std::cerr << red("usage: ") << "logs <svc>\n"; return 1; }
    auto n = arg(2).empty() ? "" : " --tail=" + arg(2);
    return sh(compose_cmd(ctx.repo_root, "logs -f" + n + " schichtid-" + t));
  }
  if (cmd == "ps")          return sh("docker ps --format 'table {{.Names}}\\t{{.Status}}\\t{{.Ports}}' | (head -n 1; grep schichtid || true)");
  if (cmd == "ps:all")      return sh("docker ps -a");
  if (cmd == "images")      return sh("docker images");
  if (cmd == "net")         return sh("docker network ls");
  if (cmd == "vol")         return sh("docker volume ls");
  if (cmd == "prune")       return sh("docker system prune -f");
  if (cmd == "compose:config")    return sh(compose_cmd(ctx.repo_root, "config"));
  if (cmd == "compose:pull")      return sh(compose_cmd(ctx.repo_root, "pull"));
  if (cmd == "compose:recreate")  return sh(compose_cmd(ctx.repo_root, "up -d --force-recreate"));
  if (cmd == "compose:down-v")    return sh(compose_cmd(ctx.repo_root, "down -v"));

  // DB
  if (cmd == "db:ping")        return cmd_db_ping(ctx);
  if (cmd == "db:sql")         return cmd_db_sql(ctx, join_from(parts, 1));
  if (cmd == "db:tables")      return cmd_db_tables(ctx);
  if (cmd == "db:schemas")     return cmd_db_schemas(ctx);
  if (cmd == "db:describe")    return cmd_db_describe(ctx, arg(1));
  if (cmd == "db:count")       return cmd_db_count(ctx, arg(1));
  if (cmd == "db:stats")       return cmd_db_stats(ctx);
  if (cmd == "db:indexes")     return cmd_db_indexes(ctx, arg(1));
  if (cmd == "db:constraints") return cmd_db_constraints(ctx, arg(1));
  if (cmd == "db:sessions")    return cmd_db_sessions(ctx);
  if (cmd == "db:locks")       return cmd_db_locks(ctx);
  if (cmd == "db:kill")        return cmd_db_kill(ctx, arg(1));
  if (cmd == "db:vacuum")      return cmd_db_vacuum(ctx, arg(1));
  if (cmd == "db:analyze")     return cmd_db_analyze(ctx, arg(1));
  if (cmd == "db:top")         return cmd_db_top(ctx, arg(1));
  if (cmd == "db:psql")        return cmd_db_psql(ctx);
  if (cmd == "db:size")        return cmd_db_size(ctx);
  if (cmd == "db:extensions")  return cmd_db_extensions(ctx);
  if (cmd == "db:roles")       return cmd_db_roles(ctx);
  if (cmd == "db:uptime")      return cmd_db_uptime(ctx);
  if (cmd == "db:version")     return cmd_db_version(ctx);
  if (cmd == "db:connections") return cmd_db_connections(ctx);
  if (cmd == "db:slow")        return cmd_db_slow(ctx, arg(1));
  if (cmd == "db:bloat")       return cmd_db_bloat(ctx);
  if (cmd == "db:cache")       return cmd_db_cache(ctx);
  if (cmd == "db:replication") return cmd_db_replication(ctx);

  // Users
  if (cmd == "users:list")         return cmd_users_list(ctx, arg(1));
  if (cmd == "users:count")        return cmd_users_count(ctx);
  if (cmd == "users:find")         return cmd_users_find(ctx, arg(1));
  if (cmd == "users:show")         return cmd_users_show(ctx, arg(1));
  if (cmd == "users:create")       return cmd_users_create(ctx, arg(1));
  if (cmd == "users:disable")      return cmd_users_disable(ctx, arg(1));
  if (cmd == "users:enable")       return cmd_users_enable(ctx, arg(1));
  if (cmd == "users:delete")       return cmd_users_delete(ctx, arg(1));
  if (cmd == "users:roles")        return cmd_users_roles(ctx, arg(1));
  if (cmd == "users:sessions")     return cmd_users_sessions(ctx, arg(1));
  if (cmd == "users:recent")       return cmd_users_recent(ctx);
  if (cmd == "users:active-today") return cmd_users_active_today(ctx);

  // Sessions
  if (cmd == "sessions:active")  return cmd_sessions_active(ctx);
  if (cmd == "sessions:expired") return cmd_sessions_expired(ctx);
  if (cmd == "sessions:revoke")  return cmd_sessions_revoke(ctx, arg(1));
  if (cmd == "sessions:cleanup") return cmd_sessions_cleanup(ctx);
  if (cmd == "sessions:count")   return cmd_sessions_count(ctx);

  // Challenges
  if (cmd == "challenges:active")  return cmd_challenges_active(ctx);
  if (cmd == "challenges:cleanup") return cmd_challenges_cleanup(ctx);
  if (cmd == "challenges:count")   return cmd_challenges_count(ctx);

  // Roles & Perms
  if (cmd == "roles:list")    return cmd_roles_list(ctx);
  if (cmd == "roles:create")  return cmd_roles_create(ctx, arg(1));
  if (cmd == "roles:delete")  return cmd_roles_delete(ctx, arg(1));
  if (cmd == "roles:members") return cmd_roles_members(ctx, arg(1));
  if (cmd == "perms:list")    return cmd_perms_list(ctx);
  if (cmd == "perms:role")    return cmd_perms_role(ctx, arg(1));

  // OAuth
  if (cmd == "oauth:clients") return cmd_oauth_clients(ctx);
  if (cmd == "oauth:client")  return cmd_oauth_client_show(ctx, arg(1));
  if (cmd == "oauth:scopes")  return cmd_oauth_scopes(ctx);
  if (cmd == "oauth:consents") return cmd_oauth_consents(ctx, arg(1));
  if (cmd == "oauth:tokens")  return cmd_oauth_tokens(ctx);
  if (cmd == "oauth:codes")   return cmd_oauth_codes(ctx);
  if (cmd == "oauth:devices") return cmd_oauth_devices(ctx);

  // Keys
  if (cmd == "keys:list")   return cmd_keys_list(ctx);
  if (cmd == "keys:active") return cmd_keys_active(ctx);
  if (cmd == "keys:rotate") return cmd_keys_rotate(ctx);

  // TOTP
  if (cmd == "totp:users")    return cmd_totp_users(ctx);
  if (cmd == "totp:recovery") return cmd_totp_recovery(ctx, arg(1));

  // Audit
  if (cmd == "audit:recent") return cmd_audit_recent(ctx, arg(1));
  if (cmd == "audit:types")  return cmd_audit_types(ctx);
  if (cmd == "audit:user")   return cmd_audit_user(ctx, arg(1));
  if (cmd == "audit:stats")  return cmd_audit_stats(ctx, arg(1));
  if (cmd == "audit:purge")  return cmd_audit_purge(ctx, arg(1));
  if (cmd == "audit:count")  return cmd_audit_count(ctx);

  // API keys / webhooks / rate
  if (cmd == "apikeys:list")  return cmd_apikeys_list(ctx);
  if (cmd == "apikeys:revoke") return cmd_apikeys_revoke(ctx, arg(1));
  if (cmd == "webhooks:list") return cmd_webhooks_list(ctx);
  if (cmd == "logins")        return cmd_login_history(ctx, arg(1));
  if (cmd == "rate:limits")   return cmd_rate_limits(ctx);
  if (cmd == "rate:cleanup")  return cmd_rate_cleanup(ctx);

  // Social
  if (cmd == "social:list")   return cmd_social_list(ctx);
  if (cmd == "social:user")   return cmd_social_user(ctx, arg(1));
  if (cmd == "social:unlink") return cmd_social_unlink(ctx, arg(1), arg(2));

  // Env
  if (cmd == "env:show")   return cmd_env_show(ctx);
  if (cmd == "env:check")  return cmd_env_check(ctx);
  if (cmd == "env:diff")   return cmd_env_diff(ctx);
  if (cmd == "env:reload") return cmd_env_reload(ctx);

  // Watch
  if (cmd == "watch:status") return cmd_watch_status(ctx, safe_stoi(arg(1), 2));
  if (cmd == "watch:health") return cmd_watch_health(ctx, safe_stoi(arg(1), 2));

  // Aliases & history
  if (cmd == "alias:add")  return cmd_alias_add(ctx, parts);
  if (cmd == "alias:list") return cmd_alias_list(ctx);
  if (cmd == "alias:rm")   return cmd_alias_rm(ctx, parts);

  std::cout << yellow("  unknown: ") << cmd << "  " << dim("(type 'help')") << "\n";
  return 1;
}

// =====================
// REPL
// =====================
#if !defined(_WIN32)
static void on_sigint(int) {
  std::cout << "\n" << dim("  Tip: type exit or press Ctrl-D to quit.") << "\n";
  prompt_line();
  std::cout.flush();
}
#endif

static int repl(Ctx& ctx) {
#if !defined(_WIN32)
  std::signal(SIGINT, on_sigint);
#endif
  hacker_entrance();

  // Show env load status
  if (ctx.file_env.empty()) {
    std::cout << yellow("  ⚠  No env file loaded (") << ctx.env_file << yellow(").")
              << dim("  DB commands may fail.") << "\n\n";
  } else {
    std::cout << green("  ✔  Loaded ") << ctx.file_env.size()
              << " vars from " << dim(ctx.env_file) << "\n\n";
  }

  cmd_status(ctx);
  std::cout << "\n";

  while (g_running.load()) {
    prompt_line();
    std::string line;
    if (!std::getline(std::cin, line)) break;
    line = trim(line);
    if (line.empty()) continue;
    ctx.history.push_back(line);
    int rc = run_cmd(ctx, split_ws(line));
    if (rc != 0 && g_verbose)
      std::cout << dim("  exit: ") << yellow(std::to_string(rc)) << "\n";
  }
  std::cout << "\n" << dim("  bye\n");
  return 0;
}

// =====================
// main
// =====================
int main(int argc, char** argv) {
  Ctx ctx;
  ctx.env_file  = "schichtid.prod.env";
  ctx.repo_root = ".";

  bool force_repl = false;
  std::string one_shot;
  std::vector<std::string> one_args;

  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--env" && i + 1 < argc)    { ctx.env_file  = argv[++i]; }
    else if (a == "--repo" && i + 1 < argc) { ctx.repo_root = argv[++i]; }
    else if (a == "--no-color")           g_color   = false;
    else if (a == "--json")               g_json    = true;
    else if (a == "--verbose")            g_verbose = true;
    else if (a == "repl" || a == "shell" || a == "interactive") force_repl = true;
    else if (one_shot.empty())            one_shot  = a;
    else                                  one_args.push_back(a);
  }

  if (g_color) g_color = is_tty();

  // Load env file (handles inline comments + quoted values correctly)
  ctx.file_env = load_env_file_optional(ctx.env_file);

  // Built-in aliases (user can override with alias:add)
  ctx.aliases = {
    {"st",  "status"},
    {"hl",  "health"},
    {"dr",  "doctor"},
    {"m",   "metrics"},
    {"u",   "users:list"},
    {"s",   "sessions:active"},
    {"c",   "challenges:active"},
    {"w",   "watch:status"},
  };

  if (force_repl || one_shot.empty()) return repl(ctx);

  // One-shot mode: run single command then exit
  std::vector<std::string> parts = {one_shot};
  for (auto& x : one_args) parts.push_back(x);
  return run_cmd(ctx, parts);
}
