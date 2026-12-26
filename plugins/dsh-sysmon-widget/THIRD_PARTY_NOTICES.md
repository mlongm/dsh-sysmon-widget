# Third-party notices

## LibreHardwareMonitorLib 0.9.3

- Project: <https://github.com/LibreHardwareMonitor/LibreHardwareMonitor>
- License: Mozilla Public License 2.0
- Bundled unmodified binary: `bin/LibreHardwareMonitorLib.dll`
- License text: <https://www.mozilla.org/MPL/2.0/>

The elevated `SensorBridge.exe` uses this library only for CPU temperature reading via its public `Computer` / CPU sensor API. The library is redistributed unmodified.

## NVIDIA NVML

`nvml.dll` is loaded from the system-installed NVIDIA driver at runtime. No NVIDIA file is redistributed with this plugin.

## .NET Framework runtime

This plugin runs on the Microsoft .NET Framework 4.8 runtime that ships with Windows. No .NET runtime is bundled.
