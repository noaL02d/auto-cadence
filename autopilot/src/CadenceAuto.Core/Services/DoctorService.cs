using System.Net.Sockets;
using System.Text.Json;

namespace CadenceAuto.Core.Services;

public sealed class DoctorItem
{
    public string Name { get; set; } = "";
    public string Status { get; set; } = "";
    public string Detail { get; set; } = "";
}

public sealed class DoctorReport
{
    public string GeneratedAt { get; set; } = DateTimeOffset.Now.ToString("O");
    public bool Ok { get; set; }
    public List<DoctorItem> Items { get; set; } = new();
}

public sealed class DoctorService
{
    private readonly ProfileStore _store;
    private readonly RouterStore _routers;
    private readonly PluginStore _plugins;
    private readonly NativeBridge _native;
    private readonly MaaRuntimeService _maa;
    private readonly ProfileValidator _validator;
    private readonly WorkflowValidator _workflowValidator;

    public DoctorService(
        ProfileStore store,
        RouterStore routers,
        PluginStore plugins,
        NativeBridge native,
        MaaRuntimeService maa,
        ProfileValidator validator,
        WorkflowValidator workflowValidator)
    {
        _store = store;
        _routers = routers;
        _plugins = plugins;
        _native = native;
        _maa = maa;
        _validator = validator;
        _workflowValidator = workflowValidator;
    }

    public async Task<DoctorReport> RunAsync(CancellationToken ct = default)
    {
        var report = new DoctorReport();
        var root = Environment.GetEnvironmentVariable("CADENCE_ROOT") ?? @"D:\software\Cadence\SPB_25.1";
        report.Items.Add(new DoctorItem
        {
            Name = "Cadence install",
            Status = Directory.Exists(root) ? "ok" : "error",
            Detail = root
        });
        report.Items.Add(new DoctorItem
        {
            Name = "CadenceAgent",
            Status = _native.IsAvailable ? "ok" : "warning",
            Detail = _native.AgentPath
        });
        var maa = _maa.Probe();
        report.Items.Add(new DoctorItem
        {
            Name = "MaaFramework",
            Status = maa.Available ? "ok" : "error",
            Detail = maa.Available ? $"version {maa.Version}; windows {maa.Windows.Count}" : maa.Error
        });
        var license = await CheckPort("127.0.0.1", 5280, ct);
        report.Items.Add(new DoctorItem
        {
            Name = "Cadence license port",
            Status = license ? "ok" : "blocked",
            Detail = license ? "127.0.0.1:5280 open" : "127.0.0.1:5280 closed; GUI design operations may be blocked"
        });
        var routerIds = _routers.List().Select(x => x.Id).ToHashSet(StringComparer.OrdinalIgnoreCase);
        foreach (var p in _store.List())
        {
            var path = _store.ResolvePath(p.Id);
            var v = _validator.Validate(p, Path.GetDirectoryName(path), routerIds);
            var workflowDir = Path.GetDirectoryName(path)!;
            var wf = _workflowValidator.Validate(
                p,
                _plugins,
                _routers,
                workflowDir,
                null,
                Path.Combine(workflowDir, ".doctor-run"),
                "doctor");
            v.Issues.AddRange(wf.Issues);
            report.Items.Add(new DoctorItem
            {
                Name = "Profile " + p.Id,
                Status = v.IsValid ? "ok" : "error",
                Detail = $"errors={v.Errors}; warnings={v.Warnings}"
            });
        }
        foreach (var router in _routers.List())
        {
            var v = _validator.ValidateRouter(router);
            report.Items.Add(new DoctorItem
            {
                Name = "Router " + router.Id,
                Status = v.IsValid ? "ok" : "error",
                Detail = $"stages={router.Stages.Count}; errors={v.Errors}; warnings={v.Warnings}"
            });
        }
        report.Ok = report.Items.All(x => x.Status is not "error");
        var outDir = Path.Combine(Environment.CurrentDirectory, "evidence");
        Directory.CreateDirectory(outDir);
        await File.WriteAllTextAsync(Path.Combine(outDir, "doctor.json"),
            JsonSerializer.Serialize(report, new JsonSerializerOptions { WriteIndented = true }), ct);
        return report;
    }

    private static async Task<bool> CheckPort(string host, int port, CancellationToken ct)
    {
        try
        {
            using var client = new TcpClient();
            using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
            timeout.CancelAfter(TimeSpan.FromMilliseconds(800));
            await client.ConnectAsync(host, port, timeout.Token);
            return true;
        }
        catch { return false; }
    }
}
