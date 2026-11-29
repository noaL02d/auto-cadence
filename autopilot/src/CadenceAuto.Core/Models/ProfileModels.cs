using System.Text.Json.Serialization;

namespace CadenceAuto.Core.Models;

public sealed class ProfilePackage
{
    public string SchemaVersion { get; set; } = "1.0";
    public string Uid { get; set; } = "";
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string Version { get; set; } = "1.0.0";
    public string Description { get; set; } = "";
    public List<string> AppliesTo { get; set; } = new();
    public ProfileDefaults Defaults { get; set; } = new();
    public List<WindowProfile> Windows { get; set; } = new();
    public List<ProfileStep> Steps { get; set; } = new();
    public Dictionary<string, string> Locations { get; set; } = new(StringComparer.Ordinal);
    public WorkflowValidationSettings Validation { get; set; } = new();
    public Dictionary<string, System.Text.Json.Nodes.JsonObject> Pipeline { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    // Kept for reading and explicitly migrating workflows written before plugin bindings.
    // New workflows use a plugin step and bind INPUT/OUTPUT port variables.
    public RouterPlan? RouterPlan { get; set; }
    public ErrorPolicy ErrorPolicy { get; set; } = new();
    public List<ProfileAsset> Assets { get; set; } = new();
    [JsonExtensionData]
    public Dictionary<string, System.Text.Json.JsonElement> ExtensionData { get; set; } = new();
}

public sealed class WorkflowValidationSettings
{
    public List<string> IgnoreWarnings { get; set; } = new();
}

public sealed class ProfileDefaults
{
    public string Product { get; set; } = "";
    public string OutputDirectory { get; set; } = "runs";
    public int StepTimeoutSeconds { get; set; } = 120;
    public bool ContinueOnError { get; set; }
    public string InputMode { get; set; } = "copy";
    public string InputName { get; set; } = "design.brd";
}

public sealed class WindowProfile
{
    public string Id { get; set; } = "main";
    public string Process { get; set; } = "";
    public string TitleRegex { get; set; } = "";
    public string ClassName { get; set; } = "";
    public string ProductChoice { get; set; } = "";
    public string InputMode { get; set; } = "background";
    public int BaseWidth { get; set; } = 1280;
    public int BaseHeight { get; set; } = 720;
}

public sealed class ProfileStep
{
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string Kind { get; set; } = "maa"; // maa | cli | native | check | plugin | router
    public string Plugin { get; set; } = "";
    public string Config { get; set; } = "";
    public string ConfigUid { get; set; } = "";
    public Dictionary<string, string> Bindings { get; set; } = new(StringComparer.Ordinal);
    public string RouterId { get; set; } = "";
    public string Entry { get; set; } = "";
    public string Tool { get; set; } = "";
    public List<string> Args { get; set; } = new();
    public List<string> Expect { get; set; } = new();
    public int TimeoutSeconds { get; set; }
    public int MaxRetries { get; set; }
    public bool Enabled { get; set; } = true;
    public bool ContinueOnError { get; set; }
    public Dictionary<string, string> NativeArgs { get; set; } = new(StringComparer.OrdinalIgnoreCase);
}

public sealed class ProfileAsset
{
    public string Id { get; set; } = "";
    public string Path { get; set; } = "";
    public string Kind { get; set; } = "template"; // template | ocr | snapshot
    public string Notes { get; set; } = "";
}

public sealed class ErrorPolicy
{
    public List<ErrorRule> Rules { get; set; } = new();
}

public sealed class ErrorRule
{
    public string Id { get; set; } = "";
    public int Priority { get; set; } = 100;
    public string Category { get; set; } = "*";
    public string? Code { get; set; }
    public string? MessageRegex { get; set; }
    public string? StepRegex { get; set; }
    public string DefaultAction { get; set; } = "pause-for-user";
    public List<string> AllowedActions { get; set; } = new();
    public int MaxRetries { get; set; }
    public string? RecoveryStep { get; set; }
    public bool RequiresConfirmation { get; set; }
}

