using System.Diagnostics;
using System.Text;
using System.Text.Json;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class NativeBridge
{
    private readonly string _agentPath;
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNameCaseInsensitive = true,
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase
    };

    public NativeBridge(string? agentPath = null)
    {
        _agentPath = agentPath
            ?? Environment.GetEnvironmentVariable("CADENCE_AGENT_PATH")
            ?? Path.Combine(AppContext.BaseDirectory, "native", "CadenceAgent.exe");
    }

    public bool IsAvailable => File.Exists(_agentPath);
    public string AgentPath => _agentPath;

    public async Task<List<NativeWindowInfo>> ListWindowsAsync(string? filter = null, CancellationToken ct = default)
    {
        var args = new List<string> { "list-windows" };
        if (!string.IsNullOrWhiteSpace(filter)) { args.Add("--filter"); args.Add(filter); }
        return await RunJsonArrayAsync<NativeWindowInfo>(args, ct);
    }

    public async Task<NativeWindowInfo?> FindWindowAsync(string titleRegex, CancellationToken ct = default)
    {
        var args = new List<string> { "find-window", "--title", titleRegex };
        try { return await RunJsonAsync<NativeWindowInfo>(args, ct); }
        catch (InvalidOperationException ex) when (ex.Message.Contains("window not found", StringComparison.OrdinalIgnoreCase))
        {
            return null;
        }
    }

    public async Task<List<NativeUiaElement>> DumpUiaAsync(long hwnd, CancellationToken ct = default,
        string? controlType = null, int maxItems = 900)
    {
        var args = new List<string> { "uia-dump", "--hwnd", hwnd.ToString(), "--max", maxItems.ToString() };
        if (!string.IsNullOrWhiteSpace(controlType)) { args.Add("--type"); args.Add(controlType); }
        return await RunJsonArrayAsync<NativeUiaElement>(args, ct);
    }

    public Task<string> GetDialogTextAsync(long hwnd, CancellationToken ct = default) =>
        RunTextAsync(["dialog-text", "--hwnd", hwnd.ToString()], ct);

    public Task<string> CaptureAsync(long hwnd, string outputPath, CancellationToken ct = default) =>
        RunTextAsync(["capture", "--hwnd", hwnd.ToString(), "--out", outputPath], ct);

    public Task<string> CaptureScreenAsync(long hwnd, string outputPath, CancellationToken ct = default) =>
        RunTextAsync(["capture", "--hwnd", hwnd.ToString(), "--out", outputPath, "--source", "screen"], ct);

    public Task<string> ClickAsync(long hwnd, int x, int y, bool foreground, CancellationToken ct = default) =>
        RunTextAsync(["click", "--hwnd", hwnd.ToString(), "--x", x.ToString(), "--y", y.ToString(),
            "--unit", "client", "--mode", foreground ? "foreground" : "background"], ct);

    public Task<string> ClickNormalizedAsync(long hwnd, double x, double y, bool foreground,
        CancellationToken ct = default) =>
        RunTextAsync(["click", "--hwnd", hwnd.ToString(), "--x", x.ToString("0.######"),
            "--y", y.ToString("0.######"), "--unit", "normalized",
            "--mode", foreground ? "foreground" : "background"], ct);

    public Task<string> ClickScreenAsync(long hwnd, int x, int y, CancellationToken ct = default) =>
        RunTextAsync(["click", "--hwnd", hwnd.ToString(), "--x", x.ToString(), "--y", y.ToString(),
            "--unit", "screen", "--mode", "foreground"], ct);

    public Task<string> TypeTextAsync(long hwnd, string text, CancellationToken ct = default) =>
        RunTextAsync(["type", "--hwnd", hwnd.ToString(), "--text", text], ct);

    public Task<string> PressKeyAsync(long hwnd, int virtualKey, int modifierVirtualKey = 0,
        CancellationToken ct = default) =>
        RunTextAsync(["press-key", "--hwnd", hwnd.ToString(), "--key", virtualKey.ToString(),
            "--modifier", modifierVirtualKey.ToString()], ct);

    public Task<string> FocusWindowAsync(long hwnd, CancellationToken ct = default) =>
        RunTextAsync(["focus-window", "--hwnd", hwnd.ToString()], ct);

    public async Task<NativeUiaElement?> InvokeUiaAsync(long hwnd, string? nameRegex, string? automationId,
        CancellationToken ct = default)
    {
        var args = new List<string> { "uia-invoke", "--hwnd", hwnd.ToString() };
        if (!string.IsNullOrWhiteSpace(nameRegex)) { args.Add("--name"); args.Add(nameRegex); }
        if (!string.IsNullOrWhiteSpace(automationId)) { args.Add("--id"); args.Add(automationId); }
        return (await RunJsonArrayAsync<NativeUiaElement>(args, ct)).FirstOrDefault();
    }

    public async Task<NativeUiaElement?> ClickUiaAsync(long hwnd, string? nameRegex, string? automationId,
        string? controlType, int? index, bool foreground, CancellationToken ct = default,
        string? pathRegex = null, bool? editable = null, string? afterAutomationId = null)
    {
        var args = new List<string> { "uia-click", "--hwnd", hwnd.ToString(),
            "--mode", foreground ? "foreground" : "background" };
        if (!string.IsNullOrWhiteSpace(nameRegex)) { args.Add("--name"); args.Add(nameRegex); }
        if (!string.IsNullOrWhiteSpace(automationId)) { args.Add("--id"); args.Add(automationId); }
        if (!string.IsNullOrWhiteSpace(controlType)) { args.Add("--type"); args.Add(controlType); }
        if (!string.IsNullOrWhiteSpace(pathRegex)) { args.Add("--path"); args.Add(pathRegex); }
        if (!string.IsNullOrWhiteSpace(afterAutomationId)) { args.Add("--after-id"); args.Add(afterAutomationId); }
        if (editable is not null) { args.Add("--editable"); args.Add(editable.Value ? "true" : "false"); }
        if (index is not null) { args.Add("--index"); args.Add(index.Value.ToString()); }
        return (await RunJsonArrayAsync<NativeUiaElement>(args, ct)).FirstOrDefault();
    }

    public async Task<NativeUiaElement?> SetUiaTextAsync(long hwnd, string text, string? nameRegex = null,
        string? automationId = null, CancellationToken ct = default)
    {
        var args = new List<string> { "uia-set-text", "--hwnd", hwnd.ToString(), "--text", text };
        if (!string.IsNullOrWhiteSpace(nameRegex)) { args.Add("--name"); args.Add(nameRegex); }
        if (!string.IsNullOrWhiteSpace(automationId)) { args.Add("--id"); args.Add(automationId); }
        return (await RunJsonArrayAsync<NativeUiaElement>(args, ct)).FirstOrDefault();
    }

    public async Task<NativeUiaElement?> SelectListItemAsync(long hwnd, string listAutomationId, string itemText,
        string buttonRegex = "OK|确定", CancellationToken ct = default)
    {
        var args = new List<string>
        {
            "uia-select", "--hwnd", hwnd.ToString(), "--list-id", listAutomationId,
            "--item", itemText, "--button", buttonRegex
        };
        return (await RunJsonArrayAsync<NativeUiaElement>(args, ct)).FirstOrDefault();
    }

    public async Task<NativeUiaElement?> SelectProductAsync(long hwnd, string itemText, bool foreground = false,
        bool highest = false,
        CancellationToken ct = default)
    {
        var args = new List<string>
        {
            "select-product", "--hwnd", hwnd.ToString(), "--item", itemText,
            "--mode", foreground ? "foreground" : "background",
            "--highest", highest ? "true" : "false"
        };
        return (await RunJsonArrayAsync<NativeUiaElement>(args, ct)).FirstOrDefault();
    }

    public async Task<bool> CloseWindowAsync(long hwnd, CancellationToken ct = default)
    {
        var text = await RunTextAsync(["close-window", "--hwnd", hwnd.ToString()], ct);
        return text.Contains("closed", StringComparison.OrdinalIgnoreCase);
    }

    private async Task<T?> RunJsonAsync<T>(IEnumerable<string> args, CancellationToken ct)
    {
        var text = await RunTextAsync(args, ct);
        if (string.IsNullOrWhiteSpace(text)) return default;
        return JsonSerializer.Deserialize<T>(text, JsonOptions);
    }

    private async Task<List<T>> RunJsonArrayAsync<T>(IEnumerable<string> args, CancellationToken ct)
    {
        var text = await RunTextAsync(args, ct);
        if (string.IsNullOrWhiteSpace(text)) return new List<T>();
        return JsonSerializer.Deserialize<List<T>>(text, JsonOptions) ?? new List<T>();
    }

    private async Task<string> RunTextAsync(IEnumerable<string> args, CancellationToken ct)
    {
        if (!IsAvailable) throw new FileNotFoundException($"CadenceAgent not found: {_agentPath}");
        var psi = new ProcessStartInfo(_agentPath)
        {
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true,
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8
        };
        foreach (var arg in args) psi.ArgumentList.Add(arg);
        using var process = Process.Start(psi) ?? throw new InvalidOperationException("Failed to start CadenceAgent.");
        var stdout = await process.StandardOutput.ReadToEndAsync(ct);
        var stderr = await process.StandardError.ReadToEndAsync(ct);
        await process.WaitForExitAsync(ct);
        if (process.ExitCode != 0)
            throw new InvalidOperationException($"CadenceAgent failed ({process.ExitCode}): {stderr.Trim()} {stdout.Trim()}");
        return stdout.Trim();
    }
}

