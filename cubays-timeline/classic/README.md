# Native adapter development

This target is for compatibility work on a disposable Cubase 16.0.5.174 project. It is excluded from the standard SDK package and has no verified 16.0.10 adapter. Never substitute a new version string for live validation. The experimental provider in the source tree is not part of the installer.

Build from the repository root into a **separate output folder**. The two variants share one mod ID and cannot run together.

~~~powershell
cmake -S cubays-timeline -B build-classic -G Ninja -DBRIDGE_CLASSIC=ON -DCUBAYS_MODS_DIST="$PWD/dist-classic" -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-classic
~~~

The native table is maintained by hand in this folder. Run the upstream reuse scan against it and recheck every entry before adding another host. A missing or untrusted service must fail startup before any worker or skin registration. The factory is optional for inspection. Previews of native edits need a factory.

Keep [2.2](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0) with the original legacy runtime for the previously tested timeline and automatic playback workflow.
