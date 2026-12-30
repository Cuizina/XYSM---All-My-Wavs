# Reverb CPU tester

Measures how much of one CPU core Sh'Reverb, ValhallaVintageVerb and ValhallaShimmer use on a Mac that has
them installed. All get the same sound, sample rate and block size, with their windows closed. It only loads
the installed Audio Units and prints numbers; it changes no files and sends nothing anywhere. `main.cpp`
explains the method.

Build: `clang++ -std=c++17 -O2 -arch x86_64 -arch arm64 main.cpp -framework AudioToolbox -framework CoreFoundation -o reverb-cpu-test`
