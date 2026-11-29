using System.Text.Json;
using System.Text.Json.Nodes;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class ProfileCompiler
{
    private readonly VariableResolver _variables = new();

    public string Compile(ProfilePackage profile, string profileDirectory, string workDirectory, VariableContext context)
    {
        var resource = Path.Combine(workDirectory, ".maa-resource");
        var pipelineDir = Path.Combine(resource, "pipeline");
        var imageDir = Path.Combine(resource, "image");
        Directory.CreateDirectory(pipelineDir);
        Directory.CreateDirectory(imageDir);

        foreach (var asset in profile.Assets.Where(x => x.Kind.Equals("template", StringComparison.OrdinalIgnoreCase)))
        {
            var src = Path.Combine(profileDirectory, asset.Path.Replace('/', Path.DirectorySeparatorChar));
            if (!File.Exists(src)) continue;
            var dest = Path.Combine(imageDir, Path.GetFileName(src));
            File.Copy(src, dest, overwrite: true);
        }

        var pipelineObject = new JsonObject();
        foreach (var (key, node) in profile.Pipeline)
        {
            var json = node.ToJsonString();
            json = _variables.Resolve(json, context);
            pipelineObject[key] = JsonNode.Parse(json);
        }
        File.WriteAllText(Path.Combine(pipelineDir, "tasks.json"),
            pipelineObject.ToJsonString(new JsonSerializerOptions { WriteIndented = true }));
        return resource;
    }
}

