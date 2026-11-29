using System.Text.Json;
using System.Text.Json.Serialization;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

/// <summary>
/// Stores reusable Router definitions independently from workflows.
/// </summary>
public sealed class RouterStore
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true,
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull
    };

    public RouterStore(string? routersRoot = null)
    {
        Root = routersRoot ?? Path.Combine(AppContext.BaseDirectory, "routers");
        if (!Directory.Exists(Root))
            Root = Path.Combine(Environment.CurrentDirectory, "routers");
    }

    public string Root { get; }

    public IReadOnlyList<RouterDefinition> List()
    {
        if (!Directory.Exists(Root)) return Array.Empty<RouterDefinition>();
        var result = new List<RouterDefinition>();
        foreach (var file in Directory.EnumerateFiles(Root, "router.json", SearchOption.AllDirectories))
        {
            try { result.Add(Load(file)); }
            catch (Exception ex)
            {
                throw new InvalidDataException($"Failed to load router '{file}': {ex.Message}", ex);
            }
        }
        return result.OrderBy(x => x.Name, StringComparer.CurrentCulture).ToList();
    }

    public RouterDefinition Load(string pathOrId)
    {
        var path = ResolvePath(pathOrId);
        RouterDefinition router;
        using (var stream = File.OpenRead(path))
        {
            router = JsonSerializer.Deserialize<RouterDefinition>(stream, JsonOptions)
                     ?? throw new InvalidDataException("Router JSON is empty.");
        }
        if (string.IsNullOrWhiteSpace(router.Uid))
        {
            router.Uid = Guid.NewGuid().ToString("N");
            Write(path, router);
        }
        return router;
    }

    public void Save(RouterDefinition router, string? directory = null)
    {
        if (string.IsNullOrWhiteSpace(router.Uid))
            router.Uid = Guid.NewGuid().ToString("N");
        var existing = directory ?? FindDirectory(router.Uid, router.Id);
        var targetDir = existing ?? Path.Combine(Root, SafeId(router.Id));
        Directory.CreateDirectory(targetDir);
        Write(Path.Combine(targetDir, "router.json"), router);
    }

    public void Delete(string id)
    {
        var path = ResolvePath(id);
        var dir = Path.GetDirectoryName(path)!;
        if (Directory.Exists(dir)) Directory.Delete(dir, recursive: true);
    }

    public RouterDefinition Rename(string idOrUid, string newId, string? newName = null)
    {
        var router = Load(idOrUid);
        var sourcePath = ResolvePath(router.Uid);
        var sourceDir = Path.GetDirectoryName(sourcePath)!;
        var targetDir = Path.Combine(Root, SafeId(newId));
        if (!string.Equals(
                Path.GetFullPath(sourceDir),
                Path.GetFullPath(targetDir),
                StringComparison.OrdinalIgnoreCase))
        {
            if (Directory.Exists(targetDir))
                throw new InvalidOperationException($"Router id already exists: {newId}");
            Directory.Move(sourceDir, targetDir);
        }
        router.Id = newId;
        router.Name = newName ?? router.Name;
        Save(router, targetDir);
        return router;
    }

    public string ResolvePath(string pathOrId)
    {
        if (File.Exists(pathOrId)) return Path.GetFullPath(pathOrId);
        var candidate = Path.Combine(Root, SafeId(pathOrId), "router.json");
        if (File.Exists(candidate)) return candidate;
        if (Directory.Exists(Root))
        {
            foreach (var file in Directory.EnumerateFiles(Root, "router.json", SearchOption.AllDirectories))
            {
                var identity = ReadIdentity(file);
                if (string.Equals(identity.Uid, pathOrId, StringComparison.Ordinal) ||
                    string.Equals(identity.Id, pathOrId, StringComparison.OrdinalIgnoreCase))
                    return file;
            }
        }
        throw new FileNotFoundException($"Router not found: {pathOrId}");
    }

    private string? FindDirectory(string uid, string id)
    {
        if (!Directory.Exists(Root)) return null;
        foreach (var file in Directory.EnumerateFiles(Root, "router.json", SearchOption.AllDirectories))
        {
            var identity = ReadIdentity(file);
            if (string.Equals(identity.Uid, uid, StringComparison.Ordinal) ||
                string.Equals(identity.Id, id, StringComparison.OrdinalIgnoreCase))
                return Path.GetDirectoryName(file);
        }
        return null;
    }

    private static (string Uid, string Id) ReadIdentity(string path)
    {
        using var doc = JsonDocument.Parse(File.ReadAllText(path));
        var root = doc.RootElement;
        return (
            root.TryGetProperty("uid", out var uid) ? uid.GetString() ?? "" : "",
            root.TryGetProperty("id", out var id) ? id.GetString() ?? "" : "");
    }

    private static void Write(string path, RouterDefinition router)
    {
        using var stream = File.Create(path);
        JsonSerializer.Serialize(stream, router, JsonOptions);
    }

    public bool Exists(string id)
    {
        try { _ = ResolvePath(id); return true; }
        catch (FileNotFoundException) { return false; }
    }

    public static string SafeId(string id)
    {
        if (string.IsNullOrWhiteSpace(id)) throw new ArgumentException("Router id is empty.", nameof(id));
        var safe = new string(id.Select(c => char.IsLetterOrDigit(c) || c is '-' or '_' or '.' ? c : '_').ToArray());
        return safe.Trim('.');
    }
}
