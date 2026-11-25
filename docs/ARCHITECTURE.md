# Architecture

Mercator uses Alice's generated structure-of-arrays world, compact IDs, C++ simulation and OpenGL renderer. Keep ingestion, engine state and simulation hooks separate. The recovered game_module boundary lets a callback populate sys::state and register hooks. Its driver advances module time separately from the Victoria II world tick. It is currently exercised in synthetic tests and does not activate an interactive standalone module.
