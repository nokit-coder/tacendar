#include "daemon.h"
#include "action.h"
#include "dbManager.h"
#include "event.h"

#include <condition_variable>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <print>
#include <vector>
#include <sys/stat.h>

Daemon::Daemon(SqliteDb &db) : _db(db) {}

Daemon::~Daemon() {
	stop_daemon();
}

void Daemon::notify() {
	_cv.notify_all();
}

bool Daemon::start_daemon() {
	if (_is_running == true) { return false; }
	std::println(std::cout, "starting daemon");
	_is_running = true;
	daemon_proc = std::jthread(&Daemon::daemon, this);
	watchdog_proc = std::jthread(&Daemon::watchdog, this);
	return true;
}

bool Daemon::stop_daemon() {
	if (_is_running == false) { return false; }
	std::println(std::cout, "stopping daemon");
	_is_running = false;
	_cv.notify_one();
	if (daemon_proc.joinable()) { daemon_proc.join(); }
	if (watchdog_proc.joinable()) { watchdog_proc.join(); }
	return true;
}

void Daemon::daemon() {
	while (_is_running) {
		if (_db_changed) { _db_changed = false; std::println("db changed"); }

		std::unique_lock<std::mutex> lock(_mutex);

		// обработка всех running event
		{
			std::vector<std::shared_ptr<Event>> events;
			if (_db.fetch_running_events(events)) {
				for (const auto& event : events) {
					std::println("daemon: check running event {}({}, {}) : \"{}\"", event->name, event->id, +event->status, event->description); // DEBUG
					_db.fetch_actions(event->id, event->actions);
					for (const auto &action : event->actions) {
						action->print_debug(); // DEBUG

						if (action->status != Action::Status::PENDING) { continue; }
						std::println("daemon: execute action"); // DEBUG

						action->status = Action::Status::RUNNING;
						if (!_db.insert_action(*action, event->id)) {
							std::println("fuck... failed to update action: {}", _db.last_error());
							continue;
						}
						exec_action_in_thread(action, event->id);

						// break;
					}

					bool all_past = std::all_of(event->actions.begin(), event->actions.end(),
						[](const std::shared_ptr<Action> &a) {
							return a->status == Action::Status::COMPLETED;
						}
					);
					if (all_past) {
						std::println("daemon: mark event as past"); // DEBUG
						event->status = Event::Status::PAST;
						if (!_db.insert_event(*event)) {
							std::println("fuck... failed to update event: {}", _db.last_error()); // TODO: logging
						}
					}
				}
			}
		}

		// поиск ближайшего event дял обработки
		std::shared_ptr<Event> event;
		if (!_db.fetch_next_event(event, to_unix_seconds(std::chrono::system_clock::now()))) {
			std::println("failed to fetch next event: {}", _db.last_error());
		}

		// ожидание
		if (event != nullptr) {
			std::println("daemon: wait start"); // DEBUG
			_cv.wait_until(lock, event->start);
			std::println("daemon: wait end"); // DEBUG
		} else {
			// бесконечный сон
			std::println("daemon: sleep start"); // DEBUG
			_cv.wait(lock);
			std::println("daemon: sleep end"); // DEBUG
			continue;
		}

		if (!_is_running) { break; }
		if (_db_changed)  { continue; }

		// дебаг лог
	 	std::println("daemon: check event {}({}, {}) : \"{}\"", event->name, event->id, +event->status, event->description); // DEBUG

		// сохраняем в бд новый статус event
		if (event->status != Event::Status::ACTIVE) {
			event->status = Event::Status::ACTIVE;
			if (!_db.insert_event(*event)) {
				std::println("fuck... failed to update event: {}", _db.last_error());
				continue;
			}
		}
	}
}

void Daemon::watchdog() {
	while (_is_running) {
		std::this_thread::sleep_for(std::chrono::seconds(1));

		struct stat st;
		if (stat(_db.file_path().c_str(), &st) == 0) {
			std::time_t now_mtime = st.st_mtime;
			// std::println("watchdog: last {} {} now {}", _db.last_read(), _db.last_write(), now_mtime); // DEBUG

			if (now_mtime > _db.last_read() && now_mtime != _db.last_write()) {
				std::println("watchdog: db file changed"); // DEBUG
				_db_changed = true;
				_cv.notify_all();
			}
		}
	}
}

void Daemon::exec_action_in_thread(std::shared_ptr<Action> action, const uint64_t event_id) {
	action_procs.enqueue([this, action, event_id]() {
		std::println("action thread: executing action in thread"); // DEBUG

		action->exec();

		std::println("action thread: done executing action in thread"); // DEBUG

		{
			std::lock_guard<std::mutex> lock(this->_mutex);

			action->status = Action::Status::COMPLETED;

			if (!this->_db.insert_action(*action, event_id)) {
				std::println("fuck... failed to save action: {}", this->_db.last_error());
			}

			this->_db_changed = true;
		}

		this->_cv.notify_all();
	});
}

