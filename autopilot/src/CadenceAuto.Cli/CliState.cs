using System.Text.Json;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Cli;

public sealed class AppConfig
{
    public string VersionIssueAction { get; set; } = "ask"; // ask | convert | skip
    public string ResultPathMode { get; set; } = "absolute"; // absolute | relative
    public string ResultRoot { get; set; } = "runs";
    public bool ContinueOnError { get; set; } = true;
    public List<string> IgnoredWarnings { get; set; } = new();
}

public sealed class CliState
{
    public List<string> Files { get; set; } = new();
    public string? SelectedWorkflow { get; set; }
    public string? SelectedWorkflowUid { get; set; }
    public AppConfig Config { get; set; } = new();
}

public sealed class StateStore
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true
    };

    public StateStore(string? root = null)
    {
        Root = root
            ?? Environment.GetEnvironmentVariable("CADENCE_AUTO_STATE")
            ?? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CadenceAuto");
        Directory.CreateDirectory(Root);
        WorkflowsRoot = Path.Combine(Root, "workflows");
        RoutersRoot = Path.Combine(Root, "routers");
        PluginsRoot = Path.Combine(Root, "plugins");
        Directory.CreateDirectory(WorkflowsRoot);
        Directory.CreateDirectory(RoutersRoot);
        Directory.CreateDirectory(PluginsRoot);
    }

    public string Root { get; }
    public string WorkflowsRoot { get; }
    public string RoutersRoot { get; }
    public string PluginsRoot { get; }
    public string StatePath => Path.Combine(Root, "state.json");

    public CliState Load()
    {
        if (!File.Exists(StatePath)) return new CliState();
        try
        {
            return JsonSerializer.Deserialize<CliState>(File.ReadAllText(StatePath), JsonOptions) ?? new CliState();
        }
        catch
        {
            return new CliState();
        }
    }

    public void Save(CliState state)
    {
        Directory.CreateDirectory(Root);
        File.WriteAllText(StatePath, JsonSerializer.Serialize(state, JsonOptions));
    }

    public void EnsureBuiltinWorkflows(string builtinProfilesRoot)
    {
        CopyMissingDirectories(builtinProfilesRoot, WorkflowsRoot);
    }

    public void EnsureBuiltinRouters(string builtinRoutersRoot)
    {
        CopyMissingDirectories(builtinRoutersRoot, RoutersRoot);
    }

    public void EnsureBuiltinPlugins(string builtinPluginsRoot)
    {
        CopyMissingDirectories(builtinPluginsRoot, PluginsRoot);
    }

    private static void CopyMissingDirectories(string sourceRoot, string destinationRoot)
    {
        if (!Directory.Exists(sourceRoot)) return;
        foreach (var src in Directory.EnumerateDirectories(sourceRoot))
        {
            var name = Path.GetFileName(src);
            var dst = Path.Combine(destinationRoot, name);
            if (Directory.Exists(dst)) continue;
            CopyDirectory(src, dst);
        }
    }

    private static void CopyDirectory(string source, string destination)
    {
        Directory.CreateDirectory(destination);
        foreach (var file in Directory.EnumerateFiles(source, "*", SearchOption.AllDirectories))
        {
            var rel = Path.GetRelativePath(source, file);
            var target = Path.Combine(destination, rel);
            Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            File.Copy(file, target, overwrite: true);
        }
    }
}
