using System;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Reflection;
using System.Security;
using System.Security.Principal;
using System.Text;
using System.Threading;
using LibreHardwareMonitor.Hardware;

internal static class SensorBridge
{
    private const uint Magic = 0x534D4F4E;
    private const uint Version = 1;
    private const string MapName = @"Local\SystemMonitorWidgetSensor";
    private const string StopEventName = @"Local\SystemMonitorWidgetSensorStop";
    private const string TaskName = "SystemMonitorWidgetSensor";

    private static int Main(string[] args)
    {
        string mode = args.Length > 0 ? args[0].ToLowerInvariant() : "--run";
        if (mode == "--install-task") return InstallTask();
        if (mode == "--uninstall-task") return UninstallTask();
        if (mode == "--temp")
        {
            UninstallTask(); // remove an older permanent task when switching to temporary
            return RunSensor();
        }
        if (mode == "--run") return RunSensor();
        return 2;
    }

    private static int RunSensor()
    {
        EventWaitHandle stop = null;
        try
        {
            stop = new EventWaitHandle(false, EventResetMode.ManualReset, StopEventName);
            stop.Reset();
        }
        catch { }

        Computer computer = null;
        try
        {
            computer = OpenComputer();

            using (MemoryMappedFile map = MemoryMappedFile.CreateOrOpen(MapName, 64, MemoryMappedFileAccess.ReadWrite))
            using (MemoryMappedViewAccessor accessor = map.CreateViewAccessor(0, 64))
            {
                int missingWidgetTicks = 0;
                DateTime lastWidgetCheck = DateTime.MinValue;
                double lastGoodTemperature = -1.0;
                DateTime lastGoodTemperatureAt = DateTime.MinValue;
                while (true)
                {
                    if (stop != null && stop.WaitOne(0)) break;
                    if ((DateTime.UtcNow - lastWidgetCheck).TotalMilliseconds >= 1000)
                    {
                        lastWidgetCheck = DateTime.UtcNow;
                        bool widgetAlive = Process.GetProcessesByName("SystemMonitorWidget").Length > 0;
                        if (!widgetAlive)
                        {
                            missingWidgetTicks++;
                            if (missingWidgetTicks >= 2) break;
                        }
                        else
                        {
                            missingWidgetTicks = 0;
                        }
                    }

                    double temperature = -1.0;
                    int status = 1;
                    try
                    {
                        status = ReadCpuPackageTemperature(computer, out temperature);
                    }
                    catch (Exception readError)
                    {
                        WriteError("read failed, reopening CPU sensor: " + readError.Message);
                        try { computer.Close(); } catch { }
                        try { computer = OpenComputer(); } catch { }
                        status = 1;
                        temperature = -1.0;
                    }
                    if (status == 0 && !double.IsNaN(temperature) && !double.IsInfinity(temperature) && temperature >= 0.0 && temperature <= 150.0)
                    {
                        lastGoodTemperature = temperature;
                        lastGoodTemperatureAt = DateTime.UtcNow;
                    }
                    else if (lastGoodTemperature >= 0.0 && (DateTime.UtcNow - lastGoodTemperatureAt).TotalSeconds <= 15.0)
                    {
                        // A single missed or slow sensor refresh must not flicker the widget to "--".
                        status = 0;
                        temperature = lastGoodTemperature;
                    }
                    if (status != 0 && lastGoodTemperature >= 0.0 &&
                        (DateTime.UtcNow - lastGoodTemperatureAt).TotalSeconds > 30.0)
                    {
                        WriteError("temperature unavailable for over 30s; exiting so the task can restart the helper");
                        return 1;
                    }
                    WriteSample(accessor, status, temperature);

                    for (int i = 0; i < 10; ++i)
                    {
                        if (stop != null && stop.WaitOne(100)) return 0;
                    }
                }
            }
            return 0;
        }
        catch (Exception exception)
        {
            WriteError(exception.ToString());
            return 1;
        }
        finally
        {
            if (computer != null) try { computer.Close(); } catch { }
            if (stop != null) stop.Dispose();
        }
    }

    private static Computer OpenComputer()
    {
        Computer computer = new Computer();
        computer.IsCpuEnabled = true;
        computer.IsMotherboardEnabled = false;
        computer.IsControllerEnabled = false;
        computer.IsGpuEnabled = false;
        computer.IsMemoryEnabled = false;
        computer.IsNetworkEnabled = false;
        computer.IsStorageEnabled = false;
        computer.IsBatteryEnabled = false;
        computer.IsPsuEnabled = false;
        computer.Open();
        return computer;
    }

    private static int ReadCpuPackageTemperature(Computer computer, out double temperature)
    {
        temperature = -1.0;
        ISensor package = null;
        ISensor maximumCore = null;
        foreach (IHardware hardware in computer.Hardware)
        {
            if (hardware.HardwareType != HardwareType.Cpu) continue;
            hardware.Update();
            foreach (ISensor sensor in hardware.Sensors)
            {
                if (sensor.SensorType != SensorType.Temperature || !sensor.Value.HasValue) continue;
                string name = sensor.Name ?? "";
                if (name.IndexOf("Distance", StringComparison.OrdinalIgnoreCase) >= 0 ||
                    name.IndexOf("TjMax", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    continue;
                }
                double value = sensor.Value.Value;
                if (double.IsNaN(value) || double.IsInfinity(value) || value < 0.0 || value > 150.0) continue;
                if (name.IndexOf("Package", StringComparison.OrdinalIgnoreCase) >= 0 ||
                    name.IndexOf("Tctl", StringComparison.OrdinalIgnoreCase) >= 0 ||
                    name.IndexOf("Tdie", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    if (package == null) package = sensor;
                    continue;
                }
                if (name.IndexOf("Core", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    if (maximumCore == null || !maximumCore.Value.HasValue || value > maximumCore.Value.Value)
                    {
                        maximumCore = sensor;
                    }
                }
            }
            if (hardware.HardwareType == HardwareType.Cpu) break;
        }
        ISensor chosen = package ?? maximumCore;
        if (chosen == null || !chosen.Value.HasValue) return 1;
        temperature = chosen.Value.Value;
        return 0;
    }

    private static void WriteSample(MemoryMappedViewAccessor accessor, int status, double temperature)
    {
        byte[] buffer = new byte[32];
        long now = (long)(DateTime.UtcNow - new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc)).TotalMilliseconds;
        Buffer.BlockCopy(BitConverter.GetBytes(Version), 0, buffer, 24, 4);
        Buffer.BlockCopy(BitConverter.GetBytes(status), 0, buffer, 4, 4);
        Buffer.BlockCopy(BitConverter.GetBytes(now), 0, buffer, 8, 8);
        Buffer.BlockCopy(BitConverter.GetBytes(temperature), 0, buffer, 16, 8);
        Buffer.BlockCopy(BitConverter.GetBytes(Magic), 0, buffer, 0, 4);
        accessor.WriteArray(0, buffer, 0, buffer.Length);
    }

    private static int RunSchtasks(string arguments, out string output)
    {
        string executable = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "schtasks.exe");
        ProcessStartInfo start = new ProcessStartInfo(executable, arguments);
        start.UseShellExecute = false;
        start.CreateNoWindow = true;
        start.RedirectStandardOutput = true;
        start.RedirectStandardError = true;
        using (Process process = Process.Start(start))
        {
            string stdout = process.StandardOutput.ReadToEnd();
            string stderr = process.StandardError.ReadToEnd();
            if (!process.WaitForExit(30000))
            {
                try { process.Kill(); } catch { }
                output = stdout + stderr + "\nschtasks timeout";
                return -1;
            }
            output = stdout + stderr;
            return process.ExitCode;
        }
    }

    private static int InstallTask()
    {
        string self = Assembly.GetExecutingAssembly().Location;
        string user = WindowsIdentity.GetCurrent().Name;
        string escapedUser = SecurityElement.Escape(user);
        string escapedSelf = SecurityElement.Escape(self);
        string xml =
            "<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n" +
            "<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\n" +
            "  <RegistrationInfo><Description>System Monitor Widget on-demand read-only CPU temperature helper</Description></RegistrationInfo>\n" +
            "  <Triggers />\n" +
            "  <Principals><Principal id=\"Author\"><UserId>" + escapedUser + "</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>\n" +
            "  <Settings>\n" +
            "    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\n" +
            "    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\n" +
            "    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\n" +
            "    <AllowHardTerminate>true</AllowHardTerminate>\n" +
            "    <StartWhenAvailable>true</StartWhenAvailable>\n" +
            "    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>\n" +
            "    <AllowStartOnDemand>true</AllowStartOnDemand>\n" +
            "    <Enabled>true</Enabled>\n" +
            "    <Hidden>false</Hidden>\n" +
            "    <RunOnlyIfIdle>false</RunOnlyIfIdle>\n" +
            "    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>\n" +
            "    <Priority>7</Priority>\n" +
            "  </Settings>\n" +
            "  <Actions Context=\"Author\"><Exec><Command>" + escapedSelf + "</Command><Arguments>--run</Arguments></Exec></Actions>\n" +
            "</Task>\n";
        string xmlPath = Path.Combine(Path.GetTempPath(), "SystemMonitorWidgetSensor-task.xml");
        string output;
        try
        {
            File.WriteAllText(xmlPath, xml, Encoding.Unicode);
            int code = RunSchtasks("/Create /TN \"" + TaskName + "\" /XML \"" + xmlPath + "\" /F", out output);
            if (code != 0)
            {
                WriteError("install-task failed (" + code + "): " + output);
                return 1;
            }
            return 0;
        }
        finally
        {
            try { File.Delete(xmlPath); } catch { }
        }
    }

    private static int UninstallTask()
    {
        string output;
        int code = RunSchtasks("/Delete /TN \"" + TaskName + "\" /F", out output);
        if (code == 0) return 0;
        int query = RunSchtasks("/Query /TN \"" + TaskName + "\"", out output);
        if (query != 0) return 0; // already absent
        WriteError("uninstall-task failed (" + code + "): " + output);
        return 1;
    }

    private static void WriteError(string text)
    {
        try
        {
            string directory = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                            "SystemMonitorWidget");
            Directory.CreateDirectory(directory);
            File.AppendAllText(Path.Combine(directory, "sensor.log"),
                               "[" + DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + "] " + text + "\r\n");
        }
        catch { }
    }
}
