rem Configure
cmake -S . -B build || exit /b 1

rem Build the binaries
cmake --build build --config Release --parallel 8
