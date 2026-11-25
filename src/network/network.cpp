#ifdef _WIN64 // WINDOWS
#ifndef _MSC_VER
#include <unistd.h>
#endif
#define _WINSOCK_DEPRECATED_NO_WARNINGS 1
#ifndef WINSOCK2_IMPORTED
#define WINSOCK2_IMPORTED
#include <winsock2.h>
#include <ws2tcpip.h>
#endif
#include <windows.h>
#include <natupnp.h>
#include <iphlpapi.h>
#include <Mstcpip.h>
#include <ip2string.h>
#include "pcp.h"
#else // NIX
#include <netinet/in.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <unistd.h>
#endif // ...
#include <string_view>
#include "system_state.hpp"
#include "commands.hpp"
#include "SPSCQueue.h"
#include "network.hpp"
#include <fstream>
#include <sstream>
#include <random>
#include <ctime>
#include "serialization.hpp"
#include "gui_error_window.hpp"

#define ZSTD_STATIC_LINKING_ONLY
#define XXH_NAMESPACE ZSTD_
#include "zstd.h"

#ifdef _WIN64
#pragma comment(lib, "Iphlpapi.lib")
#pragma comment(lib, "ntdll.lib")
#endif

namespace network {

//
// platform specific
//

struct local_addresses {
	std::string address;
	bool ipv6 = false;
};

port_forwarder::port_forwarder() { }

void port_forwarder::start_forwarding() {
#ifdef _WIN64
	if(started)
		return;

	internal_wait.lock();
	started = true;
	do_forwarding = std::thread{ [&]() {
		//setup forwarding
		if(!SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)))
			return;

		
		std::vector<local_addresses> found_locals;

		// try to figure out what the computer's local address is
		{
			IP_ADAPTER_ADDRESSES* adapter_addresses(NULL);
			IP_ADAPTER_ADDRESSES* adapter(NULL);

			// Start with a 16 KB buffer and resize if needed -
			// multiple attempts in case interfaces change while
			// we are in the middle of querying them.
			DWORD adapter_addresses_buffer_size = 16 * 1024;
			for(int attempts = 0; attempts != 3; ++attempts) {
				adapter_addresses = (IP_ADAPTER_ADDRESSES*)malloc(adapter_addresses_buffer_size);
				assert(adapter_addresses);

				DWORD error = GetAdaptersAddresses(
				  AF_UNSPEC,
				  GAA_FLAG_SKIP_ANYCAST |
				    GAA_FLAG_SKIP_MULTICAST |
				    GAA_FLAG_SKIP_DNS_SERVER |
				    GAA_FLAG_SKIP_FRIENDLY_NAME,
				  NULL,
				  adapter_addresses,
				  &adapter_addresses_buffer_size);

				if(ERROR_SUCCESS == error) {
					// We're done here, people!
					break;
				} else if(ERROR_BUFFER_OVERFLOW == error) {
					// Try again with the new size
					free(adapter_addresses);
					adapter_addresses = NULL;

					continue;
				} else {
					// Unexpected error code - log and throw
					free(adapter_addresses);
					adapter_addresses = NULL;

					// @todo
				}
			}

			// Iterate through all of the adapters
			for(adapter = adapter_addresses; NULL != adapter; adapter = adapter->Next) {
				// Skip loopback adapters
				if(IF_TYPE_SOFTWARE_LOOPBACK == adapter->IfType) {
					continue;
				}

				// Parse all IPv4 and IPv6 addresses
				for(
				  IP_ADAPTER_UNICAST_ADDRESS* address = adapter->FirstUnicastAddress;
				  NULL != address;
				  address = address->Next) {
					auto family = address->Address.lpSockaddr->sa_family;
					if(address->DadState != NldsPreferred && address->DadState != IpDadStatePreferred)
						continue;

					if(AF_INET == family) {
						// IPv4
						SOCKADDR_IN* ipv4 = reinterpret_cast<SOCKADDR_IN*>(address->Address.lpSockaddr);

						char str_buffer[INET_ADDRSTRLEN] = { 0 };
						inet_ntop(AF_INET, &(ipv4->sin_addr), str_buffer, INET_ADDRSTRLEN);
						found_locals.push_back(local_addresses{ std::string(str_buffer),  false});
					} else if(AF_INET6 == family) {
						// IPv6
						SOCKADDR_IN6* ipv6 = reinterpret_cast<SOCKADDR_IN6*>(address->Address.lpSockaddr);

						char str_buffer[INET6_ADDRSTRLEN] = { 0 };
						inet_ntop(AF_INET6, &(ipv6->sin6_addr), str_buffer, INET6_ADDRSTRLEN);

						std::string ipv6_str(str_buffer);

						// Detect and skip non-external addresses
						bool is_link_local(false);
						bool is_special_use(false);

						if(0 == ipv6_str.find("fe")) {
							char c = ipv6_str[2];
							if(c == '8' || c == '9' || c == 'a' || c == 'b') {
								is_link_local = true;
							}
						} else if(0 == ipv6_str.find("2001:0:")) {
							is_special_use = true;
						}

						if(!(is_link_local || is_special_use)) {
							found_locals.push_back(local_addresses{ std::string(ipv6_str), true });
						}
					} else {
						// Skip all other types of addresses
						continue;
					}
				}
			}

			// Cleanup
			free(adapter_addresses);
			adapter_addresses = NULL;
		}

		// try to add port mapping
		bool mapped_ports_with_upnp = false;
		if(found_locals.size() != 0) {
			IUPnPNAT* nat_interface = nullptr;
			IStaticPortMappingCollection* port_mappings = nullptr;
			IStaticPortMapping* opened_port = nullptr;

			BSTR proto = SysAllocString(L"TCP");
			BSTR desc = SysAllocString(L"Project Mercator Host");
			auto tmpwstr = simple_fs::utf8_to_native(found_locals[0].address);
			BSTR local_host = SysAllocString(tmpwstr.c_str());
			VARIANT_BOOL enabled = VARIANT_TRUE;

			if(SUCCEEDED(CoCreateInstance(__uuidof(UPnPNAT), NULL, CLSCTX_ALL, __uuidof(IUPnPNAT), (void**)&nat_interface)) && nat_interface) {
				if(SUCCEEDED(nat_interface->get_StaticPortMappingCollection(&port_mappings)) && port_mappings) {
					if(SUCCEEDED(port_mappings->Add(default_server_port, proto, default_server_port, local_host, enabled, desc, &opened_port)) && opened_port) {
						mapped_ports_with_upnp = true;
					}
				}
			}

			pcp_ctx_t* pcp_obj = nullptr;
			if(!mapped_ports_with_upnp) {
				pcp_obj = pcp_init(ENABLE_AUTODISCOVERY, NULL);

				sockaddr_storage source_ip;
				sockaddr_storage ext_ip;

				WORD wVersionRequested;
				WSADATA wsaData;

				wVersionRequested = MAKEWORD(2, 2);
				auto err = WSAStartup(wVersionRequested, &wsaData);

				memset(&source_ip, 0, sizeof(source_ip));
				memset(&ext_ip, 0, sizeof(ext_ip));

				if(found_locals[0].ipv6 == false) {
					((sockaddr_in*)(&source_ip))->sin_port = 19840;
					((sockaddr_in*)(&source_ip))->sin_addr.s_addr = inet_addr(found_locals[0].address.c_str());
					((sockaddr_in*)(&source_ip))->sin_family = AF_INET;

					((sockaddr_in*)(&ext_ip))->sin_port = 19840;
					((sockaddr_in*)(&ext_ip))->sin_family = AF_INET;
				} else {
					((sockaddr_in6*)(&source_ip))->sin6_port = 19840;
					PCSTR term = nullptr;
					RtlIpv6StringToAddressA(found_locals[0].address.c_str(), &term, &(((sockaddr_in6*)(&source_ip))->sin6_addr));
					((sockaddr_in6*)(&source_ip))->sin6_family = AF_INET6;

					((sockaddr_in6*)(&ext_ip))->sin6_port = 19840;
					((sockaddr_in6*)(&ext_ip))->sin6_family = AF_INET6;
				}

				auto flow = pcp_new_flow(pcp_obj, (sockaddr*)&source_ip, nullptr, (sockaddr*)&ext_ip, IPPROTO_TCP, 3600, nullptr);
				if(flow)
					pcp_wait(flow, 10000, 0);

			}

			// wait for destructor
			internal_wait.lock();

			if(pcp_obj) {
				pcp_terminate(pcp_obj, 0);
			}

			//cleanup forwarding
			if(port_mappings)
				port_mappings->Remove(default_server_port, proto);

			if(opened_port)
				opened_port->Release();
			if(port_mappings)
				port_mappings->Release();
			if(nat_interface)
				nat_interface->Release();

			SysFreeString(proto);
			SysFreeString(local_host);
			SysFreeString(desc);

			internal_wait.unlock();
		}
		CoUninitialize();
	} };
#else
#endif
}

port_forwarder::~port_forwarder() {
#ifdef _WIN64
	if(started) {
		internal_wait.unlock();
		do_forwarding.join();
	}
#else
#endif
}

std::string get_last_error_msg() {
#ifdef _WIN64
	auto err = WSAGetLastError();
	LPTSTR err_buf = nullptr;
	FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM, nullptr, err, 0, (LPTSTR)&err_buf, 0, nullptr);
	native_string err_text = err_buf;
	LocalFree(err_buf);
	return std::to_string(err) + " = " + simple_fs::native_to_utf8(err_text);
#else
	return std::string("Dummy");
#endif
}

static int internal_socket_recv(socket_t socket_fd, void *data, size_t n) {
#ifdef _WIN64
	// every connected socket is non-blocking: an orderly close arrives as zero bytes and must not be mistaken for "nothing yet"
	auto r = static_cast<int>(recv(socket_fd, reinterpret_cast<char *>(data), static_cast<int>(n), 0));
	if(r == 0) {
		WSASetLastError(WSAECONNRESET);
		return -1;
	}
	return r;
#else
	return recv(socket_fd, data, n, MSG_DONTWAIT);
#endif
}

static int internal_socket_send(socket_t socket_fd, const void *data, size_t n) {
#ifdef _WIN64
	return static_cast<int>(send(socket_fd, reinterpret_cast<const char *>(data), static_cast<int>(n), 0));
#else
	return send(socket_fd, data, n, MSG_NOSIGNAL);
#endif
}

template<typename F>
static int socket_recv(socket_t socket_fd, void* data, size_t len, size_t* m, F&& func) {
	while(*m < len) {
		int r = internal_socket_recv(socket_fd, reinterpret_cast<uint8_t*>(data) + *m, len - *m);
		if(r > 0) {
			*m += static_cast<size_t>(r);
		} else if(r < 0) { // error
#ifdef _WIN32
			int err = WSAGetLastError();
			if(err == WSAENOBUFS || err == WSAEWOULDBLOCK) {
				return 0;
			}
			return err;
#else
			return r;
#endif
		} else if(r == 0) {
			break;
		}
	}
	// Did we receive a command?
	if(*m >= len) {
		assert(*m <= len);
		*m = 0; // reset
		func();
	}
	return 0;
}

static int socket_send(socket_t socket_fd, std::vector<char>& buffer) {
	while(!buffer.empty()) {
		int r = internal_socket_send(socket_fd, buffer.data(), buffer.size());
		if(r > 0) {
			buffer.erase(buffer.begin(), buffer.begin() + static_cast<size_t>(r));
		} else if(r < 0) {
#ifdef _WIN32
			int err = WSAGetLastError();
			if(err == WSAENOBUFS || err == WSAEWOULDBLOCK) {
				return 0;
			}
			return err;
#else
			return r;
#endif
		} else if(r == 0) {
			break;
		}
	}
	return 0;
}

static void socket_add_to_send_queue(std::vector<char>& buffer, const void *data, size_t n) {
	buffer.resize(buffer.size() + n);
	std::memcpy(buffer.data() + buffer.size() - n, data, n);
}

static void socket_shutdown(socket_t socket_fd) {
	if(socket_fd > 0) {
#ifdef _WIN64
		shutdown(socket_fd, SD_BOTH);
		closesocket(socket_fd);
#else
		shutdown(socket_fd, SHUT_RDWR);
		close(socket_fd);
#endif
	}
}

// small messages at once, notice dead peers, never block the game
static void prepare_connection(socket_t socket_fd) {
#ifdef _WIN64
	int one = 1;
	setsockopt(socket_fd, IPPROTO_TCP, TCP_NODELAY, (char*)&one, sizeof(one));
	tcp_keepalive alive{ 1, 10'000, 2'000 };
	DWORD returned = 0;
	WSAIoctl(socket_fd, SIO_KEEPALIVE_VALS, &alive, sizeof(alive), nullptr, 0, &returned, nullptr, nullptr);
	u_long mode = 1;
	ioctlsocket(socket_fd, FIONBIO, &mode);
#endif
}

static socket_t socket_init_server(bool as_v6, struct sockaddr_storage& server_address, uint16_t port) {
	socket_t socket_fd = static_cast<socket_t>(socket(as_v6 ? AF_INET6 : AF_INET, SOCK_STREAM, IPPROTO_TCP));
#ifdef _WIN64
	if(socket_fd == static_cast<socket_t>(INVALID_SOCKET)) {
		window::emit_error_message("Network socket error: " + get_last_error_msg(), true);
	}
#else
	if(socket_fd < 0)
		std::abort();
#endif
	struct timeval timeout;
	timeout.tv_sec = 60;
	timeout.tv_usec = 0;
	int opt = 1;
#ifdef _WIN64
	if(setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt))) {
		window::emit_error_message("Network setsockopt [reuseaddr] error: " + get_last_error_msg(), true);
	}
	if(setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeout, sizeof(timeout)) < 0) {
		window::emit_error_message("Network setsockopt [rcvtimeo] error: " + get_last_error_msg(), true);
	}
	if(setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO, (char*)&timeout, sizeof(timeout)) < 0) {
		window::emit_error_message("Network setsockopt [sndtimeo] error: " + get_last_error_msg(), true);
	}
#else
	if(setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
		std::abort();
	}
	if(setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
		std::abort();
	}
	if(setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
		std::abort();
	}
#endif
	if(as_v6) {
		struct sockaddr_in6 v6_server_address;
		v6_server_address.sin6_addr = IN6ADDR_ANY_INIT;
		v6_server_address.sin6_family = AF_INET6;
		v6_server_address.sin6_port = htons(port);
		std::memcpy(&server_address, &v6_server_address, sizeof(v6_server_address));
	} else {
		struct sockaddr_in v4_server_address;
		v4_server_address.sin_addr.s_addr = INADDR_ANY;
		v4_server_address.sin_family = AF_INET;
		v4_server_address.sin_port = htons(port);
		std::memcpy(&server_address, &v4_server_address, sizeof(v4_server_address));
	}
	if(bind(socket_fd, (struct sockaddr*)&server_address, as_v6 ? sizeof(sockaddr_in6) : sizeof(sockaddr_in)) < 0) {
		window::emit_error_message("Network bind error: " + get_last_error_msg(), true);
	}
	if(listen(socket_fd, SOMAXCONN) < 0) {
		window::emit_error_message("Network listen error: " + get_last_error_msg(), true);
	}
#ifdef _WIN64
	u_long mode = 1; // 1 to enable non-blocking socket
	ioctlsocket(socket_fd, FIONBIO, &mode);
#endif
	return socket_fd;
}

static socket_t socket_init_client(bool& as_v6, struct sockaddr_storage& client_address, const char *ip_address, uint16_t port) {
	struct addrinfo hints;
	std::memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	struct addrinfo* result = NULL;
	if(getaddrinfo(ip_address, std::to_string(port).c_str(), &hints, &result) != 0) {
		window::emit_error_message("Network getaddrinfo error: " + get_last_error_msg(), true);
	}
	as_v6 = false;
	bool found = false;
	for(struct addrinfo* ptr = result; ptr != NULL; ptr = ptr->ai_next) {
		if(ptr->ai_socktype == SOCK_STREAM && ptr->ai_protocol == IPPROTO_TCP) {
			if(ptr->ai_family == AF_INET || ptr->ai_family == AF_INET6) {
				as_v6 = ptr->ai_family == AF_INET6;
				std::memcpy(&client_address, ptr->ai_addr, ptr->ai_addrlen);
				found = true;
			}
		}
	}
	freeaddrinfo(result);
	if(!found) {
		window::emit_error_message("No suitable host found", true);
	}
	socket_t socket_fd = static_cast<socket_t>(socket(as_v6 ? AF_INET6 : AF_INET, SOCK_STREAM, IPPROTO_TCP));
#ifdef _WIN64
	if(socket_fd == static_cast<socket_t>(INVALID_SOCKET)) {
		window::emit_error_message("Network socket error: " + get_last_error_msg(), true);
	}
#else
	if(socket_fd < 0) {
		window::emit_error_message("Network socket error: " + get_last_error_msg(), true);
	}
#endif
	if(connect(socket_fd, (const struct sockaddr*)&client_address, as_v6 ? sizeof(sockaddr_in6) : sizeof(sockaddr_in)) < 0) {
		window::emit_error_message("Network connect error: " + get_last_error_msg(), true);
	}
	prepare_connection(socket_fd);
	return socket_fd;
}

//
// non-platform specific
//

void log(sys::state& state, std::string const& text) {
	if(!state.network_state.as_dedicated && !state.network_state.headless)
		return;
	if(auto path = std::getenv("MERCATOR_SERVER_LOG"); path) {
		std::ofstream file(path, std::ios::app);
		auto const now = std::time(nullptr);
		char stamp[32] = { 0 };
		std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
		file << stamp << " " << text << std::endl;
	}
}

void split_address(std::string const& text, std::string& host, uint16_t& port) {
	host.clear();
	for(auto c : text) {
		if(uint8_t(c) > ' ')
			host += c;
	}
	if(!host.empty() && host[0] == '[') { // [IPv6]:port
		auto const end = host.find(']');
		if(end != std::string::npos) {
			if(end + 1 < host.size() && host[end + 1] == ':')
				port = uint16_t(std::atoi(host.c_str() + end + 2));
			host = host.substr(1, end - 1);
		}
	} else if(auto colon = host.find(':'); colon != std::string::npos && host.find(':', colon + 1) == std::string::npos) {
		port = uint16_t(std::atoi(host.c_str() + colon + 1));
		host.resize(colon);
	}
}

probe_result probe_server(std::string const& address, std::string const& password) {
	probe_result result;
#ifdef _WIN64
	std::string host;
	uint16_t port = uint16_t(default_server_port);
	split_address(address, host, port);
	if(host.empty() || port == 0) {
		result.message = "Enter the address of the server.";
		return result;
	}
	WSADATA data;
	if(WSAStartup(MAKEWORD(2, 2), &data) != 0) {
		result.message = "Windows networking is not available.";
		return result;
	}

	struct addrinfo hints;
	std::memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	struct addrinfo* found = nullptr;
	if(getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0) {
		result.message = "There is no server with this name.";
		WSACleanup();
		return result;
	}

	result.message = "The server cannot be reached.";
	for(auto* ptr = found; ptr && !result.success; ptr = ptr->ai_next) {
		auto const fd = socket(ptr->ai_family, SOCK_STREAM, IPPROTO_TCP);
		if(fd == INVALID_SOCKET)
			continue;
		u_long mode = 1;
		ioctlsocket(fd, FIONBIO, &mode);
		connect(fd, ptr->ai_addr, int(ptr->ai_addrlen));
		auto const wait_for = [&](bool writing) {
			fd_set wanted, failed;
			FD_ZERO(&wanted);
			FD_ZERO(&failed);
			FD_SET(fd, &wanted);
			FD_SET(fd, &failed);
			timeval limit{ 6, 0 };
			return select(0, writing ? nullptr : &wanted, writing ? &wanted : nullptr, &failed, &limit) > 0 && FD_ISSET(fd, &wanted);
		};
		if(wait_for(true)) {
			client_handshake_data hello;
			hello.is_probe = 1;
			std::memcpy(hello.password, password.data(), std::min(password.size(), sizeof(hello.password)));
			send(fd, reinterpret_cast<char const*>(&hello), int(sizeof(hello)), 0);
			server_handshake_data answer;
			size_t count = 0;
			bool waiting = true;
			while(waiting && count < sizeof(answer) && wait_for(false)) {
				auto const r = recv(fd, reinterpret_cast<char*>(&answer) + count, int(sizeof(answer) - count), 0);
				waiting = r > 0;
				if(r > 0)
					count += size_t(r);
			}
			if(count == sizeof(answer)) {
				auto dir = simple_fs::get_or_create_scenario_directory();
				for(auto const& uf : simple_fs::list_files(dir, NATIVE(".bin"))) {
					if(auto f = simple_fs::open_file(uf); f) {
						auto const contents = simple_fs::view_contents(*f);
						sys::scenario_header header;
						if(contents.file_size <= sys::sizeof_scenario_header(header))
							continue;
						sys::read_scenario_header(reinterpret_cast<uint8_t const*>(contents.data), header);
						if(header.version == sys::scenario_file_version && header.checksum.is_equal(answer.scenario_checksum)) {
							result.scenario_file = simple_fs::get_file_name(uf);
							result.success = true;
							break;
						}
					}
				}
				result.message = result.success ? "Connecting..." : "The server plays other mods than you have.";
				closesocket(fd);
				break;
			}
			result.message = "Refused: check the password and version.";
			closesocket(fd);
			break;
		}
		closesocket(fd);
	}
	freeaddrinfo(found);
	WSACleanup();
#else
	result.message = "Not available on this system.";
#endif
	return result;
}

static std::string identity_string(uint8_t const (&identity)[16]) {
	std::string result;
	bool any = false;
	constexpr char digits[] = "0123456789abcdef";
	for(auto b : identity) {
		any = any || b != 0;
		result += digits[b >> 4];
		result += digits[b & 15];
	}
	return any ? result : std::string{};
}

static std::string date_string(sys::state& state) {
	auto const d = state.current_date.to_ymd(state.start_date);
	return std::to_string(d.year) + "." + std::to_string(d.month) + "." + std::to_string(d.day);
}

void load_or_create_identity(sys::state& state) {
	auto const dir = simple_fs::get_or_create_settings_directory();
	if(auto f = simple_fs::open_file(dir, NATIVE("player_identity.bin")); f) {
		auto const content = simple_fs::view_contents(*f);
		if(content.file_size == sizeof(state.network_state.identity)) {
			std::memcpy(state.network_state.identity, content.data, sizeof(state.network_state.identity));
			return;
		}
	}
	std::random_device source;
	for(auto& b : state.network_state.identity)
		b = uint8_t(source());
	simple_fs::write_file(dir, NATIVE("player_identity.bin"), reinterpret_cast<char const*>(state.network_state.identity), uint32_t(sizeof(state.network_state.identity)));
}

static void init_control(sys::state& state);
static void load_known_players(sys::state& state);

static void report_client_error(sys::state& state, std::string const& text) {
	if(state.network_state.headless) {
		log(state, text);
		state.quit_signaled.store(true, std::memory_order::release);
	} else {
		ui::popup_error_window(state, "Network Error", text);
	}
}

static dcon::nation_id get_temp_nation(sys::state& state) {
	// give the client a "joining" nation, basically a temporal nation choosen
	// "randomly" that is tied to the client iself
	for(auto n : state.nations_by_rank)
		if(!state.world.nation_get_is_player_controlled(n) && state.world.nation_get_owned_province_count(n) > 0) {
			bool is_taken = false;
			for(auto& client : state.network_state.clients) {
				if(client.playing_as == n) {
					is_taken = true;
					break;
				}
			}
			if(!is_taken) {
				return n;
			}
		}
	return dcon::nation_id{ };
}

void init(sys::state& state) {
	if(state.network_mode == sys::network_mode_type::single_player)
		return; // Do nothing in singleplayer

	state.network_state.finished = false;
#ifdef _WIN64
    WSADATA data;
	if(WSAStartup(MAKEWORD(2, 2), &data) != 0) {
		window::emit_error_message("WSA startup error: " + get_last_error_msg(), true);
	}
#endif
	if(state.network_mode == sys::network_mode_type::host) {
		state.network_state.socket_fd = socket_init_server(state.network_state.as_v6, state.network_state.address, state.network_state.port);
	} else {
		assert(state.network_state.ip_address.size() > 0);
		state.network_state.socket_fd = socket_init_client(state.network_state.as_v6, state.network_state.address, state.network_state.ip_address.c_str(), state.network_state.port);
	}

	if(state.network_mode == sys::network_mode_type::client) {
		/* Introduce ourselves; the server answers with the country we get */
		client_handshake_data hshake;
		hshake.nickname = state.network_state.nickname;
		std::memcpy(hshake.password, state.network_state.password, sizeof(hshake.password));
		std::memcpy(hshake.identity, state.network_state.identity, sizeof(hshake.identity));
		socket_add_to_send_queue(state.network_state.send_buffer, &hshake, sizeof(hshake));
	}
	init_control(state);
	if(state.network_state.as_dedicated) {
		state.local_player_nation = dcon::nation_id{};
		load_known_players(state);
		state.network_state.last_saved_date = state.current_date;
		log(state, "server listening on port " + std::to_string(state.network_state.port));
		return;
	}

	// Host must have an already selected nation, to prevent issues...
	if(state.network_mode == sys::network_mode_type::host) {
		state.local_player_nation = get_temp_nation(state);
		assert(bool(state.local_player_nation));
		/* Materialize it into a command we send to new clients who connect and have to replay everything... */
		command::payload c;
		memset(&c, 0, sizeof(c));
		c.type = command::command_type::notify_player_joins;
		c.source = state.local_player_nation;
		c.data.player_name = state.network_state.nickname;
		state.network_state.outgoing_commands.push(c);
	}
}

static void disconnect_client(sys::state& state, client_data& client, bool graceful) {
	bool make_ai = graceful;
	if(state.network_state.as_dedicated && !client.handshake && client.playing_as) {
		log(state, "player left: " + std::string(client.hshake_buffer.nickname.to_string_view()));
		// In a running game the country waits for its player until somebody resumes the game.
		if(state.current_scene.game_in_progress) {
			command::notify_speed(state, dcon::nation_id{}, 0);
		} else {
			make_ai = true;
		}
	}
	if(command::can_notify_player_leaves(state, client.playing_as, make_ai)) {
		command::notify_player_leaves(state, client.playing_as, make_ai);
	}
	socket_shutdown(client.socket_fd);
	client.socket_fd = 0;
	client.send_buffer.clear();
	client.early_send_buffer.clear();
	client.total_sent_bytes = 0;
	client.save_stream_size = 0;
	client.save_stream_offset = 0;
	client.playing_as = dcon::nation_id{};
	client.recv_count = 0;
	client.handshake = true;
	client.needs_sync = false;
	client.sync_count = 0;
}

static uint8_t* write_network_compressed_section(uint8_t* ptr_out, uint8_t const* ptr_in, uint32_t uncompressed_size) {
	uint32_t decompressed_length = uncompressed_size;
	uint32_t section_length = uint32_t(ZSTD_compress(ptr_out + sizeof(uint32_t) * 2, ZSTD_compressBound(uncompressed_size), ptr_in,
		uncompressed_size, 6)); // the highest level would freeze the game for many seconds
	memcpy(ptr_out, &section_length, sizeof(uint32_t));
	memcpy(ptr_out + sizeof(uint32_t), &decompressed_length, sizeof(uint32_t));
	return ptr_out + sizeof(uint32_t) * 2 + section_length;
}

template<typename T>
static uint8_t const* with_network_decompressed_section(uint8_t const* ptr_in, T const& function) {
	uint32_t section_length = 0;
	uint32_t decompressed_length = 0;
	memcpy(&section_length, ptr_in, sizeof(uint32_t));
	memcpy(&decompressed_length, ptr_in + sizeof(uint32_t), sizeof(uint32_t));
	auto temp_buffer = std::unique_ptr<uint8_t[]>(new uint8_t[decompressed_length]);
	ZSTD_decompress(temp_buffer.get(), decompressed_length, ptr_in + sizeof(uint32_t) * 2, section_length);
	function(temp_buffer.get(), decompressed_length);
	return ptr_in + sizeof(uint32_t) * 2 + section_length;
}

bool client_data::is_banned(sys::state& state) const {
	if(state.network_state.as_v6) {
		auto sa = (struct sockaddr_in6 const*)&address;
		return std::find_if(state.network_state.v6_banlist.begin(), state.network_state.v6_banlist.end(), [&](auto const& a) {
			return std::memcmp(&sa->sin6_addr, &a, sizeof(a)) == 0;
		}) != state.network_state.v6_banlist.end();
	} else {
		auto sa = (struct sockaddr_in const*)&address;
		return std::find_if(state.network_state.v4_banlist.begin(), state.network_state.v4_banlist.end(), [&](auto const& a) {
			return std::memcmp(&sa->sin_addr, &a, sizeof(a)) == 0;
		}) != state.network_state.v4_banlist.end();
	}
}

static dcon::load_record live_fields(sys::state& state) {
	// Not only the fields meant for saves: some that change during play are stored with the scenario.
	auto result = state.world.serialize_entire_container_record();
	// belongs to this computer: fonts and languages, popup choices, army groups, compiled functions
	result.automated_army_group = false;
	result.automated_army_group__index = false;
	result.automated_army_group_owner = false;
	result.automated_army_group_hq = false;
	result.automated_army_group_provinces_defend = false;
	result.automated_army_group_provinces_enforce_control = false;
	result.automated_army_group_provinces_ferry_origin = false;
	result.automated_army_group_membership_regiment = false;
	result.automated_army_group_membership_regiment_regiment = false;
	result.automated_army_group_membership_regiment_army = false;
	result.automated_army_group_membership_navy = false;
	result.automated_army_group_membership_navy_navy = false;
	result.automated_army_group_membership_navy_army = false;
	result.regiment_automation_data = false;
	result.regiment_automation_data__index = false;
	result.regiment_automation_data_status = false;
	result.regiment_automation_data_task = false;
	result.regiment_automation_data_await_command_execution_flag = false;
	result.regiment_automation_data_target = false;
	result.regiment_automation_data_ferry_target = false;
	result.regiment_automation_data_ferry_origin = false;
	result.locale = false;
	result.locale_native_rtl = false;
	result.locale_prevent_letterspace = false;
	result.locale_display_name = false;
	result.locale_locale_name = false;
	result.locale_fallback = false;
	result.locale_resolved_language = false;
	result.locale_hb_script = false;
	result.locale_resolved_body_font = false;
	result.locale_resolved_header_font = false;
	result.locale_resolved_map_font = false;
	result.locale_body_font = false;
	result.locale_header_font = false;
	result.locale_map_font = false;
	result.locale_body_font_features = false;
	result.locale_header_font_features = false;
	result.locale_map_font_features = false;
	result.national_event_auto_choice = false;
	result.provincial_event_auto_choice = false;
	result.free_national_event_auto_choice = false;
	result.free_provincial_event_auto_choice = false;
	result.decision_hide_notification = false;
	result.nation_is_interesting = false;
	result.pop_type_migration_target_fn = false;
	result.pop_type_country_migration_target_fn = false;
	result.pop_type_issues_fns = false;
	result.pop_type_ideology_fns = false;
	result.pop_type_promotion_fns = false;
	result.stored_trigger_function = false;
	return result;
}

std::vector<std::byte> live_snapshot(sys::state& state) {
	auto const fields = live_fields(state);
	std::vector<std::byte> result(state.world.serialize_size(fields));
	auto* position = result.data();
	state.world.serialize(position, fields);
	result.resize(size_t(position - result.data()));
	return result;
}

void apply_snapshot(sys::state& state, std::byte const* data, size_t length) {
	auto const mask = live_fields(state);
	dcon::load_record loaded;
	auto const* position = data;
	state.world.deserialize(position, data + length, loaded, mask);
	clear_null_slots(state);

	// kept outside of the data container: the order in which nations buy goods, and what has to be recalculated
	auto const restore_order = [&](std::vector<dcon::nation_id>& order, auto const& rank_of) {
		std::vector<std::pair<uint16_t, dcon::nation_id>> ranked;
		for(const auto n : state.world.in_nation) {
			if(rank_of(n) != 0)
				ranked.emplace_back(rank_of(n), n);
		}
		std::sort(ranked.begin(), ranked.end(), [](auto const& a, auto const& b) {
			return a.first != b.first ? a.first < b.first : a.second.index() > b.second.index();
		});
		std::fill(order.begin(), order.end(), dcon::nation_id{});
		for(size_t i = 0; i < ranked.size() && i < order.size(); ++i)
			order[i] = ranked[i].second;
	};
	restore_order(state.nations_by_rank, [&](dcon::nation_id n) { return state.world.nation_get_rank(n); });
	restore_order(state.nations_by_industrial_score, [&](dcon::nation_id n) { return state.world.nation_get_industrial_rank(n); });
	restore_order(state.nations_by_military_score, [&](dcon::nation_id n) { return state.world.nation_get_military_rank(n); });
	restore_order(state.nations_by_prestige_score, [&](dcon::nation_id n) { return state.world.nation_get_prestige_rank(n); });
	state.adjacency_data_out_of_date = true;
	state.national_cached_values_out_of_date = true;
	state.diplomatic_cached_values_out_of_date = true;
}

void canonicalize(sys::state& state) {
	auto const snapshot = live_snapshot(state);
	apply_snapshot(state, snapshot.data(), snapshot.size());
}

// Adds the snapshot behind the save in the buffer that is about to be sent.
static void append_snapshot(sys::state& state) {
	auto const snapshot = live_snapshot(state);
	auto const old_length = state.network_state.current_save_length;
	auto combined = std::unique_ptr<uint8_t[]>(new uint8_t[old_length + ZSTD_compressBound(snapshot.size()) + sizeof(uint32_t) * 2]);
	std::memcpy(combined.get(), state.network_state.current_save_buffer.get(), old_length);
	auto* const end = write_network_compressed_section(combined.get() + old_length, reinterpret_cast<uint8_t const*>(snapshot.data()), uint32_t(snapshot.size()));
	state.network_state.current_save_length = uint32_t(end - combined.get());
	state.network_state.current_save_buffer = std::move(combined);
	apply_snapshot(state, snapshot.data(), snapshot.size());
}

void full_sync(sys::state& state, client_data& target) {
	state.network_state.is_new_game = false;
	std::vector<dcon::nation_id> players;
	for(const auto n : state.world.in_nation)
		if(state.world.nation_get_is_player_controlled(n))
			players.push_back(n);
	dcon::nation_id old_local_player_nation = state.local_player_nation;
	state.local_player_nation = dcon::nation_id{ };
	network::write_network_save(state);
	/* Then reload as if we loaded the save data */
	state.preload();
	with_network_decompressed_section(state.network_state.current_save_buffer.get(), [&state](uint8_t const* ptr_in, uint32_t length) {
		read_save_section(ptr_in, ptr_in + length, state);
	});
	for(const auto n : players)
		state.world.nation_set_is_player_controlled(n, true);
	state.fill_unsaved_data();
	for(const auto n : players)
		state.world.nation_set_is_player_controlled(n, true);
	state.local_player_nation = old_local_player_nation;
	append_snapshot(state);
	auto const checksum = state.get_save_checksum();
	{ /* everyone else goes through the same reload */
		command::payload c;
		memset(&c, 0, sizeof(command::payload));
		c.type = command::command_type::notify_reload;
		c.source = state.local_player_nation;
		c.data.notify_reload.checksum = checksum;
		for(auto& other_client : state.network_state.clients) {
			if(other_client.is_active() && !other_client.handshake && &other_client != &target)
				socket_add_to_send_queue(other_client.send_buffer, &c, sizeof(c));
		}
	}
	{
		command::payload c;
		memset(&c, 0, sizeof(command::payload));
		c.type = command::command_type::notify_save_loaded;
		c.source = state.local_player_nation;
		c.data.notify_save_loaded.target = target.playing_as;
		network::broadcast_save_to_clients(state, c, state.network_state.current_save_buffer.get(), state.network_state.current_save_length, checksum);
	}
	target.needs_sync = false;
	target.acked_date = state.current_date;
	target.last_progress = std::chrono::steady_clock::now();
}

static void send_post_handshake_commands(sys::state& state, network::client_data& client) {
	{ /* Tell this client about every other client, and everyone about this one */
		command::payload c;
		memset(&c, 0, sizeof(c));
		c.type = command::command_type::notify_player_joins;
		for(const auto n : state.world.in_nation) {
			if(n == client.playing_as) {
				c.source = client.playing_as;
				c.data.player_name = client.hshake_buffer.nickname;
				broadcast_to_clients(state, c);
				command::execute_command(state, c);
			} else if(n.get_is_player_controlled()) {
				c.source = n;
				c.data.player_name = state.network_state.map_of_player_names[n.id.index()];
				socket_add_to_send_queue(client.send_buffer, &c, sizeof(c));
			}
		}
	}
	client.acked_date = state.current_date;
	client.last_progress = std::chrono::steady_clock::now();
	/* A new game is identical everywhere; anything else has to be sent */
	if(!state.network_state.is_new_game)
		full_sync(state, client);
	if(state.current_scene.game_in_progress) {
		command::payload c;
		memset(&c, 0, sizeof(c));
		c.type = command::command_type::notify_start_game;
		c.source = state.local_player_nation;
		socket_add_to_send_queue(client.send_buffer, &c, sizeof(c));
	}
	{
		command::payload c;
		memset(&c, 0, sizeof(c));
		c.type = command::command_type::notify_speed;
		c.source = state.local_player_nation;
		c.data.advance_tick.speed = state.actual_game_speed.load();
		socket_add_to_send_queue(client.send_buffer, &c, sizeof(c));
	}
}

static std::string tag_of(sys::state& state, dcon::nation_id n) {
	return n ? nations::int_to_tag(state.world.national_identity_get_identifying_int(state.world.nation_get_identity_from_identity_holder(n))) : std::string("---");
}

// A player whose computer is known returns to the country they had.
static dcon::nation_id nation_for(sys::state& state, client_data& client) {
	if(state.network_state.as_dedicated) {
		if(auto it = state.network_state.known_nations.find(identity_string(client.hshake_buffer.identity)); it != state.network_state.known_nations.end()) {
			bool taken = false;
			for(auto& other : state.network_state.clients)
				taken = taken || (other.is_active() && &other != &client && other.playing_as == it->second);
			if(!taken && state.world.nation_is_valid(it->second) && state.world.nation_get_owned_province_count(it->second) != 0)
				return it->second;
		}
		if(auto it = state.network_state.known_players.find(identity_string(client.hshake_buffer.identity)); it != state.network_state.known_players.end()) {
			for(auto n : state.world.in_nation) {
				if(tag_of(state, n) != it->second.first || n.get_owned_province_count() == 0)
					continue;
				bool taken = false;
				for(auto& other : state.network_state.clients)
					taken = taken || (other.is_active() && &other != &client && other.playing_as == n);
				if(!taken)
					return n;
			}
		}
	}
	return get_temp_nation(state);
}

static void remember_players(sys::state& state) {
	if(!state.network_state.as_dedicated)
		return;
	bool changed = false;
	for(auto& client : state.network_state.clients) {
		auto const identity = identity_string(client.hshake_buffer.identity);
		if(!client.is_active() || client.handshake || identity.empty())
			continue;
		auto const entry = std::pair<std::string, std::string>{ tag_of(state, client.playing_as), std::string(client.hshake_buffer.nickname.to_string_view()) };
		state.network_state.known_nations[identity] = client.playing_as;
		auto& known = state.network_state.known_players[identity];
		if(known != entry) {
			known = entry;
			changed = true;
		}
	}
	if(!changed)
		return;
	std::string text;
	for(auto const& p : state.network_state.known_players)
		text += p.first + " " + p.second.first + " " + p.second.second + "\n";
	simple_fs::write_file(simple_fs::get_or_create_save_game_directory(), NATIVE("server_players.txt"), text.data(), uint32_t(text.size()));
}

static void load_known_players(sys::state& state) {
	if(auto f = simple_fs::open_file(simple_fs::get_or_create_save_game_directory(), NATIVE("server_players.txt")); f) {
		auto const content = simple_fs::view_contents(*f);
		std::istringstream text(std::string(content.data, content.file_size));
		std::string identity;
		std::string tag;
		std::string name;
		while(text >> identity >> tag) {
			std::getline(text, name);
			if(!name.empty() && name[0] == ' ')
				name.erase(0, 1);
			state.network_state.known_players[identity] = { tag, name };
		}
	}
}

static void announce(sys::state& state, dcon::nation_id source, std::string_view body) {
	command::chat_message(state, source, body, dcon::nation_id{});
}

// Requests that the player hosting a game would normally decide alone. True if nothing else has to be done.
static bool handle_dedicated_request(sys::state& state, client_data& client) {
	auto const& c = client.recv_buffer;
	switch(c.type) {
	case command::command_type::notify_speed: {
		if(!state.current_scene.game_in_progress)
			return true;
		auto const speed = std::clamp(c.data.advance_tick.speed, 0, 5);
		auto const before = state.actual_game_speed.load();
		if(speed == before)
			return true;
		if(before == 0) { // the game goes on without whoever is missing
			for(auto n : state.world.in_nation) {
				if(!n.get_is_player_controlled())
					continue;
				bool present = false;
				for(auto& other : state.network_state.clients)
					present = present || (other.is_active() && !other.handshake && other.playing_as == n);
				if(!present)
					command::notify_player_leaves(state, n, true);
			}
		}
		command::notify_speed(state, client.playing_as, speed);
		if(speed == 0)
			announce(state, client.playing_as, "(paused the game)");
		else if(before == 0)
			announce(state, client.playing_as, "(resumed the game)");
		return true;
	}
	case command::command_type::notify_start_game:
		if(state.current_scene.starting_scene) {
			state.network_state.is_new_game = false;
			command::notify_start_game(state, client.playing_as);
			log(state, "game started");
		}
		return true;
	case command::command_type::notify_stop_game:
		if(state.current_scene.game_in_progress) {
			command::notify_speed(state, client.playing_as, 0);
			command::notify_stop_game(state, client.playing_as);
		}
		return true;
	case command::command_type::notify_player_oos:
		log(state, "desync reported by " + std::string(client.hshake_buffer.nickname.to_string_view()) + " on " + date_string(state));
		client.needs_sync = true;
		return true;
	default:
		return false;
	}
}

bool may_advance(sys::state& state) {
	constexpr int32_t max_days_ahead = 5;
	for(auto& client : state.network_state.clients) {
		if(!client.is_active() || client.handshake)
			continue;
		if(int32_t(state.current_date.value) - int32_t(client.acked_date.value) >= max_days_ahead)
			return false;
	}
	return true;
}

static void autosave_if_changed(sys::state& state) {
	if(state.network_state.last_saved_date != state.current_date)
		sys::write_save_file(state, sys::save_type::autosave);
}

static void update_dedicated(sys::state& state) {
	int32_t active = 0;
	for(auto& client : state.network_state.clients) {
		if(!client.is_active())
			continue;
		if(client.handshake)
			continue;
		++active;
		if(client.needs_sync) {
			++client.sync_count;
			log(state, "repairing " + std::string(client.hshake_buffer.nickname.to_string_view()) + " (" + std::to_string(client.sync_count) + ")");
			if(client.sync_count == 5) { // something is wrong beyond a single slip: let people see it
				announce(state, client.playing_as, "(keeps losing sync, game paused)");
				command::notify_speed(state, dcon::nation_id{}, 0);
			}
			full_sync(state, client);
		}
		// nothing from a player who is holding everyone up
		if(state.current_date.value <= client.acked_date.value)
			client.last_progress = std::chrono::steady_clock::now();
		if(state.current_date.value > client.acked_date.value
			&& std::chrono::steady_clock::now() - client.last_progress > std::chrono::seconds(120)) {
			log(state, "no response from " + std::string(client.hshake_buffer.nickname.to_string_view()));
			disconnect_client(state, client, false);
		}
	}
	if(state.network_state.was_populated && active == 0) {
		state.actual_game_speed = 0;
		if(state.current_scene.game_in_progress) {
			autosave_if_changed(state);
			log(state, "everyone left: paused and saved");
		}
	}
	state.network_state.was_populated = active > 0;
	remember_players(state);
}

static void receive_from_clients(sys::state& state) {
	for(auto& client : state.network_state.clients) {
		if(!client.is_active())
			continue;
		int r = 0;
		if(client.handshake) {
			r = socket_recv(client.socket_fd, &client.hshake_buffer, sizeof(client.hshake_buffer), &client.recv_count, [&]() {
				if(client.hshake_buffer.version != protocol_version
					|| std::memcmp(client.hshake_buffer.password, state.network_state.password, sizeof(state.network_state.password)) != 0) {
					log(state, "connection refused: wrong version or password");
					disconnect_client(state, client, false);
					return;
				}
				if(client.hshake_buffer.is_probe) {
					server_handshake_data hshake;
					hshake.seed = 0;
					hshake.scenario_checksum = state.scenario_checksum;
					hshake.is_dedicated = state.network_state.as_dedicated ? 1 : 0;
					socket_add_to_send_queue(client.send_buffer, &hshake, sizeof(hshake));
					socket_send(client.socket_fd, client.send_buffer);
					disconnect_client(state, client, false);
					return;
				}
				auto const identity = identity_string(client.hshake_buffer.identity);
				for(auto& other : state.network_state.clients) { // a lost connection that has not timed out yet
					if(&other != &client && other.is_active() && !other.handshake && !identity.empty()
						&& identity_string(other.hshake_buffer.identity) == identity)
						disconnect_client(state, other, false);
				}
				client.playing_as = nation_for(state, client);
				if(!client.playing_as) {
					disconnect_client(state, client, false);
					return;
				}
				{ /* Tell the client their assigned nation */
					server_handshake_data hshake;
					hshake.seed = state.game_seed;
					hshake.assigned_nation = client.playing_as;
					hshake.scenario_checksum = state.scenario_checksum;
					hshake.save_checksum = state.get_save_checksum();
					hshake.is_dedicated = state.network_state.as_dedicated ? 1 : 0;
					socket_add_to_send_queue(client.send_buffer, &hshake, sizeof(hshake));
				}
				/* Exit from handshake mode */
				client.handshake = false;
				log(state, "player joined: " + std::string(client.hshake_buffer.nickname.to_string_view()) + " as " + tag_of(state, client.playing_as));
				send_post_handshake_commands(state, client);
				remember_players(state);
				state.game_state_updated.store(true, std::memory_order::release);
			});
		} else {
			bool received = true;
			for(int32_t budget = 64; budget > 0 && received && r == 0 && client.is_active(); --budget) {
			received = false;
			r = socket_recv(client.socket_fd, &client.recv_buffer, sizeof(client.recv_buffer), &client.recv_count, [&]() {
				received = true;
				if(client.recv_buffer.type == command::command_type::notify_tick_ack) {
					client.acked_date.value = decltype(client.acked_date.value)(client.recv_buffer.data.advance_tick.speed);
					client.last_progress = std::chrono::steady_clock::now();
					return;
				}
				if(state.network_state.as_dedicated && handle_dedicated_request(state, client))
					return;
				switch(client.recv_buffer.type) {
				case command::command_type::invalid:
				case command::command_type::notify_player_ban:
				case command::command_type::notify_player_kick:
				case command::command_type::notify_save_loaded:
				case command::command_type::notify_reload:
				case command::command_type::advance_tick:
				case command::command_type::notify_start_game:
				case command::command_type::notify_stop_game:
				case command::command_type::notify_pause_game:
				case command::command_type::notify_player_joins:
				case command::command_type::save_game:
					break; // has to be valid/sendable by client
				default:
					/* Has to be from the nation of the client proper - and early
					discard invalid commands */
					if(client.recv_buffer.source == client.playing_as
					&& command::can_perform_command(state, client.recv_buffer)) {
						state.network_state.outgoing_commands.push(client.recv_buffer);
					}
					break;
				}
#ifndef NDEBUG
				state.console_log("host:recv:client_cmd: " + std::to_string(uint32_t(client.recv_buffer.type)));
#endif
			});
			}
		}
		if(r != 0) { // error
#if !defined(NDEBUG) && defined(_WIN32)
			state.console_log("host:disconnect: in-receive err=" + std::to_string(int32_t(r)) + "::" + get_last_error_msg());
#endif
			network::disconnect_client(state, client, false);
		}
	}
}

void write_network_save(sys::state& state) {
	/* A save lock will be set when we load a save, naturally loading a save implies
	that we have done preload/fill_unsaved so we will skip doing that again, to save a
	bit of sanity on our miserable CPU */
	size_t length = sizeof_save_section(state);
	auto save_buffer = std::unique_ptr<uint8_t[]>(new uint8_t[length]);
	/* Clear the player nation */
	assert(state.local_player_nation == dcon::nation_id{ });
	write_save_section(save_buffer.get(), state); //writeoff data
	// this is an upper bound, since compacting the data may require less space
	state.network_state.current_save_buffer.reset(new uint8_t[ZSTD_compressBound(length) + sizeof(uint32_t) * 2]);
	auto buffer_position = write_network_compressed_section(state.network_state.current_save_buffer.get(), save_buffer.get(), uint32_t(length));
	state.network_state.current_save_length = uint32_t(buffer_position - state.network_state.current_save_buffer.get());
	state.network_state.current_save_checksum = state.get_save_checksum();
}

void broadcast_save_to_clients(sys::state& state, command::payload& c, uint8_t const* buffer, uint32_t length, sys::checksum_key const& k) {
	assert(length > 0);
	assert(c.type == command::command_type::notify_save_loaded);
	c.data.notify_save_loaded.checksum = k;
	for(auto& client : state.network_state.clients) {
		if(!client.is_active() || client.handshake)
			continue;
		bool send_full = (client.playing_as == c.data.notify_save_loaded.target) || (!c.data.notify_save_loaded.target);
		if(send_full && !state.network_state.is_new_game) {
			/* And then we have to first send the command payload itself */
			client.save_stream_size = size_t(length);
			c.data.notify_save_loaded.length = size_t(length);
			socket_add_to_send_queue(client.send_buffer, &c, sizeof(c));
			/* And then the bulk payload! */
			client.save_stream_offset = client.total_sent_bytes + client.send_buffer.size();
			socket_add_to_send_queue(client.send_buffer, buffer, size_t(length));
#ifndef NDEBUG
			state.console_log("host:send:save: " + std::to_string(uint32_t(length)));
#endif
		}
	}
}

void broadcast_to_clients(sys::state& state, command::payload& c) {
	if(c.type == command::command_type::save_game)
		return;
	assert(c.type != command::command_type::notify_save_loaded);
	/* Propagate to all the clients */
	for(auto& client : state.network_state.clients) {
		if(client.is_active() && !client.handshake) {
			socket_add_to_send_queue(client.send_buffer, &c, sizeof(c));
		}
	}
}

static void accept_new_clients(sys::state& state) {
	/* Check if any new clients are to join us */
	fd_set rfds;
	FD_ZERO(&rfds);
	FD_SET(state.network_state.socket_fd, &rfds);
	struct timeval tv{};
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	if(select(socket_t(int(state.network_state.socket_fd) + 1), &rfds, nullptr, nullptr, &tv) <= 0)
		return;
	
	// Find available slot for client
	for(auto& client : state.network_state.clients) {
		if(client.is_active())
			continue;
		client.send_buffer.clear();
		client.playing_as = dcon::nation_id{};
		socklen_t addr_len = state.network_state.as_v6 ? sizeof(sockaddr_in6) : sizeof(sockaddr_in);
		client.socket_fd = accept(state.network_state.socket_fd, (struct sockaddr*)&client.address, &addr_len);
		if(client.is_banned(state)) {
			disconnect_client(state, client, false);
			break;
		}
		if(state.current_scene.final_scene) {
			disconnect_client(state, client, false);
			break;
		}
		prepare_connection(client.socket_fd);
		client.handshake = true;
		client.recv_count = 0;
		return;
	}
}

bool load_dedicated_save(sys::state& state, native_string const& name) {
	std::vector<dcon::nation_id> players;
	for(const auto n : state.world.in_nation)
		if(state.world.nation_get_is_player_controlled(n))
			players.push_back(n);
	state.preload();
	bool const loaded = name.empty() ? sys::try_read_scenario_as_save_file(state, state.loaded_scenario_file) : sys::try_read_save_file(state, name);
	if(!loaded)
		sys::try_read_scenario_as_save_file(state, state.loaded_scenario_file);
	state.network_state.known_nations.clear();
	state.network_state.is_new_game = false;
	state.network_state.last_saved_date = state.current_date;
	state.local_player_nation = dcon::nation_id{};
	network::write_network_save(state);
	state.fill_unsaved_data();
	for(const auto n : players)
		state.world.nation_set_is_player_controlled(n, true);
	append_snapshot(state);
	command::payload c;
	memset(&c, 0, sizeof(command::payload));
	c.type = command::command_type::notify_save_loaded;
	network::broadcast_save_to_clients(state, c, state.network_state.current_save_buffer.get(), state.network_state.current_save_length, state.get_save_checksum());
	for(auto& client : state.network_state.clients) {
		client.acked_date = state.current_date;
		client.last_progress = std::chrono::steady_clock::now();
	}
	return loaded;
}

//
// control port: one line in, one line out, only reachable from the same computer
//
static void init_control(sys::state& state) {
#ifdef _WIN64
	if(state.network_state.control_port == 0)
		return;
	auto fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	sockaddr_in address{};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	address.sin_port = htons(state.network_state.control_port);
	if(bind(fd, (sockaddr*)&address, sizeof(address)) < 0 || listen(fd, 1) < 0) {
		log(state, "control port unavailable");
		closesocket(fd);
		return;
	}
	u_long mode = 1;
	ioctlsocket(fd, FIONBIO, &mode);
	state.network_state.control_socket = fd;
#endif
}

static std::string json_text(std::string_view text) {
	std::string result = "\"";
	for(auto c : text) {
		if(c == '"' || c == '\\')
			result += '\\';
		if(uint8_t(c) >= 32 && uint8_t(c) < 127)
			result += c;
		else
			result += '?';
	}
	return result + "\"";
}

static std::string control_status(sys::state& state) {
	std::string result = "{\"date\":" + json_text(date_string(state))
		+ ",\"in_game\":" + (state.current_scene.game_in_progress ? "true" : "false")
		+ ",\"speed\":" + std::to_string(state.actual_game_speed.load())
		+ ",\"out_of_sync\":" + (state.network_state.out_of_sync ? "true" : "false")
		+ ",\"playing_as\":" + json_text(tag_of(state, state.local_player_nation))
		+ ",\"players\":[";
	bool first = true;
	for(auto& client : state.network_state.clients) {
		if(!client.is_active() || client.handshake)
			continue;
		if(!first)
			result += ",";
		first = false;
		result += "{\"name\":" + json_text(client.hshake_buffer.nickname.to_string_view()) + ",\"tag\":" + json_text(tag_of(state, client.playing_as))
			+ ",\"behind\":" + std::to_string(int32_t(state.current_date.value) - int32_t(client.acked_date.value))
			+ ",\"repairs\":" + std::to_string(client.sync_count) + "}";
	}
	return result + "]}";
}

static std::string run_control_command(sys::state& state, std::string const& line) {
	std::istringstream text(line);
	std::string verb;
	std::string argument;
	text >> verb;
	std::getline(text, argument);
	while(!argument.empty() && argument.front() == ' ')
		argument.erase(0, 1);
	bool const host = state.network_mode == sys::network_mode_type::host;
	if(verb == "status")
		return control_status(state);
	if(verb == "checksum") {
		auto const k = state.get_save_checksum();
		std::string result;
		constexpr char digits[] = "0123456789abcdef";
		for(auto b : k.key) {
			result += digits[b >> 4];
			result += digits[b & 15];
		}
		return date_string(state) + " " + result;
	}
	if(verb == "speed") {
		auto const speed = std::clamp(std::atoi(argument.c_str()), 0, 5);
		command::notify_speed(state, state.local_player_nation, speed);
		return "ok";
	}
	if(verb == "start") {
		if(host)
			state.network_state.is_new_game = false;
		command::notify_start_game(state, state.local_player_nation);
		return "ok";
	}
	if(verb == "lobby") {
		command::notify_stop_game(state, state.local_player_nation);
		return "ok";
	}
	if(verb == "pick") {
		for(auto n : state.world.in_nation) {
			if(tag_of(state, n) == argument) {
				if(!command::can_notify_player_picks_nation(state, state.local_player_nation, n))
					return "error: not available";
				command::notify_player_picks_nation(state, state.local_player_nation, n);
				return "ok";
			}
		}
		return "error: no such country";
	}
	if(verb == "quit") {
		if(host && state.network_state.as_dedicated && state.current_scene.game_in_progress)
			autosave_if_changed(state);
		state.quit_signaled.store(true, std::memory_order::release);
		return "ok";
	}
	if(host && state.network_state.as_dedicated) {
		if(verb == "save") {
			sys::write_save_file(state, sys::save_type::normal, argument);
			return "ok";
		}
		if(verb == "autosave") {
			autosave_if_changed(state);
			return "ok";
		}
		if(verb == "load" || verb == "new") {
			if(state.current_scene.game_in_progress)
				return "error: return to the lobby first";
			return load_dedicated_save(state, verb == "new" ? native_string{} : simple_fs::utf8_to_native(argument)) ? "ok" : "error: could not be loaded";
		}
		if(verb == "kick") {
			for(auto& client : state.network_state.clients) {
				if(client.is_active() && !client.handshake && client.hshake_buffer.nickname.to_string_view() == argument) {
					disconnect_client(state, client, true);
					return "ok";
				}
			}
			return "error: no such player";
		}
	}
	if(verb == "step" && host && std::getenv("ALICE_NET_TEST")) {
		command::advance_tick(state, state.local_player_nation);
		return "ok";
	}
	if(verb == "dump" && std::getenv("ALICE_NET_TEST")) { // every field, saved or not
		auto loaded = state.world.serialize_entire_container_record();
		auto buffer = std::unique_ptr<std::byte[]>(new std::byte[state.world.serialize_size(loaded)]);
		auto position = buffer.get();
		state.world.serialize(position, loaded);
		std::ofstream file(argument, std::ios::binary);
		file.write(reinterpret_cast<char const*>(buffer.get()), position - buffer.get());
		return "ok";
	}
	if(verb == "corrupt" && std::getenv("ALICE_NET_TEST")) { // tests only: make this copy differ from everyone else's
		for(auto n : state.world.in_nation)
			n.set_prestige(n.get_prestige() + 1.0f);
		return "ok";
	}
	return "error: unknown command";
}

static void poll_control(sys::state& state) {
#ifdef _WIN64
	if(state.network_state.control_socket == 0)
		return;
	if(state.network_state.control_client == 0) {
		auto fd = accept(state.network_state.control_socket, nullptr, nullptr);
		if(fd == INVALID_SOCKET)
			return;
		u_long mode = 1;
		ioctlsocket(fd, FIONBIO, &mode);
		state.network_state.control_client = fd;
		state.network_state.control_input.clear();
	}
	char buffer[512];
	auto const r = recv(state.network_state.control_client, buffer, int(sizeof(buffer)), 0);
	if(r == 0 || (r < 0 && WSAGetLastError() != WSAEWOULDBLOCK) || state.network_state.control_input.size() > 4096) {
		closesocket(state.network_state.control_client);
		state.network_state.control_client = 0;
		return;
	}
	if(r > 0)
		state.network_state.control_input.append(buffer, size_t(r));
	for(auto end = state.network_state.control_input.find('\n'); end != std::string::npos; end = state.network_state.control_input.find('\n')) {
		auto line = state.network_state.control_input.substr(0, end);
		state.network_state.control_input.erase(0, end + 1);
		if(!line.empty() && line.back() == '\r')
			line.pop_back();
		auto const answer = run_control_command(state, line) + "\n";
		send(state.network_state.control_client, answer.data(), int(answer.size()), 0);
	}
#endif
}

void send_and_receive_commands(sys::state& state) {
	/* An issue that arose in multiplayer is that the UI was loading the savefile
	   directly, while the game state loop was running, this was fine with the
	   assumption that commands weren't executed while the save was being loaded
	   HOWEVER in multiplayer this is often the case, so we have to block all
	   commands until the savefile is finished loading
	   This way, we're able to effectively and safely queue commands until we
	   can receive them AFTER loading the savefile. */
	if(state.network_state.save_slock.load(std::memory_order::acquire) == true)
		return;

	if(state.network_state.finished)
		return;

	bool command_executed = false;
	if(state.network_mode == sys::network_mode_type::host) {
		poll_control(state);
		accept_new_clients(state); // accept new connections
		receive_from_clients(state); // receive new commands
		// send the commands of the server to all the clients
		auto* c = state.network_state.outgoing_commands.front();
		while(c) {
			if(!command::is_console_command(c->type)) {
				// Generate checksum on the spot
				if(c->type == command::command_type::advance_tick) {
					if(state.current_date.to_ymd(state.start_date).day == 1 || state.cheat_data.daily_oos_check || state.network_state.daily_check) {
						c->data.advance_tick.checksum = state.get_save_checksum();
					}
				}
				broadcast_to_clients(state, *c);
				command::execute_command(state, *c);
				command_executed = true;
#ifndef NDEBUG
				state.console_log("host:receive:cmd: " + std::to_string(uint32_t(c->type)));
#endif
			}
			state.network_state.outgoing_commands.pop();
			c = state.network_state.outgoing_commands.front();
		}

		if(state.network_state.as_dedicated)
			update_dedicated(state);

		for(auto& client : state.network_state.clients) {
			if(!client.is_active())
				continue;
			if(client.handshake) {
				if(client.early_send_buffer.size() > 0) {
					size_t old_size = client.early_send_buffer.size();
					int r = socket_send(client.socket_fd, client.early_send_buffer);
					if(r != 0) { // error
#if !defined(NDEBUG) && defined(_WIN32)
						state.console_log("host:disconnect: in-send-EARLY err=" + std::to_string(int32_t(r)) + "::" + get_last_error_msg());
#endif
						disconnect_client(state, client, false);
						continue;
					}
					client.total_sent_bytes += old_size - client.early_send_buffer.size();
#ifndef NDEBUG
					if(old_size != client.early_send_buffer.size())
						state.console_log("host:send:stats: [EARLY] " + std::to_string(uint32_t(client.total_sent_bytes)) + " bytes");
#endif
				}
			} else {
				if(client.send_buffer.size() > 0) {
					size_t old_size = client.send_buffer.size();
					int r = socket_send(client.socket_fd, client.send_buffer);
					if(r != 0) { // error
#if !defined(NDEBUG) && defined(_WIN32)
						state.console_log("host:disconnect: in-send-INGAME err=" + std::to_string(int32_t(r)) + "::" + get_last_error_msg());
#endif
						disconnect_client(state, client, false);
						continue;
					}
					client.total_sent_bytes += old_size - client.send_buffer.size();
#ifndef NDEBUG
					if(old_size != client.send_buffer.size())
						state.console_log("host:send:stats: [SEND] " + std::to_string(uint32_t(client.total_sent_bytes)) + " bytes");
#endif
				}
			}
		}
	} else if(state.network_mode == sys::network_mode_type::client) {
		poll_control(state);
		if(state.network_state.handshake) {
			int r = socket_recv(state.network_state.socket_fd, &state.network_state.s_hshake, sizeof(state.network_state.s_hshake), &state.network_state.recv_count, [&]() {
#ifndef NDEBUG
				state.console_log("client:recv:handshake: OK");
#endif
				if(!state.scenario_checksum.is_equal(state.network_state.s_hshake.scenario_checksum)) {
					bool found_match = false;
					// Find a scenario with a matching checksum
					auto dir = simple_fs::get_or_create_scenario_directory();
					for(const auto& uf : simple_fs::list_files(dir, NATIVE(".bin"))) {
						auto f = simple_fs::open_file(uf);
						if(f) {
							auto contents = simple_fs::view_contents(*f);
							sys::scenario_header scen_header;
							if(contents.file_size > sizeof(sys::scenario_header)) {
								sys::read_scenario_header(reinterpret_cast<const uint8_t*>(contents.data), scen_header);
								if(!scen_header.checksum.is_equal(state.network_state.s_hshake.scenario_checksum))
									continue; // Same checksum
								if(scen_header.version != sys::scenario_file_version)
									continue; // Same version of scenario
								if(sys::try_read_scenario_and_save_file(state, simple_fs::get_file_name(uf))) {
									state.fill_unsaved_data();
									found_match = true;
									break;
								}
							}
						}
					}
					if(!found_match) {
						std::string msg = "Could not find a scenario with a matching checksum!"
							"This is most likely a false positive, so just ask the host for their"
							"scenario file and it should work. Or you haven't clicked on 'Make scenario'!";
						msg += "\n";
						msg += "Host should give you the scenario from:\n"
							"'My Documents\\Project Mercator\\scenarios\\<Most recent scenario>'";
						msg += "And you place it on:\n"
							"'My Documents\\Project Mercator\\scenarios\\'\n";

						window::emit_error_message(msg.c_str(), true);
					}
				}
				state.session_host_checksum = state.network_state.s_hshake.save_checksum;
				state.game_seed = state.network_state.s_hshake.seed;
				state.local_player_nation = state.network_state.s_hshake.assigned_nation;
				state.world.nation_set_is_player_controlled(state.local_player_nation, true);
				state.network_state.remote_is_dedicated = state.network_state.s_hshake.is_dedicated != 0;
				state.network_state.handshake = false;

				//update map
				state.map_state.set_selected_province(dcon::province_id{});
				state.map_state.unhandled_province_selection = true;
			});
			if(r != 0) { // error
				report_client_error(state, "Network client handshake receive error: " + get_last_error_msg());
				network::finish(state, false);
				return;
			}
		} else if(state.network_state.save_stream) {
			int r = socket_recv(state.network_state.socket_fd, state.network_state.save_data.data(), state.network_state.save_data.size(), &state.network_state.recv_count, [&]() {
#ifndef NDEBUG
				state.console_log("client:recv:save: len=" + std::to_string(uint32_t(state.network_state.save_data.size())));
#endif
				std::vector<dcon::nation_id> players;
				for(const auto n : state.world.in_nation)
					if(state.world.nation_get_is_player_controlled(n))
						players.push_back(n);
				dcon::nation_id old_local_player_nation = state.local_player_nation;
				state.preload();
				auto const* const second_part = with_network_decompressed_section(state.network_state.save_data.data(), [&state](uint8_t const* ptr_in, uint32_t length) {
					read_save_section(ptr_in, ptr_in + length, state);
				});
				state.local_player_nation = dcon::nation_id{ };
				// who is a player has to be known before the rest is derived from the save, as on the server
				for(const auto n : players)
					state.world.nation_set_is_player_controlled(n, true);
				state.fill_unsaved_data();
				for(const auto n : players)
					state.world.nation_set_is_player_controlled(n, true);
				state.local_player_nation = old_local_player_nation;
				if(second_part < state.network_state.save_data.data() + state.network_state.save_data.size()) {
					with_network_decompressed_section(second_part, [&state](uint8_t const* ptr_in, uint32_t length) {
						apply_snapshot(state, reinterpret_cast<std::byte const*>(ptr_in), length);
					});
				}
				assert(state.world.nation_get_is_player_controlled(state.local_player_nation));
#ifndef NDEBUG
				auto save_checksum = state.get_save_checksum();
				assert(save_checksum.is_equal(state.session_host_checksum));
#endif
				state.railroad_built.store(true, std::memory_order::release);
				state.game_state_updated.store(true, std::memory_order::release);
				state.network_state.save_data.clear();
				state.network_state.save_stream = false; // go back to normal command loop stuff
			});
			if(r != 0) { // error
				report_client_error(state, "Network client save stream receive error: " + get_last_error_msg());
				network::finish(state, false);
				return;
			}
		} else {
			// receive commands from the server and immediately execute them
			int r = 0;
			bool received = true;
			for(int32_t budget = 64; budget > 0 && received && r == 0 && !state.network_state.save_stream && !state.network_state.finished; --budget) {
			received = false;
			r = socket_recv(state.network_state.socket_fd, &state.network_state.recv_buffer, sizeof(state.network_state.recv_buffer), &state.network_state.recv_count, [&]() {
				received = true;
				command::execute_command(state, state.network_state.recv_buffer);
				command_executed = true;
				if(state.network_state.recv_buffer.type == command::command_type::advance_tick && state.network_state.remote_is_dedicated) {
					command::payload ack;
					memset(&ack, 0, sizeof(ack));
					ack.type = command::command_type::notify_tick_ack;
					ack.source = state.local_player_nation;
					ack.data.advance_tick.speed = int32_t(state.current_date.value);
					socket_add_to_send_queue(state.network_state.send_buffer, &ack, sizeof(ack));
				}
				// start save stream!
				if(state.network_state.recv_buffer.type == command::command_type::notify_save_loaded) {
					uint32_t save_size = state.network_state.recv_buffer.data.notify_save_loaded.length;
					state.network_state.save_stream = true;
					assert(save_size > 0);
					if(save_size >= 256 * 1000 * 1000) { // 256 MB
						report_client_error(state, "Network client save stream too big: " + get_last_error_msg());
						network::finish(state, false);
						return;
					}
					state.network_state.save_data.resize(static_cast<size_t>(save_size));
				}
#ifndef NDEBUG
				state.console_log("client:recv:cmd: " + std::to_string(uint32_t(state.network_state.recv_buffer.type)));
#endif
			});
			}
			if(r != 0) { // error
				report_client_error(state, "Network client command receive error: " + get_last_error_msg());
				network::finish(state, false);
				return;
			}
			// send the outgoing commands to the server and flush the entire queue
			auto* c = state.network_state.outgoing_commands.front();
			while(c) {
#ifndef NDEBUG
				state.console_log("client:send:cmd: " + std::to_string(uint32_t(c->type)));
#endif
				if(c->type == command::command_type::save_game) {
					command::execute_command(state, *c);
					command_executed = true;
				} else {
					socket_add_to_send_queue(state.network_state.send_buffer, c, sizeof(*c));
				}
				state.network_state.outgoing_commands.pop();
				c = state.network_state.outgoing_commands.front();
			}
		}
		/* Do not send commands while we're on save stream mode! */
		if(!state.network_state.save_stream) {
			if(socket_send(state.network_state.socket_fd, state.network_state.send_buffer) != 0) { // error
				report_client_error(state, "Network client command send error: " + get_last_error_msg());
				network::finish(state, false);
				return;
			}
		}
		assert(state.network_state.early_send_buffer.empty()); //do not use the early send buffer
	}

	if(command_executed) {
		if(state.network_state.out_of_sync && !state.network_state.reported_oos) {
			command::notify_player_oos(state, state.local_player_nation);
			state.network_state.reported_oos = true;
		}
		state.game_state_updated.store(true, std::memory_order::release);
	}
}

void finish(sys::state& state, bool notify_host) {
	if(state.network_mode == sys::network_mode_type::single_player)
		return; // Do nothing in singleplayer

	state.network_state.finished = true;
	if(notify_host && state.network_mode == sys::network_mode_type::client) {
		if(!state.network_state.save_stream) {
			// send the outgoing commands to the server and flush the entire queue
			{
				auto* c = state.network_state.outgoing_commands.front();
				while(c) {
					if(c->type == command::command_type::save_game) {
						command::execute_command(state, *c);
					} else {
						socket_add_to_send_queue(state.network_state.send_buffer, c, sizeof(*c));
					}
					state.network_state.outgoing_commands.pop();
					c = state.network_state.outgoing_commands.front();
				}
			}
			command::payload c;
			memset(&c, 0, sizeof(c));
			c.type = command::command_type::notify_player_leaves;
			c.source = state.local_player_nation;
			c.data.notify_leave.make_ai = true;
			socket_add_to_send_queue(state.network_state.send_buffer, &c, sizeof(c));
			while(state.network_state.send_buffer.size() > 0) {
				if(socket_send(state.network_state.socket_fd, state.network_state.send_buffer) != 0) { // error
					//report_client_error(state, "Network client command send error: " + get_last_error_msg());
					break;
				}
			}
		}
	}
	
	socket_shutdown(state.network_state.socket_fd);
#ifdef _WIN64
	WSACleanup();
#endif
}

void ban_player(sys::state& state, client_data& client) {
	if(!client.is_active())
		return;
	socket_shutdown(client.socket_fd);
	client.socket_fd = 0;
	if(state.network_state.as_v6) {
		auto sa = (struct sockaddr_in6*)&client.address;
		state.network_state.v6_banlist.push_back(sa->sin6_addr);
	} else {
		auto sa = (struct sockaddr_in*)&client.address;
		state.network_state.v4_banlist.push_back(sa->sin_addr);
	}
}

void kick_player(sys::state& state, client_data& client) {
	if(!client.is_active())
		return;
	socket_shutdown(client.socket_fd);
	client.socket_fd = 0;
}

void switch_player(sys::state& state, dcon::nation_id new_n, dcon::nation_id old_n) {
	state.network_state.map_of_player_names.insert_or_assign(new_n.index(), state.network_state.map_of_player_names[old_n.index()]);
	if(state.network_mode == sys::network_mode_type::host) {
		for(auto& client : state.network_state.clients) {
			if(!client.is_active())
				continue;
			if(client.playing_as == old_n) {
				client.playing_as = new_n;
			}
		}
	}
}

}
