using System.Text.Json;
using System.Text.Json.Serialization;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class ProfileStore
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true,
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull
    };

    public ProfileStore(string? profilesRoot = null)
    {
        ProfilesRoot = profilesRoot ?? Path.Combine(AppContext.BaseDirectory, "profiles");
        if (!Directory.Exists(ProfilesRoot))
            ProfilesRoot = Path.Combine(Environment.CurrentDirectory, "profiles");
    }

    public string ProfilesRoot { get; }

    public IReadOnlyList<ProfilePackage> List()
    {
        if (!Directory.Exists(ProfilesRoot)) return Array.Empty<ProfilePackage>();
        var result = new List<ProfilePackage>();
        foreach (var file in Directory.EnumerateFiles(ProfilesRoot, "profile.json", SearchOption.AllDirectories))
        {
            try { result.Add(Load(file)); }
            catch (Exception ex) { throw new InvalidDataException($"Failed to load profile '{file}': {ex.Message}", ex); }
        }
        return result.OrderBy(x => x.Name, StringComparer.CurrentCulture).ToList();
    }

    public ProfilePackage Load(string pathOrId)
    {
        var path = ResolvePath(pathOrId);
        ProfilePackage profile;
        using (var stream = File.OpenRead(path))
        {
            profile = JsonSerializer.Deserialize<ProfilePackage>(stream, JsonOptions)
                      ?? throw new InvalidDataException("Profile JSON is empty.");
        }
        if (string.IsNullOrWhiteSpace(profile.Uid))
        {
            profile.Uid = Guid.NewGuid().ToString("N");
            Write(path, profile);
        }
        return profile;
    }

    public void Save(ProfilePackage profile, string? directory = null)
    {
        if (string.IsNullOrWhiteSpace(profile.Uid))
            profile.Uid = Guid.NewGuid().ToString("N");
        var existing = directory ?? FindDirectory(profile.Uid, profile.Id);
        var targetDir = existing ?? Path.Combine(ProfilesRoot, SafeId(profile.Id));
        Directory.CreateDirectory(targetDir);
        Write(Path.Combine(targetDir, "profile.json"), profile);
    }

    public ProfilePackage Duplicate(string id, string newId, string? newName = null)
    {
        var source = Load(id);
        var clone = JsonSerializer.Deserialize<ProfilePackage>(JsonSerializer.Serialize(source, JsonOptions), JsonOptions)!;
        clone.Uid = Guid.NewGuid().ToString("N");
        clone.Id = newId;
        clone.Name = newName ?? source.Name + " Copy";
        try { Delete(newId); }
        catch (FileNotFoundException) { }
        Save(clone);
        return clone;
    }

    public ProfilePackage Rename(string idOrUid, string newId, string? newName = null)
    {
        var profile = Load(idOrUid);
        var sourcePath = ResolvePath(profile.Uid);
        var sourceDir = Path.GetDirectoryName(sourcePath)!;
        var targetDir = Path.Combine(ProfilesRoot, SafeId(newId));
        if (!string.Equals(
                Path.GetFullPath(sourceDir),
                Path.GetFullPath(targetDir),
                StringComparison.OrdinalIgnoreCase))
        {
            if (Directory.Exists(targetDir))
                throw new InvalidOperationException($"Profile id already exists: {newId}");
            Directory.Move(sourceDir, targetDir);
        }
        profile.Id = newId;
        profile.Name = newName ?? profile.Name;
        Save(profile, targetDir);
        return profile;
    }

    public void Delete(string id)
    {
        var path = ResolvePath(id);
        var dir = Path.GetDirectoryName(path)!;
        if (Directory.Exists(dir)) Directory.Delete(dir, recursive: true);
    }

    public string ResolvePath(string pathOrId)
    {
        if (File.Exists(pathOrId)) return Path.GetFullPath(pathOrId);
        var candidate = Path.Combine(ProfilesRoot, SafeId(pathOrId), "profile.json");
        if (File.Exists(candidate)) return candidate;
        if (Directory.Exists(ProfilesRoot))
        {
            foreach (var file in Directory.EnumerateFiles(ProfilesRoot, "profile.json", SearchOption.AllDirectories))
            {
                var identity = ReadIdentity(file);
                if (string.Equals(identity.Uid, pathOrId, StringComparison.Ordinal) ||
                    string.Equals(identity.Id, pathOrId, StringComparison.OrdinalIgnoreCase))
                    return file;
            }
        }
        throw new FileNotFoundException($"Profile not found: {pathOrId}");
    }

    private string? FindDirectory(string uid, string id)
    {
        if (!Directory.Exists(ProfilesRoot)) return null;
        foreach (var file in Directory.EnumerateFiles(ProfilesRoot, "profile.json", SearchOption.AllDirectories))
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

    private static void Write(string path, ProfilePackage profile)
    {
        using var stream = File.Create(path);
        JsonSerializer.Serialize(stream, profile, JsonOptions);
    }

    public static string SafeId(string id)
    {
        if (string.IsNullOrWhiteSpace(id)) throw new ArgumentException("Profile id is empty.", nameof(id));
        var safe = new string(id.Select(c => char.IsLetterOrDigit(c) || c is '-' or '_' or '.' ? c : '_').ToArray());
        return safe.Trim('.');
    }
}

