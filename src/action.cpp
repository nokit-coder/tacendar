#include "action.h"

#include <cstdio>
#include <memory>
#include <sqlite3.h>
#include <libnotify/notify.h>
#include <print>
#include <string>

ActionCommand::ActionCommand() : Action(ActionType::Command) {}

void Action::load_from_db(sqlite3_stmt *stmt) {
	for (int i = 0; i < sqlite3_column_count(stmt); i++) {
		std::string name = sqlite3_column_name(stmt, i);
		if ( name == "id"     ) id     =                           sqlite3_column_int64 (stmt, i) ;
		if ( name == "status" ) status = static_cast< Status     >(sqlite3_column_int   (stmt, i));
	}
}
void ActionCommand::load_from_db(sqlite3_stmt *stmt) {
  Action::load_from_db(stmt);

	for (int i = 0; i < sqlite3_column_count(stmt); i++) {
		std::string name = sqlite3_column_name(stmt, i);
		if ( name == "text1" ) command   = reinterpret_cast<const char *>(sqlite3_column_text  (stmt, i));
		if ( name == "text2" ) output    = reinterpret_cast<const char *>(sqlite3_column_text  (stmt, i));
		if ( name == "int1"  ) exit_code =                                sqlite3_column_int64 (stmt, i) ;
	}
}

void Action::save_to_db(sqlite3_stmt *stmt) const {
	int idx_id     = sqlite3_bind_parameter_index( stmt, ":id"     );
	int idx_type   = sqlite3_bind_parameter_index( stmt, ":type"   );
	int idx_status = sqlite3_bind_parameter_index( stmt, ":status" );

	if ( idx_id     > 0 ) { if (id == 0) sqlite3_bind_null  ( stmt, idx_id              ); }
	if ( idx_id     > 0 ) { if (id > 0)  sqlite3_bind_int64 ( stmt, idx_id,      id     ); }
	if ( idx_type   > 0 ) {              sqlite3_bind_int   ( stmt, idx_type,   +type   ); }
	if ( idx_status > 0 ) {              sqlite3_bind_int   ( stmt, idx_status, +status ); }
}
void ActionCommand::save_to_db(sqlite3_stmt *stmt) const {
  Action::save_to_db(stmt);

  int idx_text1 = sqlite3_bind_parameter_index( stmt, ":text1" );
  int idx_text2 = sqlite3_bind_parameter_index( stmt, ":text2" );
  int idx_int1  = sqlite3_bind_parameter_index( stmt, ":int1"  );
  int idx_int2  = sqlite3_bind_parameter_index( stmt, ":int2"  );

  if ( idx_text1 > 0 ) { sqlite3_bind_text ( stmt, idx_text1, command.c_str(), -1, SQLITE_TRANSIENT ); }
  if ( idx_text2 > 0 ) { sqlite3_bind_text ( stmt, idx_text2, output.c_str(),  -1, SQLITE_TRANSIENT ); }
  if ( idx_int1  > 0 ) { sqlite3_bind_int  ( stmt, idx_int1,  exit_code                             ); }
}

int operator+(Action::Status s) { return static_cast<int>(s); }
int operator+(ActionType t)     { return static_cast<int>(t); }

void ActionCommand::exec() {
  FILE *pipe = popen((command + " 2>/dev/null").c_str(), "r");
  if (!pipe) {
    exit_code = 127;
    output.clear();
    return;
  }

  output.clear();
  char buffer[128];
  while (fgets(buffer, sizeof(buffer), pipe)) { output += buffer; }

  int rc = pclose(pipe);
  exit_code = (rc == -1) ? 126 : WEXITSTATUS(rc);
}

void Action::print_debug() {
	printf("check action %lu(%i)\n", id, status); 
}
void ActionCommand::print_debug() {
  printf("check action %lu(%i) : \"%s\" : %i : \"%s\"\n", id, status, command.c_str(), exit_code, output.c_str());
}

ActionNotify::ActionNotify() : Action(ActionType::Notify) {}

void ActionNotify::save_to_db(sqlite3_stmt *stmt) const {
  Action::save_to_db(stmt);

  int idx_text1 = sqlite3_bind_parameter_index( stmt, ":text1" );
  int idx_text2 = sqlite3_bind_parameter_index( stmt, ":text2" );
  int idx_text3 = sqlite3_bind_parameter_index( stmt, ":text3" );
  int idx_text4 = sqlite3_bind_parameter_index( stmt, ":text4" );
  int idx_int1  = sqlite3_bind_parameter_index( stmt, ":int1"  );
  int idx_int2  = sqlite3_bind_parameter_index( stmt, ":int2"  );

  if (idx_text1 > 0) { sqlite3_bind_text ( stmt, idx_text1, title.c_str(), -1, SQLITE_TRANSIENT ); }
  if (idx_text2 > 0) { sqlite3_bind_text ( stmt, idx_text2, body.c_str(),  -1, SQLITE_TRANSIENT ); }
  if (idx_text3 > 0) { sqlite3_bind_text ( stmt, idx_text3, icon.c_str(),  -1, SQLITE_TRANSIENT ); }
  if (idx_text4 > 0) { sqlite3_bind_text ( stmt, idx_text4, category.c_str(), -1, SQLITE_TRANSIENT ); }
  if (idx_int1  > 0) { sqlite3_bind_int  ( stmt, idx_int1,  timeout                             ); }
  if (idx_int2  > 0) { sqlite3_bind_int  ( stmt, idx_int2,  static_cast<int>(urgency) ); }
}

void ActionNotify::load_from_db(sqlite3_stmt *stmt) {
  Action::load_from_db(stmt);

  for (int i = 0; i < sqlite3_column_count(stmt); i++) {
    std::string name = sqlite3_column_name(stmt, i);
    if ( name == "text1" ) title      = reinterpret_cast<const char *>(sqlite3_column_text (stmt, i));
    if ( name == "text2" ) body       = reinterpret_cast<const char *>(sqlite3_column_text (stmt, i));
    if ( name == "text3" ) icon       = reinterpret_cast<const char *>(sqlite3_column_text (stmt, i));
    if ( name == "text4" ) category   = reinterpret_cast<const char *>(sqlite3_column_text (stmt, i));
    if ( name == "int1"  ) timeout    =                                sqlite3_column_int  (stmt, i) ;
    if ( name == "int2"  ) urgency    = static_cast< NotifyUrgency >(sqlite3_column_int  (stmt, i));
  }
}

void ActionNotify::exec() {
  NotifyNotification *notification = notify_notification_new(
		title.c_str(),
		body.c_str(),
		icon.empty() ? nullptr : icon.c_str()
	);

  notify_notification_set_urgency(notification, urgency);
  if (timeout > 0) {
    notify_notification_set_timeout(notification, static_cast<uint32_t>(timeout));
  }

  notify_notification_show(notification, nullptr);
  g_object_unref(notification);
}

void ActionNotify::print_debug() {
  // printf("check action %lu(%i) : \"%s\" : \"%s\" : %i : %i : \"%s\" : \"%s\"\n", id, status, title.c_str(), body.c_str(), urgency, timeout_ms, category.c_str());
}

std::shared_ptr<Action> create_action(const ActionType type) {
	if (type == ActionType::Command) { return std::make_shared<ActionCommand>(); }
	if (type == ActionType::Notify) { return std::make_shared<ActionNotify>(); }
	return nullptr;
}
