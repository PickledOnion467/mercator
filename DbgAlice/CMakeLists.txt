add_executable(dbg_alice WIN32 "${PROJECT_SOURCE_DIR}/DbgAlice/dbg_alice_main.cpp")

target_link_libraries(dbg_alice PRIVATE AliceCommon)
target_link_libraries(dbg_alice PRIVATE dbghelp)
# No shared PCH: Alice is compiled with Rust defines that this program does not have (C4651).
