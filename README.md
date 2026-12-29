# Gooder (VST3)
Build online (no tools needed): put these files in a new GitHub repo, keeping the
.github folder. Open Actions, wait for the build, download the zip for your OS.

Build locally (needs CMake, Git and Visual Studio C++ or Xcode):

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Install Gooder.vst3 to:
- Windows: C:\Program Files\Common Files\VST3
- Mac: /Library/Audio/Plug-Ins/VST3

Then rescan plugins in your DAW.
