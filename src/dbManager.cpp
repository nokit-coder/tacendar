#include <cstdint>
#include <memory>
#include <sqlite3.h>
#include <string>
#include <vector>

#include "action.h"
#include "dbManager.h"
#include "event.h"

SqliteDb::SqliteDb(const std::string &filename) { open(filename); }

SqliteDb::~SqliteDb() {
  if (_db) {
    sqlite3_close(_db);
    _db = nullptr;
  }
}

bool SqliteDb::open(const std::string &filename) {
  _last_error.clear();

  if (_db) {
    sqlite3_close(_db);
    _db = nullptr;
  }

  int rc = sqlite3_open(filename.c_str(), &_db);
  if (rc != SQLITE_OK) {
    if (_db) {
      _last_error = sqlite3_errmsg(_db);
      sqlite3_close(_db);
      _db = nullptr;
    } else {
      _last_error = "sqlite3_open failed";
    }
    return false;
  }

  return true;
}

bool SqliteDb::ok() const { return _db != nullptr; }

const std::string &SqliteDb::last_error() const { return _last_error; }

bool SqliteDb::exec(const char sql[]) {
  _last_error.clear();
  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  char *err = nullptr;
  int rc = sqlite3_exec(_db, sql, nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    if (err) {
      _last_error = err;
      sqlite3_free(err);
    } else {
      _last_error = sqlite3_errmsg(_db);
    }
    return false;
  }

  if (err) {
    sqlite3_free(err);
  }
  return true;
}
bool SqliteDb::exec(const std::string &sql) { return exec(sql.c_str()); }

bool SqliteDb::create_tables() {
  _last_error.clear();
  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  // EVENTS
  const char *q1 = "CREATE TABLE IF NOT EXISTS events ("
                   "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "start_unix INTEGER NOT NULL,"
                   "duration_seconds INTEGER NOT NULL,"
                   "name TEXT NOT NULL,"
                   "description TEXT NOT NULL,"
                   "is_checkable INTEGER NOT NULL,"
                   "is_checked INTEGER NOT NULL,"
                   "status INTEGER NOT NULL"
                   ");";

  if (!exec(q1)) {
    return false;
  }

  // ACTIONS
  const char *q2 = "CREATE TABLE IF NOT EXISTS actions ("
                   "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "event_id INTEGER NOT NULL,"
                   "status INTEGER NOT NULL,"
                   "type INTEGER NOT NULL,"
                   "text1 TEXT NOT NULL DEFAULT '',"
                   "text2 TEXT NOT NULL DEFAULT '',"
                   "int1 INTEGER NOT NULL DEFAULT 0,"
                   "int2 INTEGER NOT NULL DEFAULT 0,"
                   "FOREIGN KEY(event_id) REFERENCES events(id)"
                   ");";

  if (!exec(q2)) {
    return false;
  }

  return true;
}

bool SqliteDb::insert_event(Event &event) {
  _last_error.clear();
  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  const char *q = "INSERT INTO events "
                  "(id, start_unix, duration_seconds, name, description, is_checkable, is_checked, status) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?) "
                  "ON CONFLICT(id) DO UPDATE SET "
                  "start_unix=excluded.start_unix, "
                  "duration_seconds=excluded.duration_seconds, "
                  "name=excluded.name, "
                  "description=excluded.description, "
                  "is_checkable=excluded.is_checkable, "
                  "is_checked=excluded.is_checked,"
                  "status=excluded.status;";

  sqlite3_stmt *stmt = nullptr;
  int rc = sqlite3_prepare_v2(_db, q, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    _last_error = sqlite3_errmsg(_db);
    return false;
  }

  if (event.id > 0) {
    sqlite3_bind_int64(stmt, 1, event.id);
  } else {
    sqlite3_bind_null(stmt, 1);
  }
  sqlite3_bind_int64(  stmt, 2,  to_unix_seconds(event.start)                       );
  sqlite3_bind_int64(  stmt, 3,  event.duration.count()                             );
  sqlite3_bind_text(   stmt, 4,  event.name.c_str(),          -1, SQLITE_TRANSIENT  );
  sqlite3_bind_text(   stmt, 5,  event.description.c_str(),   -1, SQLITE_TRANSIENT  );
  sqlite3_bind_int(    stmt, 6,  event.is_checkable                                 );
  sqlite3_bind_int(    stmt, 7,  event.is_checked                                   );
  sqlite3_bind_int(    stmt, 8, +event.status                                       );

  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    _last_error = sqlite3_errmsg(_db);
    sqlite3_finalize(stmt);
    return false;
  }

  if (event.id == 0) {
    event.id = sqlite3_last_insert_rowid(_db);
  }

  sqlite3_finalize(stmt);
  return true;
}

bool SqliteDb::insert_action(Action &action, const uint64_t &event_id) {
  _last_error.clear();
  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  const char *q = "INSERT INTO actions "
                  "(id, event_id, status, type, text1, text2, int1, int2) "
                  "VALUES "
                  "(:id, :event_id, :status, :type, :text1, :text2, :int1, :int2) "
                  "ON CONFLICT(id) DO UPDATE SET "
                  "event_id=excluded.event_id, "
                  "status=excluded.status, "
                  "text1=excluded.text1, "
                  "text2=excluded.text2, "
                  "int1=excluded.int1, "
                  "int2=excluded.int2";

  sqlite3_stmt *stmt = nullptr;
  int rc = sqlite3_prepare_v2(_db, q, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    _last_error = sqlite3_errmsg(_db);
    return false;
  }

	sqlite3_bind_int64(stmt, sqlite3_bind_parameter_index(stmt, ":event_id"), event_id);
  action.save_to_db(stmt);

  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    _last_error = sqlite3_errmsg(_db);
    sqlite3_finalize(stmt);
    return false;
  }

  if (action.id == 0) {
    action.id = sqlite3_last_insert_rowid(_db);
  }

  sqlite3_finalize(stmt);
  return true;
}

std::vector<std::shared_ptr<Event>> SqliteDb::fetch_events() {
	std::vector<std::shared_ptr<Event>> events;
	fetch_events(events);
	return events;
}

bool SqliteDb::fetch_events(std::vector<std::shared_ptr<Event>> &events) {
  events.clear();

  _last_error.clear();
  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  const char *q = "SELECT "

									"id, "
									"start_unix, "
									"duration_seconds, "
									"name, "
									"description, "
									"is_checkable, "
									"is_checked, "
									"status "

									"FROM events;";

  sqlite3_stmt *stmt;

  int rc = sqlite3_prepare_v2(_db, q, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    _last_error = sqlite3_errmsg(_db);
    return false;
  }

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    Event e;

    e.id           =                                  sqlite3_column_int ( stmt, 0   );
    e.start        = from_unix_seconds(               sqlite3_column_int ( stmt, 1 ) );
    e.duration     = std::chrono::seconds{             sqlite3_column_int ( stmt, 2 ) };
    e.name         = reinterpret_cast<const char *>(( sqlite3_column_text( stmt, 3 )));
    e.description  = reinterpret_cast<const char *>(( sqlite3_column_text( stmt, 4 )));
    e.is_checkable =                                  sqlite3_column_int ( stmt, 5   );
    e.is_checked   =                                  sqlite3_column_int ( stmt, 6   );
    e.status       = static_cast<Event::Status>(      sqlite3_column_int ( stmt, 7 ) );

    events.push_back(std::make_shared<Event>(e));
  }

  sqlite3_finalize(stmt);

  return true;
}

bool SqliteDb::fetch_next_event(std::shared_ptr<Event> &event, std::time_t now_unix) {
  event.reset();
  _last_error.clear();

  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  const char *q = "SELECT "

									"id, "
									"start_unix, "
									"duration_seconds, "
									"name, "
									"description, "
									"is_checkable, "
									"is_checked, "
									"status "

									"FROM events "
									"WHERE (status = ? AND start_unix + duration_seconds >= ?) "
									"ORDER BY start_unix ASC, id ASC "
									"LIMIT 1;";

  sqlite3_stmt *stmt = nullptr;
  int rc = sqlite3_prepare_v2(_db, q, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    _last_error = sqlite3_errmsg(_db);
    return false;
  }

  sqlite3_bind_int(   stmt, 1, static_cast<int>( Event::Status::STOPPED ));
  sqlite3_bind_int64( stmt, 2, static_cast<sqlite3_int64>( now_unix     ));

  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    Event e;

    e.id           =                                  sqlite3_column_int ( stmt, 0   );
    e.start        = from_unix_seconds(               sqlite3_column_int ( stmt, 1 ) );
    e.duration     = std::chrono::seconds{             sqlite3_column_int ( stmt, 2 ) };
    e.name         = reinterpret_cast<const char *>(( sqlite3_column_text( stmt, 3 )));
    e.description  = reinterpret_cast<const char *>(( sqlite3_column_text( stmt, 4 )));
    e.is_checkable =                                  sqlite3_column_int ( stmt, 5   );
    e.is_checked   =                                  sqlite3_column_int ( stmt, 6   );
    e.status       = static_cast<Event::Status>(      sqlite3_column_int ( stmt, 7 ) );

    event = std::make_shared<Event>(std::move(e));
  } else if (rc != SQLITE_DONE) {
    _last_error = sqlite3_errmsg(_db);
    sqlite3_finalize(stmt);
    return false;
  }

  sqlite3_finalize(stmt);

  return true;
}

bool SqliteDb::fetch_running_events(std::vector<std::shared_ptr<Event>> &events) {
  events.clear();
  _last_error.clear();

  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  const char *q = "SELECT "

									"id, "
									"start_unix, "
									"duration_seconds, "
									"name, "
									"description, "
									"is_checkable, "
									"is_checked, "
									"status "

									"FROM events "
									"WHERE (status = ?) "
									"ORDER BY start_unix ASC, id ASC ";

  sqlite3_stmt *stmt = nullptr;
  int rc = sqlite3_prepare_v2(_db, q, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    _last_error = sqlite3_errmsg(_db);
    return false;
  }

  sqlite3_bind_int(   stmt, 1, static_cast<int>( Event::Status::RUNNING ));

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    Event e;

    e.id           =                                  sqlite3_column_int ( stmt, 0   );
    e.start        = from_unix_seconds(               sqlite3_column_int ( stmt, 1 ) );
    e.duration     = std::chrono::seconds{             sqlite3_column_int ( stmt, 2 ) };
    e.name         = reinterpret_cast<const char *>(( sqlite3_column_text( stmt, 3 )));
    e.description  = reinterpret_cast<const char *>(( sqlite3_column_text( stmt, 4 )));
    e.is_checkable =                                  sqlite3_column_int ( stmt, 5   );
    e.is_checked   =                                  sqlite3_column_int ( stmt, 6   );
    e.status       = static_cast<Event::Status>(      sqlite3_column_int ( stmt, 7 ) );

    events.push_back(std::make_shared<Event>(e));
  }

  sqlite3_finalize(stmt);

	return true;
}

std::vector<std::shared_ptr<Action>> SqliteDb::fetch_actions(uint64_t event_id) {
	std::vector<std::shared_ptr<Action>> actions;
	fetch_actions(event_id, actions);
	return actions;
}

bool SqliteDb::fetch_actions(const uint64_t event_id, std::vector<std::shared_ptr<Action>> &actions) {
  actions.clear();

  _last_error.clear();
  if (!_db) {
    _last_error = "db is not open";
    return false;
  }

  const char *q = "SELECT "

									"id, "
									"type, "
									"status, "
									"text1, "
									"text2, "
									"int1, "
									"int2 "

									"FROM actions "
									"WHERE event_id = ?";

  sqlite3_stmt *stmt;

  int rc = sqlite3_prepare_v2(_db, q, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    _last_error = sqlite3_errmsg(_db);
    return false;
  }

  sqlite3_bind_int64(stmt, 1, event_id);

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    ActionType type = static_cast<ActionType>(sqlite3_column_int(stmt, 1));

    std::shared_ptr<Action> a;

    if (type == ActionType::Command) {
      a = std::make_shared<ActionCommand>();
    } else {
      continue;
    }

    a->load_from_db(stmt);

    actions.push_back(a);
  }

  sqlite3_finalize(stmt);

	return true;
}

bool auto_insert_event(SqliteDb &db, Event &event) {
  if (!db.insert_event(event)) { return false; }

  for (const auto &action : event.actions) {
    if (!db.insert_action(*action, event.id)) { return false; }
  }

  return true;
}

bool auto_insert_events(SqliteDb &db, std::vector<std::shared_ptr<Event>> &events) {
  for (const auto &event : events) {
    if (!auto_insert_event(db, *event)) { return false; }
  }

  return true;
}

std::vector<std::shared_ptr<Event>> auto_fetch_events(SqliteDb &db) {
	std::vector<std::shared_ptr<Event>> events;
	auto_fetch_events(db, events);
	return events;
}

bool auto_fetch_events(SqliteDb &db, std::vector<std::shared_ptr<Event>> &events) {
  events.clear();

  db.fetch_events(events);
  if (!db.last_error().empty()) { return false; }

  for (const auto &event : events) {
    db.fetch_actions(event->id, event->actions);
    if (!db.last_error().empty()) { return false; }
  }

	return true;
}
