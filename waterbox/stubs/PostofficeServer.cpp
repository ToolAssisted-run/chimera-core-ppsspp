// The ad hoc relay server (aemu_postoffice's, which PPSSPP v2.0 can run for
// the players of a local game) for the sandbox build: there is no network, so
// the server never listens and sceNetAdhoc's relay thread ends at its first
// pump, as it does upstream when the port is taken. Replaces the server's
// sources in extern/ppsspp/ext/aemu_postoffice/server_cpp (but its semaphore),
// which bring a web server and host sockets the sandbox has no use for.
#include "ext/aemu_postoffice/server_cpp/server.h"
#include "ext/aemu_postoffice/server_cpp/log.h"

namespace aemu_postoffice_server {

static void NoLog(const char *format, ...) {}
void (*LOG)(const char *format, ...) = NoLog;
void (*LOG_TS)(const char *format, ...) = NoLog;

Server::Server(const struct config &config) : stopping(false), dead(true), enet_server(nullptr) {}
Server::~Server() {}
ServerPumpStatus Server::pump() { return ServerPumpStatus::LISTEN_SOCK_DEAD; }
ServerPumpStatus Server::wait(int timeout_ms) { return ServerPumpStatus::LISTEN_SOCK_DEAD; }
// (empty upstream too; its file brings the sessions' socket code)
Session::~Session() {}

}  // namespace aemu_postoffice_server
