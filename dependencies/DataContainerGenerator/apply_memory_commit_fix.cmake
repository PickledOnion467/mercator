# Apply Project Alice's Windows virtual-memory fix to the exact pinned
# DataContainer revision after FetchContent checks it out.  This intentionally
# replaces only the allocator's _WIN64 reservation block, so a changed upstream
# layout stops configuration rather than silently producing an unsafe build.
if(NOT DEFINED DCON_HEADER OR DCON_HEADER STREQUAL "")
    message(FATAL_ERROR "DCON_HEADER must name DataContainer's common_types.hpp")
endif()
if(NOT EXISTS "${DCON_HEADER}")
    message(FATAL_ERROR "DataContainer header was not fetched: ${DCON_HEADER}")
endif()

file(READ "${DCON_HEADER}" dcon_source)
string(REPLACE "\r\n" "\n" dcon_source "${dcon_source}")

set(dcon_fixed_marker "Commit every page touched by this allocation before exposing it")
string(FIND "${dcon_source}" "${dcon_fixed_marker}" dcon_already_fixed)
if(NOT dcon_already_fixed EQUAL -1)
    message(STATUS "DataContainer memory-commit patch already present")
    return()
endif()

set(dcon_begin "#ifdef _WIN64\n\t\t\tuint32_t initial_base_address = 0;")
set(dcon_end "#else\n\t\t\tuint32_t initial_base_address = first_free.fetch_add(qword_size);")
string(FIND "${dcon_source}" "${dcon_begin}" dcon_begin_at)
string(FIND "${dcon_source}" "${dcon_end}" dcon_end_at)
if(dcon_begin_at EQUAL -1 OR dcon_end_at EQUAL -1 OR dcon_end_at LESS dcon_begin_at)
    message(FATAL_ERROR "Pinned DataContainer allocator layout changed; refusing to apply the memory-commit patch")
endif()

string(SUBSTRING "${dcon_source}" 0 ${dcon_begin_at} dcon_prefix)
string(SUBSTRING "${dcon_source}" ${dcon_end_at} -1 dcon_suffix)
set(dcon_replacement [=[#ifdef _WIN64
			uint32_t initial_base_address = 0;
			do {
				initial_base_address = first_free.load(std::memory_order_acquire);
			} while (!first_free.compare_exchange_weak(initial_base_address, initial_base_address + qword_size, std::memory_order_acq_rel));

			// `allocation` is reserved as PAGE_NOACCESS. Commit every page touched
			// by this allocation before exposing it; otherwise the first allocation
			// wholly inside a fresh page may remain inaccessible.
			auto const first_page = uint64_t(initial_base_address) / qword_page_size;
			auto const last_page = (uint64_t(initial_base_address) + uint64_t(qword_size) - 1) / qword_page_size;
			auto const committed_qwords = (last_page - first_page + 1) * qword_page_size;
			if(VirtualAlloc(allocation + first_page * qword_page_size, committed_qwords * sizeof(uint64_t), MEM_COMMIT, PAGE_READWRITE) == nullptr) {
				std::abort();
			}
]=])
file(WRITE "${DCON_HEADER}" "${dcon_prefix}${dcon_replacement}${dcon_suffix}")
message(STATUS "Applied pinned DataContainer Windows memory-commit patch")
