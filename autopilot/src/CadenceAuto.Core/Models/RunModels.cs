namespace CadenceAuto.Core.Models;

public enum RunStatus
{
    Pending,
    Running,
    WaitingForUser,
    Succeeded,
    Warning,
    Failed,
    Cancelled,
    Blocked
}

public enum StepStatus
{
    Pending,
    Running,
    Succeeded,
    Warning,
    Failed,
    Skipped,
    Cancelled
}

public sealed class RunRequest
{
    public string ProfileId { get; set; } = "";
    public List<string> Inputs { get; set; } = new();
    public string? OutputDirectory { get; set; }
    public string? ResultPathMode { get; set; }
    public string? ResultRoot { get; set; }
    public bool? ContinueOnError { get; set; }
    public Dictionary<string, string> ErrorChoices { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public HashSet<string> IgnoredWarnings { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public Dictionary<string, string> LocationOverrides { get; set; } = new(StringComparer.Ordinal);
    public bool DryRun { get; set; }
}

public sealed class RunResult
{
    public string RunId { get; set; } = Guid.NewGuid().ToString("N")[..12];
    public string ProfileUid { get; set; } = "";
    public string ProfileId { get; set; } = "";
    public RunStatus Status { get; set; } = RunStatus.Pending;
    public DateTimeOffset StartedAt { get; set; } = DateTimeOffset.Now;
    public DateTimeOffset? EndedAt { get; set; }
    public string RunDirectory { get; set; } = "";
    public List<FileRunResult> Files { get; set; } = new();
    public List<ErrorEvent> Errors { get; set; } = new();
    public List<string> Artifacts { get; set; } = new();
}

public sealed class FileRunResult
{
    public string InputPath { get; set; } = "";
    public string WorkDirectory { get; set; } = "";
    public RunStatus Status { get; set; } = RunStatus.Pending;
    public string? CurrentStep { get; set; }
    public DateTimeOffset StartedAt { get; set; } = DateTimeOffset.Now;
    public DateTimeOffset? EndedAt { get; set; }
    public List<StepRunResult> Steps { get; set; } = new();
    public List<string> Artifacts { get; set; } = new();
    public Dictionary<string, string> ResolvedLocations { get; set; } = new(StringComparer.Ordinal);
    public Dictionary<string, Dictionary<string, string>> ResolvedBindings { get; set; } =
        new(StringComparer.OrdinalIgnoreCase);
    // Compatibility field for consumers of the original single-router runner.
    public RouterRunResult? RouterResult { get; set; }
    public List<RouterRunResult> RouterResults { get; set; } = new();
}

public sealed class StepRunResult
{
    public string StepId { get; set; } = "";
    public string Name { get; set; } = "";
    public StepStatus Status { get; set; } = StepStatus.Pending;
    public int Attempt { get; set; }
    public int? ExitCode { get; set; }
    public double Seconds { get; set; }
    public string? Message { get; set; }
    public List<string> Artifacts { get; set; } = new();
    public string? RouterId { get; set; }
    public RouterRunResult? RouterResult { get; set; }
}

public sealed class RunEvent
{
    public string EventId { get; set; } = Guid.NewGuid().ToString("N")[..10];
    public string RunId { get; set; } = "";
    public string? File { get; set; }
    public string? Step { get; set; }
    public string Kind { get; set; } = "info";
    public string Message { get; set; } = "";
    public DateTimeOffset Time { get; set; } = DateTimeOffset.Now;
    public ErrorEvent? Error { get; set; }
}

