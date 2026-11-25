# Known issues

Six legacy tests crash with matching exit codes in the engine and the preserved Victoria II backup: batch-individual comparision, sim_none, sim_day, sim_week, sim_month and sim_year. This establishes a baseline reproduction, not their root cause. The optional AliceIncremental MSVC target fails on missing standalone declarations including embassy/influence commands and UI types. The normal unity game target is separate. A standalone interactive synthetic module, renderer benchmarks and multiplayer runtime verification remain outstanding.
