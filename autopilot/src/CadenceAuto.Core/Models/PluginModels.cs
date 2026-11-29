using System.Text.Json.Serialization;

namespace CadenceAuto.Core.Models;

public sealed class PluginDefinition
{
    public string SchemaVersion { get; set; } = "1.0";
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string Version { get; set; } = "1.0.0";
    public string Description { get; set; } = "";
    public string Runner { get; set; } = "";
    public string ConfigKind { get; set; } = "";
    public Dictionary<string, PluginPortDefinition> Inputs { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public Dictionary<string, PluginPortDefinition> Outputs { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    [JsonExtensionData]
    public Dictionary<string, System.Text.Json.JsonElement> ExtensionData { get; set; } = new();
}

public sealed class PluginPortDefinition
{
    public string Kind { get; set; } = "file"; // file | directory
    public string Format { get; set; } = "";
    public List<string> Extensions { get; set; } = new();
    public bool Required { get; set; } = true;
}
