#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "action.h"

struct Event {
public:
  enum class Status {
    PENDING,
    ACTIVE,
    PAST, // TODO: придумать название
  }; // без третьего статуса будет бесконечный цикл в daemon

  uint64_t id = 0;                               // 0 -> undef
  std::chrono::system_clock::time_point start{}; // event start time/date
  std::chrono::seconds duration{};                // event duration
  std::string name;
  std::string description;
  bool is_checkable = false; // is check box available
  bool is_checked = false;   // is check box active
  Status status = Status::PENDING;
  std::vector<std::shared_ptr<Action>> actions;
};

int operator+(Event::Status s);

int64_t to_unix_seconds(std::chrono::system_clock::time_point tp);
std::chrono::system_clock::time_point from_unix_seconds(time_t unix_seconds);
