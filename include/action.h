#pragma once

#include <cstdint>
#include <libnotify/notify.h>
#include <memory>
#include <sqlite3.h>
#include <string>

enum class ActionType {
  Command,
  Notify,
};

class Action {
public:
  enum class Status { // вариануты могут быть
    PENDING, //            WAITING
    RUNNING, // EXECUTING  ACTIVE
    COMPLETED,//           DONE
  };

  uint64_t id = 0; // 0 -> undef
  const ActionType type;
  Status status = Status::PENDING;

  Action(const ActionType &t) : type(t) {}
  virtual ~Action() = default;

  virtual void exec() = 0;
  virtual void save_to_db(sqlite3_stmt *stmt) const;
  virtual void load_from_db(sqlite3_stmt *stmt);
  virtual void print_debug();
};

int operator+(Action::Status s);
int operator+(ActionType t);

class ActionCommand : public Action {
public:
  ActionCommand();

  virtual void exec();
  void save_to_db(sqlite3_stmt *stmt) const;
  void load_from_db(sqlite3_stmt *stmt);
  void print_debug();

  std::string command;
  uint16_t exit_code = 0;
  std::string output;
};

class ActionNotify : public Action {
public:
  ActionNotify();

  virtual void exec();
  void save_to_db(sqlite3_stmt *stmt) const;
  void load_from_db(sqlite3_stmt *stmt);
  void print_debug();

  std::string title;
  std::string body;
  std::string icon;
  NotifyUrgency urgency = NOTIFY_URGENCY_NORMAL;
  uint32_t timeout = -1; // -1 -> default
  std::string category;
};

std::shared_ptr<Action> create_action(const ActionType type);
