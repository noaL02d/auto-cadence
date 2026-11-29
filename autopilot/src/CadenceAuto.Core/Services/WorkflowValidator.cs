using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class WorkflowValidationResult
{
    public List<ValidationIssue> Issues { get; } = new();
    public Dictionary<string, string> ResolvedLocations { get; } = new(StringComparer.Ordinal);
    public Dictionary<string, Dictionary<string, string>> ResolvedBindings { get; } =
        new(StringComparer.OrdinalIgnoreCase);

    public bool IsValid(HashSet<string>? ignoredWarnings = null)
    {
        ignoredWarnings ??= new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        return Issues.All(x => x.Severity switch
        {
            "error" => false,
            "warning" => ignoredWarnings.Contains(x.Code),
            _ => true
        });
    }

    public IEnumerable<ValidationIssue> Errors =>
        Issues.Where(x => x.Severity == "error");

    public IEnumerable<ValidationIssue> Warnings =>
        Issues.Where(x => x.Severity == "warning");
}

public sealed class WorkflowValidationException : Exception
{
    public WorkflowValidationException(IReadOnlyList<ValidationIssue> issues)
        : base(string.Join(Environment.NewLine, issues.Select(x => x.Message)))
    {
        Issues = issues;
    }

    public IReadOnlyList<ValidationIssue> Issues { get; }
}

public sealed class WorkflowValidator
{
    private readonly WorkflowLocationResolver _locations = new();

    public WorkflowValidationResult Validate(
        ProfilePackage workflow,
        PluginStore plugins,
        RouterStore routers,
        string workflowDirectory,
        string? inputPath,
        string runDirectory,
        string runId,
        IReadOnlyDictionary<string, string>? locationOverrides = null)
    {
        var result = new WorkflowValidationResult();
        var locationResult = _locations.Resolve(
            workflow, workflowDirectory, inputPath, runDirectory, runId, locationOverrides);
        result.Issues.AddRange(locationResult.Issues);
        foreach (var pair in locationResult.Resolved)
            result.ResolvedLocations[pair.Key] = pair.Value;

        foreach (var step in workflow.Steps.Where(x => x.Enabled))
        {
            if (!step.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase)) continue;
            if (string.IsNullOrWhiteSpace(step.Plugin))
            {
                Add(result, "error", "P001", $"Plugin step '{step.Id}' has no plugin id.");
                continue;
            }
            PluginDefinition plugin;
            try
            {
                plugin = plugins.Load(step.Plugin);
            }
            catch (FileNotFoundException)
            {
                Add(result, "error", "P001", $"Plugin not found: {step.Plugin}.");
                continue;
            }

            if (plugin.ConfigKind.Equals("router", StringComparison.OrdinalIgnoreCase))
            {
                var configId = string.IsNullOrWhiteSpace(step.ConfigUid) ? step.Config : step.ConfigUid;
                if (string.IsNullOrWhiteSpace(configId))
                    Add(result, "error", "P002", $"Plugin step '{step.Id}' has no router config.");
                else if (!routers.Exists(configId))
                    Add(result, "error", "P002", $"Router config not found: {configId}.");
            }

            var ports = new Dictionary<string, PluginPortDefinition>(StringComparer.OrdinalIgnoreCase);
            foreach (var pair in plugin.Inputs) ports[pair.Key] = pair.Value;
            foreach (var pair in plugin.Outputs) ports[pair.Key] = pair.Value;

            foreach (var binding in step.Bindings.Keys.Where(x => !ports.ContainsKey(x)))
                Add(result, "error", "P003", $"Plugin '{plugin.Id}' has no port '{binding}'.");

            var resolvedStep = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var (portName, port) in ports)
            {
                if (!step.Bindings.TryGetValue(portName, out var variable))
                {
                    if (port.Required)
                        Add(result, "warning", "P001", $"Plugin '{plugin.Id}' port '{portName}' is not bound.");
                    continue;
                }
                if (string.IsNullOrWhiteSpace(variable))
                {
                    Add(result, "warning", "P001", $"Plugin '{plugin.Id}' port '{portName}' has an empty binding.");
                    continue;
                }
                if (!locationResult.ReservedNames.Contains(variable) &&
                    !workflow.Locations.ContainsKey(variable) &&
                    !(locationOverrides?.ContainsKey(variable) ?? false))
                {
                    Add(result, "warning", "V001", $"Plugin port '{portName}' references undefined variable '{variable}'.");
                    continue;
                }
                if (!locationResult.Resolved.TryGetValue(variable, out var path))
                    continue;

                resolvedStep[portName] = path;
                ValidatePortPath(plugin, portName, port, path, result);
            }
            result.ResolvedBindings[step.Id] = resolvedStep;
        }
        return result;
    }

    private static void ValidatePortPath(
        PluginDefinition plugin,
        string portName,
        PluginPortDefinition port,
        string path,
        WorkflowValidationResult result)
    {
        if (port.Kind.Equals("file", StringComparison.OrdinalIgnoreCase))
        {
            if (Directory.Exists(path))
            {
                Add(result, "warning", "F002",
                    $"Plugin '{plugin.Id}' port '{portName}' expects a file but got directory '{path}'.");
                return;
            }
            var expected = port.Extensions
                .Select(x => x.StartsWith('.') ? x : "." + x)
                .ToHashSet(StringComparer.OrdinalIgnoreCase);
            if (expected.Count > 0 && !expected.Contains(Path.GetExtension(path)))
            {
                Add(result, "warning", "F001",
                    $"Plugin '{plugin.Id}' port '{portName}' expects {string.Join("/", expected)} but got '{path}'.");
            }
        }
        else if (port.Kind.Equals("directory", StringComparison.OrdinalIgnoreCase))
        {
            if (File.Exists(path))
            {
                Add(result, "warning", "F002",
                    $"Plugin '{plugin.Id}' port '{portName}' expects a directory but got file '{path}'.");
            }
            else if (plugin.Inputs.ContainsKey(portName) && !Directory.Exists(path))
            {
                Add(result, "warning", "V002",
                    $"Required input directory does not exist: {path}.");
            }
        }
    }

    private static void Add(
        WorkflowValidationResult result,
        string severity,
        string code,
        string message)
    {
        if (!result.Issues.Any(x =>
                x.Severity == severity &&
                x.Code == code &&
                x.Message == message))
            result.Issues.Add(new ValidationIssue(severity, code, message));
    }
}
