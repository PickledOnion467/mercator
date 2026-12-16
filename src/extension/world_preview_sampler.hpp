#pragma once
// A sampling profiler for development (MERCATOR_SAMPLE_PROFILE=<file>): a thread suspends the thread that runs the
// simulation's days about once a millisecond, records its call stack, and on exit writes the functions where the time
// went, self (the innermost frame) and inclusive (anywhere on the stack), with inlined functions resolved through the
// PDB. It only reads the sampled thread's registers and stack, so it changes nothing the game computes. Mercator's own
// tool, not an EU4 rule.
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <cstdint>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "winmm.lib")

namespace extension {

struct preview_sampler {
	static constexpr size_t max_depth = 96;
	std::atomic<DWORD> target{0}; // the thread to sample; 0: none yet
	std::atomic<bool> quit{false};
	std::thread thread;
	std::string file;
	std::vector<std::vector<DWORD64>> stacks;
	uint64_t missed = 0;

	static preview_sampler& instance() {
		static preview_sampler sampler;
		return sampler;
	}
	static bool on() { return !instance().file.empty(); }
	// The calling thread is the one sampled from now on (the thread that runs the days calls this each day).
	static void sample_this_thread() {
		auto& s = instance();
		if(s.file.empty()) return;
		const DWORD id = GetCurrentThreadId();
		if(s.target.load(std::memory_order_relaxed) != id) s.target.store(id);
	}
	void start(std::string path) {
		file = std::move(path);
		thread = std::thread([this] { run(); });
		std::atexit([] { instance().finish(); });
	}
	// Started by the first day when MERCATOR_SAMPLE_PROFILE names the report file; MERCATOR_SAMPLE_FROM_DAY: sampling
	// begins with that day (days since the start date).
	static void start_from_environment(int day) {
		static const int from = [] {
			if(auto const* path = std::getenv("MERCATOR_SAMPLE_PROFILE"); path && *path) instance().start(path);
			auto const* f = std::getenv("MERCATOR_SAMPLE_FROM_DAY");
			return f ? std::atoi(f) : 0;
		}();
		if(day >= from) sample_this_thread();
	}
	void run() {
		timeBeginPeriod(1);
		HANDLE handle = nullptr;
		DWORD handle_of = 0;
		std::array<DWORD64, max_depth> frames{};
		while(!quit.load()) {
			Sleep(1);
			const DWORD id = target.load();
			if(!id) continue;
			if(id != handle_of) {
				if(handle) CloseHandle(handle);
				handle = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
				handle_of = id;
				if(!handle) continue;
			}
			if(SuspendThread(handle) == DWORD(-1)) { ++missed; continue; }
			// Nothing here may allocate or take a lock the suspended thread could hold.
			CONTEXT context{};
			context.ContextFlags = CONTEXT_FULL;
			size_t depth = 0;
			if(GetThreadContext(handle, &context)) {
				while(depth < max_depth && context.Rip) {
					frames[depth++] = context.Rip;
					DWORD64 image = 0;
					auto* function = RtlLookupFunctionEntry(context.Rip, &image, nullptr);
					if(!function) { // a leaf function: the return address is on top of the stack
						context.Rip = *reinterpret_cast<DWORD64 const*>(context.Rsp);
						context.Rsp += 8;
						continue;
					}
					void* handler_data = nullptr;
					DWORD64 establisher = 0;
					RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, function, &context, &handler_data, &establisher, nullptr);
				}
			}
			ResumeThread(handle);
			if(depth) stacks.emplace_back(frames.begin(), frames.begin() + depth);
			else ++missed;
		}
		if(handle) CloseHandle(handle);
		timeEndPeriod(1);
	}
	// The names of a code address, innermost first: its inlined functions, then the function it was compiled into.
	static std::vector<std::string> names_at(HANDLE process, DWORD64 address) {
		std::vector<std::string> names;
		alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512]{};
		auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen = 511;
		const DWORD inlined = SymAddrIncludeInlineTrace(process, address);
		DWORD context = 0, index = 0;
		if(inlined && SymQueryInlineTrace(process, address, 0, address, address, &context, &index)) {
			for(DWORD i = 0; i < inlined; ++i) {
				DWORD64 displacement = 0;
				if(SymFromInlineContext(process, address, context + i, &displacement, symbol)) names.emplace_back(symbol->Name);
			}
		}
		DWORD64 displacement = 0;
		if(SymFromAddr(process, address, &displacement, symbol)) names.emplace_back(symbol->Name);
		else names.emplace_back("?");
		return names;
	}
	// MERCATOR_CRASH_STACK=1: an access violation or other crash writes the faulting thread's stack, with inlined
	// functions, to stderr before the process ends.
	static LONG WINAPI report_crash(EXCEPTION_POINTERS* info) {
		const HANDLE process = GetCurrentProcess();
		SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME | SYMOPT_LOAD_LINES);
		SymInitialize(process, nullptr, TRUE);
		CONTEXT context = *info->ContextRecord;
		std::fprintf(stderr, "crash: exception 0x%08lx at\n", info->ExceptionRecord->ExceptionCode);
		for(int depth = 0; depth < 48 && context.Rip; ++depth) {
			const DWORD64 address = depth ? context.Rip - 1 : context.Rip;
			IMAGEHLP_LINE64 line{};
			line.SizeOfStruct = sizeof(line);
			DWORD column = 0;
			const bool has_line = SymGetLineFromAddr64(process, address, &column, &line);
			for(auto const& name : names_at(process, address))
				std::fprintf(stderr, "  %s\n", name.c_str());
			if(has_line) std::fprintf(stderr, "    %s:%lu\n", line.FileName, line.LineNumber);
			DWORD64 image = 0;
			auto* function = RtlLookupFunctionEntry(context.Rip, &image, nullptr);
			if(!function) {
				context.Rip = *reinterpret_cast<DWORD64 const*>(context.Rsp);
				context.Rsp += 8;
				continue;
			}
			void* handler_data = nullptr;
			DWORD64 establisher = 0;
			RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, function, &context, &handler_data, &establisher, nullptr);
		}
		std::fflush(stderr);
		return EXCEPTION_CONTINUE_SEARCH;
	}
	static void install_crash_report() {
		static const bool installed = [] {
			if(auto const* on = std::getenv("MERCATOR_CRASH_STACK"); on && *on == '1') SetUnhandledExceptionFilter(report_crash);
			return true;
		}();
		(void)installed;
	}
	void finish() {
		if(file.empty() || !thread.joinable()) return;
		quit = true;
		thread.join();
		const HANDLE process = GetCurrentProcess();
		SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
		SymInitialize(process, nullptr, TRUE);
		std::unordered_map<DWORD64, std::vector<std::string>> resolved;
		std::map<std::string, uint64_t> self, inclusive, focus_callers;
		// MERCATOR_SAMPLE_FOCUS=<text>: for each sample with a frame whose name holds the text, the nearest project function
		// (extension::) outside it, to find who calls a library function such as an allocator or a hash.
		std::string focus;
		if(auto const* f = std::getenv("MERCATOR_SAMPLE_FOCUS"); f) focus = f;
		for(auto const& stack : stacks) {
			std::set<std::string> seen;
			std::vector<std::string const*> names; // innermost first
			for(size_t i = 0; i < stack.size(); ++i) {
				// A return address points after the call: look one byte back for the calling line.
				const DWORD64 address = i ? stack[i] - 1 : stack[i];
				auto it = resolved.find(address);
				if(it == resolved.end()) it = resolved.emplace(address, names_at(process, address)).first;
				if(i == 0 && !it->second.empty()) ++self[it->second.front()];
				for(auto const& name : it->second) {
					if(seen.insert(name).second) ++inclusive[name];
					names.push_back(&name);
				}
			}
			if(!focus.empty()) {
				size_t at = 0;
				while(at < names.size() && names[at]->find(focus) == std::string::npos) ++at;
				while(at < names.size() && (names[at]->find(focus) != std::string::npos || !names[at]->starts_with("extension::"))) ++at;
				if(at < names.size()) ++focus_callers[*names[at]];
			}
		}
		SymCleanup(process);
		std::ofstream out(file);
		const auto total = double(std::max<size_t>(stacks.size(), 1));
		const auto write = [&](char const* title, std::map<std::string, uint64_t> const& counts, size_t limit) {
			std::vector<std::pair<uint64_t, std::string>> sorted;
			for(auto const& [name, n] : counts) sorted.emplace_back(n, name);
			std::ranges::sort(sorted, std::greater{});
			out << "# " << title << '\n';
			for(size_t i = 0; i < std::min(limit, sorted.size()); ++i)
				out << sorted[i].first << '\t' << (100.0 * double(sorted[i].first) / total) << "%\t" << sorted[i].second << '\n';
		};
		out << "# samples " << stacks.size() << " missed " << missed << '\n';
		write("self", self, 150);
		write("inclusive", inclusive, 400);
		if(!focus.empty()) write(("callers of " + focus).c_str(), focus_callers, 60);
	}
};

} // namespace extension
