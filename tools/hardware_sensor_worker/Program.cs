using System.Globalization;
using System.Text.Json;
using LibreHardwareMonitor.Hardware;

namespace AutoMindAI.HardwareSensorWorker;

internal static class Program
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        NumberHandling = System.Text.Json.Serialization.JsonNumberHandling.AllowNamedFloatingPointLiterals
    };

    private static int Main(string[] args)
    {
        var intervalMs = ReadInterval(args);
        using var stop = new CancellationTokenSource();
        Console.CancelKeyPress += (_, eventArgs) =>
        {
            eventArgs.Cancel = true;
            stop.Cancel();
        };

        var computer = new Computer
        {
            IsCpuEnabled = true,
            IsGpuEnabled = true,
            IsMemoryEnabled = true,
            IsMotherboardEnabled = true,
            IsControllerEnabled = true,
            IsNetworkEnabled = false,
            IsStorageEnabled = true,
            IsPowerMonitorEnabled = true
        };

        try
        {
            computer.Open();
            while (!stop.IsCancellationRequested)
            {
                var snapshot = Capture(computer);
                Console.Out.WriteLine(JsonSerializer.Serialize(snapshot, JsonOptions));
                Console.Out.Flush();

                try
                {
                    Task.Delay(intervalMs, stop.Token).GetAwaiter().GetResult();
                }
                catch (OperationCanceledException)
                {
                    break;
                }
            }

            return 0;
        }
        catch (Exception exception)
        {
            Console.Error.WriteLine($"Hardware sensor worker failed: {exception.GetType().Name}: {exception.Message}");
            return 2;
        }
        finally
        {
            try { computer.Close(); }
            catch (Exception exception)
            {
                Console.Error.WriteLine($"Hardware monitor shutdown warning: {exception.Message}");
            }
        }
    }

    private static int ReadInterval(string[] args)
    {
        const int defaultInterval = 1000;
        for (var index = 0; index < args.Length - 1; index++)
        {
            if (!string.Equals(args[index], "--interval-ms", StringComparison.OrdinalIgnoreCase))
                continue;

            if (int.TryParse(args[index + 1], NumberStyles.Integer, CultureInfo.InvariantCulture, out var parsed))
                return Math.Clamp(parsed, 250, 60_000);
        }

        return defaultInterval;
    }

    private static SensorSnapshot Capture(Computer computer)
    {
        var sensors = new List<SensorReading>();
        var errors = new List<string>();

        foreach (var hardware in computer.Hardware)
            VisitHardware(hardware, sensors, errors);

        return new SensorSnapshot(
            SchemaVersion: 1,
            TimestampUtc: DateTimeOffset.UtcNow.ToString(
                "yyyy-MM-dd'T'HH:mm:ss.fff'Z'", CultureInfo.InvariantCulture),
            Status: errors.Count == 0 ? "ok" : "degraded",
            Sensors: sensors,
            Errors: errors);
    }

    private static void VisitHardware(
        IHardware hardware,
        List<SensorReading> sensors,
        List<string> errors)
    {
        try
        {
            hardware.Update();
            foreach (var sensor in hardware.Sensors)
            {
                if (sensor.Value is not float value || !float.IsFinite(value))
                    continue;

                sensors.Add(new SensorReading(
                    HardwareName: hardware.Name,
                    HardwareType: hardware.HardwareType.ToString(),
                    SensorName: sensor.Name,
                    SensorType: sensor.SensorType.ToString(),
                    Identifier: sensor.Identifier.ToString(),
                    Value: value,
                    Unit: UnitFor(sensor.SensorType)));
            }
        }
        catch (Exception exception)
        {
            errors.Add($"{hardware.Name}: {exception.GetType().Name}: {exception.Message}");
        }

        foreach (var child in hardware.SubHardware)
            VisitHardware(child, sensors, errors);
    }

    private static string UnitFor(SensorType type) => type switch
    {
        SensorType.Temperature => "C",
        SensorType.Fan => "rpm",
        SensorType.Voltage => "V",
        SensorType.Power => "W",
        SensorType.Clock => "MHz",
        SensorType.Load or SensorType.Control or SensorType.Level => "%",
        SensorType.Data => "bytes",
        SensorType.Throughput => "bytes_per_second",
        SensorType.Current => "A",
        SensorType.Frequency => "Hz",
        SensorType.Flow => "L/h",
        SensorType.Humidity => "%",
        _ => "unknown"
    };

    private sealed record SensorSnapshot(
        int SchemaVersion,
        string TimestampUtc,
        string Status,
        IReadOnlyList<SensorReading> Sensors,
        IReadOnlyList<string> Errors);

    private sealed record SensorReading(
        string HardwareName,
        string HardwareType,
        string SensorName,
        string SensorType,
        string Identifier,
        float Value,
        string Unit);
}
