namespace CadenceAuto.Core.Models;

public static class ErrorCategories
{
    public const string License = "license";
    public const string ProductDialog = "product-dialog";
    public const string VersionUpgrade = "version-upgrade";
    public const string VersionIssue = "version-issue";
    public const string MissingFile = "missing-file";
    public const string MissingTemplate = "missing-template";
    public const string Timeout = "timeout";
    public const string ProcessCrash = "process-crash";
    public const string DrcWarning = "drc-warning";
    public const string DialogUnknown = "dialog-unknown";
    public const string Internal = "internal";
}

public static class ErrorActions
{
    public const string RetryStep = "retry-step";
    public const string RetryFile = "retry-file";
    public const string SkipStep = "skip-step";
    public const string SkipFile = "skip-file";
    public const string ContinueProfile = "continue-profile";
    public const string RunRecovery = "run-recovery-step";
    public const string PauseForUser = "pause-for-user";
    public const string AbortRun = "abort-run";
    public const string MarkReview = "mark-review";

    public static readonly string[] All =
    [
        RetryStep, RetryFile, SkipStep, SkipFile, ContinueProfile,
        RunRecovery, PauseForUser, AbortRun, MarkReview
    ];
}

public sealed class ErrorEvent
{
    public string EventId { get; set; } = Guid.NewGuid().ToString("N")[..12];
    public string RunId { get; set; } = "";
    public string? File { get; set; }
    public string? Step { get; set; }
    public string Category { get; set; } = ErrorCategories.Internal;
    public string Severity { get; set; } = "error"; // info | warning | error | fatal
    public string Code { get; set; } = "";
    public string Source { get; set; } = "";
    public string Message { get; set; } = "";
    public string? WindowTitle { get; set; }
    public string? UiaText { get; set; }
    public string? OcrText { get; set; }
    public string? Screenshot { get; set; }
    public int RetryCount { get; set; }
    public List<string> AllowedActions { get; set; } = new();
    public string? ChosenAction { get; set; }
    public bool Resolved { get; set; }
    public DateTimeOffset Time { get; set; } = DateTimeOffset.Now;
}

public sealed class ErrorDecision
{
    public string Action { get; set; } = ErrorActions.PauseForUser;
    public bool ApplyToProfile { get; set; }
    public string? RecoveryStep { get; set; }
}

