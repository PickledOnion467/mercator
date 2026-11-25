#pragma once

#include "engine_identity.hpp"
#include <array>
#include <chrono>
#include <string>
#ifdef _WIN64 // WINDOWS
#define _WINSOCK_DEPRECATED_NO_WARNINGS 1
#ifndef WINSOCK2_IMPORTED
#define WINSOCK2_IMPORTED
#include <winsock2.h>
#include <ws2tcpip.h>
#endif
#else // NIX
#include <netinet/in.h>
#include <sys/socket.h>
#endif
#include "SPSCQueue.h"
#include "container_types.hpp"
#include "commands.hpp"

namespace sys {
struct state;
};

namespace network {

inline constexpr short default_server_port = engine::default_port;
// 2: the client introduces itself first, so that the server can return a known player to their country
inline constexpr uint8_t protocol_version = 2;

#ifdef _WIN64
typedef SOCKET socket_t;
#else
typedef int socket_t;
#endif

struct client_handshake_data {
	sys::player_name nickname;
	uint8_t password[16] = {0};
	uint8_t identity[16] = {0}; // random, kept by each player's computer
	uint8_t version = protocol_version;
	uint8_t is_probe = 0; // only asks which scenario is being played
	uint8_t reserved[30] = {0};
};

struct server_handshake_data {
	sys::checksum_key scenario_checksum;
	sys::checksum_key save_checksum;
	uint32_t seed;
	dcon::nation_id assigned_nation;
	uint8_t is_dedicated = 0;
	uint8_t reserved[63] = {0};
};

struct client_data {
	dcon::nation_id playing_as{};
	socket_t socket_fd = 0;
	struct sockaddr_storage address;

	client_handshake_data hshake_buffer;
	command::payload recv_buffer;
	size_t recv_count = 0;
	std::vector<char> send_buffer;
	std::vector<char> early_send_buffer;

	// accounting for save progress
	size_t total_sent_bytes = 0;
	size_t save_stream_offset = 0;
	size_t save_stream_size = 0;
	bool handshake = true;

	// dedicated server bookkeeping
	sys::date acked_date; // last day this client reported as finished
	std::chrono::steady_clock::time_point last_progress;
	bool needs_sync = false;
	uint32_t sync_count = 0;

	bool is_banned(sys::state& state) const;
	inline bool is_active() const {
		return socket_fd > 0;
	}
};

struct network_state {
	server_handshake_data s_hshake;
	sys::player_name nickname;
	sys::checksum_key current_save_checksum;
	struct sockaddr_storage address;
	rigtorp::SPSCQueue<command::payload> outgoing_commands;
	std::array<client_data, 128> clients;
	std::vector<struct in6_addr> v6_banlist;
	std::vector<struct in_addr> v4_banlist;
	std::string ip_address = "127.0.0.1";
	std::vector<char> send_buffer;
	std::vector<char> early_send_buffer;
	command::payload recv_buffer;
	std::vector<uint8_t> save_data; //client
	ankerl::unordered_dense::map<int32_t, sys::player_name> map_of_player_names;
	std::unique_ptr<uint8_t[]> current_save_buffer;
	size_t recv_count = 0;
	uint32_t current_save_length = 0;
	socket_t socket_fd = 0;
	uint8_t password[16] = { 0 };
	std::atomic<bool> save_slock = false;
	bool as_v6 = false;
	bool as_server = false;
	bool save_stream = false; //client
	bool is_new_game = true; // has save been loaded?
	bool out_of_sync = false; // network -> game state signal
	bool reported_oos = false; // has oos been reported to host yet?
	bool handshake = true; // if in handshake mode -> send handshake data
	bool as_dedicated = false; // server without a player of its own
	bool remote_is_dedicated = false; // client: the server runs on its own, so players share the speed controls
	bool headless = false; // no window: never show dialogs
	bool daily_check = false;
	bool was_populated = false;
	uint16_t port = uint16_t(default_server_port);
	uint16_t control_port = 0;
	socket_t control_socket = 0;
	socket_t control_client = 0;
	std::string control_input;
	sys::date last_saved_date; // server: autosaves that would only repeat what is already there are left out
	uint8_t identity[16] = { 0 };
	ankerl::unordered_dense::map<std::string, std::pair<std::string, std::string>> known_players; // identity -> tag, name
	ankerl::unordered_dense::map<std::string, dcon::nation_id> known_nations; // the same in this game, where a country may have changed its tag
	bool known_players_loaded = false;
	bool finished = false; //game can run after disconnection but only to show error messages

	network_state() : outgoing_commands(1024) {}
	~network_state() {}
};

void init(sys::state& state);
void send_and_receive_commands(sys::state& state);
void finish(sys::state& state, bool notify_host);
void ban_player(sys::state& state, client_data& client);
void kick_player(sys::state& state, client_data& client);
void switch_player(sys::state& state, dcon::nation_id new_n, dcon::nation_id old_n);
void write_network_save(sys::state& state);
void broadcast_save_to_clients(sys::state& state, command::payload& c, uint8_t const* buffer, uint32_t length, sys::checksum_key const& k);
void broadcast_to_clients(sys::state& state, command::payload& c);
// dedicated server: false while the slowest player is still working on earlier days
bool may_advance(sys::state& state);
// brings one player back to the exact state of the server; everyone else reloads in place, since a reloaded state is not bit-identical
void full_sync(sys::state& state, client_data& target);
// Every value of the running game, saved or not, written and read back. Loading a save leaves values that are derived over
// several days (profits, scores, investment) at zero, while players who stay keep theirs; afterwards all copies agree.
std::vector<std::byte> live_snapshot(sys::state& state);
void apply_snapshot(sys::state& state, std::byte const* data, size_t length);
void canonicalize(sys::state& state);
void clear_null_slots(sys::state& state);
bool load_dedicated_save(sys::state& state, native_string const& name);
void load_or_create_identity(sys::state& state);
void log(sys::state& state, std::string const& text);

struct probe_result {
	bool success = false;
	std::string message;
	native_string scenario_file; // the local scenario that matches the one on the server
};
// "name", "name:port"; IPv6 addresses need brackets to be given a port
void split_address(std::string const& text, std::string& host, uint16_t& port);
// Blocking (up to some seconds): asks a server which scenario it plays, and looks for it on this computer. Safe on any thread.
probe_result probe_server(std::string const& address, std::string const& password);

class port_forwarder {
private:
	std::mutex internal_wait;
	std::thread do_forwarding;
	bool started = false;
public:
	port_forwarder();
	void start_forwarding();
	~port_forwarder();
};

}
