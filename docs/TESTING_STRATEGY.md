# Testing strategy

Run each Catch case in its own process through the CMake-discovered suite. Compare inherited crash exit codes with the preserved baseline executable. Never rebuild the backup's cached build. Synthetic scenarios cover size, province selection and ownership, calendar and hooks, boundary validation and save/load. Launcher smoke is separate from a successful full game runtime. Keep game files read-only and use disposable runtime directories.

The final Release suite passed 85 of 91 cases, including all seven engine extension and five synthetic module tests. The same six legacy tests crashed in the preserved backup, with some crash codes varying across runs. The isolated scenario generator also passed two assertions and produced a vanilla 1836 scenario from local installation data.
