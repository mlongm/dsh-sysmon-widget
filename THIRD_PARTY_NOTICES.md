# Third-party notices

## LibreHardwareMonitorLib 0.9.3

- Project: <https://github.com/LibreHardwareMonitor/LibreHardwareMonitor>
- License: Mozilla Public License 2.0
- Bundled unmodified binary: `vendor/LibreHardwareMonitor/LibreHardwareMonitorLib.dll`
- License text: `vendor/LibreHardwareMonitor/LICENSE.txt`

The elevated `SensorBridge.exe` uses this library only for CPU temperature reading via its public `Computer` / CPU sensor API. It does not modify the library.

## NVIDIA NVML

`nvml.dll` is loaded from the system-installed NVIDIA driver at runtime. No NVIDIA file is redistributed with this project.
