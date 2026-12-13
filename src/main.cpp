#include <chrono>
#include <cstdlib>
#include <iostream>
#include <libnotify/notification.h>
#include <memory>
#include <print>
#include <libnotify/notify.h>

#include "event.h"
#include "action.h"
#include "dbManager.h"
#include "daemon.h"

SqliteDb db("db.db");

void if_err() {
	if (!db.last_error().empty()) {
		std::cout << "last error: <" << db.last_error() << ">" << '\n';
		exit(0);
	}
}

int main() {
	notify_init("tacendar");

	std::cout << db.create_tables() << '\n';
	if_err();

	// [ TEST DAEMON ]
	Daemon d(*(new SqliteDb("db.db")));
	// std::this_thread::sleep_for(std::chrono::seconds(1));
	d.start_daemon();

	std::this_thread::sleep_for(std::chrono::seconds(2));

	{
		Event e;
		e.id = 0;
		e.name = "e1";
		e.start = std::chrono::system_clock::now() + std::chrono::seconds(1);
		e.duration = std::chrono::seconds(2);

		auto a = std::make_shared<ActionNotify>();
		a->title = "test";
		a->body = "test nottification";
		a->icon = "mail-send";
		a->urgency = NOTIFY_URGENCY_LOW;
		a->category = "work";
		a->timeout = 1000;
		e.actions.push_back(a);

		std::println("insert event 1");
		auto_insert_event(db, e);
		if_err();
	}
	// std::println("notify");
	// d.notify();
	
	std::this_thread::sleep_for(std::chrono::seconds(5));
}
