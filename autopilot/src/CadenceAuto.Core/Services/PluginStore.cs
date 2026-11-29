using System.Text.Json;
using System.Text.Json.Serialization;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class PluginStore
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true,
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull
    };

    public PluginStore(string? pluginsRoot = null)
    {
        Root = pluginsRoot ?? Path.Combine(AppContext.BaseDirectory, "plugins");
        if (!Directory.Exists(Root))
            Root = Path.Combine(Environment.CurrentDirectory, "plugins");
    }

    public string Root { get; }

    public IReadOnlyList<PluginDefinition> List()
    {
        if (!Directory.Exists(Root)) return Array.Empty<PluginDefinition>();
        var result = new List<PluginDefinition>();
        foreach (var file in Directory.EnumerateFiles(Root, "plugin.json", SearchOption.AllDirectories))
        {
            try { result.Add(Load(file)); }
            catch (Exception ex)
            {
                throw new InvalidDataException($"Failed to load plugin '{file}': {ex.Message}", ex);
            }
        }
        return result.OrderBy(x => x.Name, StringComparer.CurrentCulture).ToList();
    }

    public PluginDefinition Load(string pathOrId)
    {
        var path = ResolvePath(pathOrId);
        using var stream = File.OpenRead(path);
        return JsonSerializer.Deserialize<PluginDefinition>(stream, JsonOptions)
               ?? throw new InvalidDataException("Plugin JSON is empty.");
    }

    public string ResolvePath(string pathOrId)
    {
        if (File.Exists(pathOrId)) return Path.GetFullPath(pathOrId);
        var candidate = Path.Combine(Root, SafeId(pathOrId), "plugin.json");
        if (File.Exists(candidate)) return candidate;
        throw new FileNotFoundException($"Plugin not found: {pathOrId}");
    }

    public bool Exists(string id)
    {
        if (string.IsNullOrWhiteSpace(id)) return false;
        try { _ = ResolvePath(id); return true; }
        catch (FileNotFoundException) { return false; }
    }

    public static string SafeId(string id)
    {
        if (string.IsNullOrWhiteSpace(id)) throw new ArgumentException("Plugin id is empty.", nameof(id));
        var safe = new string(id.Select(c => char.IsLetterOrDigit(c) || c is '-' or '_' or '.' ? c : '_').ToArray());
        return safe.Trim('.');
    }
}
