# Grid Transition & Drop Rack (VST3 / AU / Standalone)

A beat-synced DJ & Electronic Music transition FX rack built with **JUCE 8** and **C++20**.

## Build Instructions

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

Built plugins are automatically copied to your system VST3/AU folders when `COPY_PLUGIN_AFTER_BUILD` is enabled, or found under `build/GridTransitionRack_artefacts/Release/`.
