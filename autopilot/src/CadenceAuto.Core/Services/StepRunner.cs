using System.Diagnostics;
using System.Text;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class StepExecutionResult
{
    public bool Success { get; set; }
    public bool Warning { get; set; }
    public int? ExitCode { get; set; }
    public string Message { get; set; } = "";
    public List<string> Artifacts { get; set; } = new();
    public string Stdout { get; set; } = "";
    public string Stderr { get; set; } = "";
    public string Category { get; set; } = "";
}

public sealed class GuiSessionState
{
    public long? WindowHandle { get; set; }
    public int? ProcessId { get; set; }
    public Process? Process { get; set; }
}

public sealed class StepRunner
{
    private readonly MaaRuntimeService _maa;
    private readonly ProfileCompiler _compiler;
    private readonly NativeBridge _native;

    public StepRunner(MaaRuntimeService maa, ProfileCompiler compiler, NativeBridge native)
    {
        _maa = maa;
        _compiler = compiler;
        _native = native;
    }

    public async Task<StepExecutionResult> RunAsync(
        ProfilePackage profile,
        ProfileStep step,
        string profileDirectory,
        string workDirectory,
        VariableContext ctx,
        ProfileDefaults defaults,
        GuiSessionState session,
        CancellationToken ct)
    {
        var sw = Stopwatch.StartNew();
        var resolved = new VariableResolver().Resolve(step, ctx);
        try
        {
            return resolved.Kind.ToLowerInvariant() switch
            {
                "cli" => await RunCliAsync(resolved, workDirectory, ct),
                "native" => await RunNativeAsync(resolved, workDirectory, session, ct),
                "maa" => await RunMaaAsync(profile, resolved, profileDirectory, workDirectory, ctx, defaults, ct),
                "check" => await RunCheckAsync(resolved, ctx, ct),
                _ => new StepExecutionResult { Success = false, Message = $"Unknown step kind: {resolved.Kind}", Category = ErrorCategories.Internal }
            };
        }
        catch (OperationCanceledException) { throw; }
        catch (Exception ex)
        {
            return new StepExecutionResult
            {
                Success = false,
                Message = ex.GetBaseException().Message,
                Category = ClassifyException(ex)
            };
        }
        finally { sw.Stop(); }
    }

    private async Task<StepExecutionResult> RunCliAsync(ProfileStep step, string workdir, CancellationToken ct)
    {
        var tool = ResolveTool(step.Tool);
        if (tool is null) return new StepExecutionResult
        {
            Success = false, Message = $"Tool not found: {step.Tool}", Category = ErrorCategories.MissingFile
        };

        var psi = new ProcessStartInfo(tool)
        {
            WorkingDirectory = workdir,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true,
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8
        };
        if (Path.GetFileName(tool).Equals("artwork.exe", StringComparison.OrdinalIgnoreCase))
            File.WriteAllText(Path.Combine(workdir, "art_param.txt"),
                "DEVICE_TYPE = GERBER_RS274X\r\nOUTPUT_UNITS = INCH\r\n");
        foreach (var arg in step.Args) psi.ArgumentList.Add(arg);
        using var p = Process.Start(psi) ?? throw new InvalidOperationException($"Failed to start {tool}");
        var stdoutTask = p.StandardOutput.ReadToEndAsync(ct);
        var stderrTask = p.StandardError.ReadToEndAsync(ct);
        var timeout = TimeSpan.FromSeconds(step.TimeoutSeconds > 0 ? step.TimeoutSeconds : 120);
        using var timeoutCts = CancellationTokenSource.CreateLinkedTokenSource(ct);
        timeoutCts.CancelAfter(timeout);
        try { await p.WaitForExitAsync(timeoutCts.Token); }
        catch (OperationCanceledException) when (!ct.IsCancellationRequested)
        {
            try { p.Kill(entireProcessTree: true); } catch { }
            return new StepExecutionResult { Success = false, Message = $"Timeout after {timeout.TotalSeconds:0}s", Category = ErrorCategories.Timeout };
        }
        var stdout = await stdoutTask;
        var stderr = await stderrTask;
        var missing = new List<string>();
        var artifacts = new List<string>();
        foreach (var pattern in step.Expect)
        {
            var hits = Directory.Exists(workdir)
                ? Directory.GetFiles(workdir, pattern, SearchOption.TopDirectoryOnly)
                : Array.Empty<string>();
            artifacts.AddRange(hits.Select(Path.GetFileName)!);
            if (hits.Length == 0) missing.Add(pattern);
        }
        var warning = p.ExitCode != 0 || missing.Count > 0;
        return new StepExecutionResult
        {
            Success = missing.Count == 0,
            Warning = warning,
            ExitCode = p.ExitCode,
            Artifacts = artifacts!,
            Stdout = stdout,
            Stderr = stderr,
            Message = missing.Count > 0 ? $"Missing expected output: {string.Join(", ", missing)}" : "",
            Category = warning ? ErrorCategories.Internal : ""
        };
    }

    private async Task<StepExecutionResult> RunNativeAsync(ProfileStep step, string workDirectory, GuiSessionState session, CancellationToken ct)
    {
        if (!_native.IsAvailable)
            return new StepExecutionResult { Success = false, Message = $"CadenceAgent not found: {_native.AgentPath}", Category = ErrorCategories.Internal };
        var command = step.NativeArgs.GetValueOrDefault("command", "find-window");
        switch (command)
        {
            case "launch":
            {
                var exe = step.NativeArgs.GetValueOrDefault("exe", "");
                if (string.IsNullOrWhiteSpace(exe) || !File.Exists(exe))
                    return new StepExecutionResult { Success = false, Message = $"executable not found: {exe}", Category = ErrorCategories.MissingFile };
                var args = (step.NativeArgs.GetValueOrDefault("args", "") ?? "")
                    .Split('|', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
                var workdir = step.NativeArgs.GetValueOrDefault("workdir", Path.GetDirectoryName(exe) ?? ".");
                var psi = new ProcessStartInfo(exe)
                {
                    WorkingDirectory = Directory.Exists(workdir) ? workdir : (Path.GetDirectoryName(exe) ?? "."),
                    UseShellExecute = false
                };
                foreach (var arg in args) psi.ArgumentList.Add(arg);
                var p = Process.Start(psi) ?? throw new InvalidOperationException($"Failed to launch {exe}");
                session.Process = p;
                session.ProcessId = p.Id;
                var waitTitle = step.NativeArgs.GetValueOrDefault("waitTitle", "");
                if (string.IsNullOrWhiteSpace(waitTitle))
                    return new StepExecutionResult { Success = true, Message = $"launched pid={p.Id}" };
                var timeout = step.TimeoutSeconds > 0 ? step.TimeoutSeconds : 60;
                var deadline = DateTime.UtcNow.AddSeconds(timeout);
                while (DateTime.UtcNow < deadline && !ct.IsCancellationRequested)
                {
                    try
                    {
                        var w = await _native.FindWindowAsync(waitTitle, ct);
                        if (w is not null && w.Visible)
                        {
                            session.WindowHandle = w.Handle;
                            return new StepExecutionResult { Success = true, Message = $"launched pid={p.Id} hwnd={w.Handle}" };
                        }
                    }
                    catch { }
                    await Task.Delay(350, ct);
                }
                return new StepExecutionResult
                {
                    Success = false,
                    Message = $"launch timeout waiting for '{waitTitle}'",
                    Category = ErrorCategories.Timeout
                };
            }
            case "select-product":
            {
                var hwnd = session.WindowHandle
                           ?? (long.TryParse(step.NativeArgs.GetValueOrDefault("hwnd", "0"), out var parsedHwnd) ? parsedHwnd : 0);
                if (hwnd == 0 && !string.IsNullOrWhiteSpace(step.NativeArgs.GetValueOrDefault("title")))
                {
                    var w = await _native.FindWindowAsync(step.NativeArgs["title"], ct);
                    hwnd = w?.Handle ?? 0;
                }
                if (hwnd == 0)
                    return new StepExecutionResult { Success = false, Message = "product window not found", Category = ErrorCategories.ProductDialog };
                var item = step.NativeArgs.GetValueOrDefault("item", "");
                var foreground = step.NativeArgs.GetValueOrDefault("inputMode", "background").Equals("foreground", StringComparison.OrdinalIgnoreCase);
                var highest = step.NativeArgs.GetValueOrDefault("highest", "false").Equals("true", StringComparison.OrdinalIgnoreCase);
                var picked = await _native.SelectProductAsync(hwnd, item, foreground, highest, ct);
                return picked is null
                    ? new StepExecutionResult { Success = false, Message = highest ? "no product item available" : $"product item not found: {item}", Category = ErrorCategories.ProductDialog }
                    : new StepExecutionResult { Success = true, Message = $"selected product={picked.Name}" };
            }
            case "wait-window":
            {
                var title = step.NativeArgs.GetValueOrDefault("title", "");
                var timeout = step.TimeoutSeconds > 0 ? step.TimeoutSeconds : 60;
                var deadline = DateTime.UtcNow.AddSeconds(timeout);
                while (DateTime.UtcNow < deadline && !ct.IsCancellationRequested)
                {
                    var w = await _native.FindWindowAsync(title, ct);
                    if (w is not null && w.Visible)
                    {
                        session.WindowHandle = w.Handle;
                        return new StepExecutionResult { Success = true, Message = $"hwnd={w.Handle} title={w.Title}" };
                    }
                    await Task.Delay(350, ct);
                }
                return new StepExecutionResult { Success = false, Message = $"window timeout: {title}", Category = ErrorCategories.Timeout };
            }
            case "wait":
            {
                var ms = int.TryParse(step.NativeArgs.GetValueOrDefault("ms", "1000"), out var delay) ? delay : 1000;
                await Task.Delay(Math.Max(0, ms), ct);
                return new StepExecutionResult { Success = true, Message = $"waited {ms}ms" };
            }
            case "close-window":
            {
                var hwnd = session.WindowHandle
                           ?? (long.TryParse(step.NativeArgs.GetValueOrDefault("hwnd", "0"), out var h2) ? h2 : 0);
                var gracefulOnly = step.NativeArgs.GetValueOrDefault("gracefulOnly", "false")
                    .Equals("true", StringComparison.OrdinalIgnoreCase);
                if (hwnd == 0 && session.Process is { HasExited: false } p0)
                {
                    p0.CloseMainWindow();
                }
                else if (hwnd != 0)
                {
                    await _native.CloseWindowAsync(hwnd, ct);
                }
                if (session.Process is { } p)
                {
                    for (var i = 0; i < 20 && !p.HasExited; i++) await Task.Delay(250, ct);
                    if (!p.HasExited && !gracefulOnly) { try { p.Kill(entireProcessTree: true); } catch { } }
                }
                var exited = session.Process?.HasExited ?? true;
                session.WindowHandle = null;
                session.Process = null;
                session.ProcessId = null;
                return new StepExecutionResult
                {
                    Success = exited || gracefulOnly,
                    Message = exited ? "window/process closed" : "graceful close requested",
                    Category = exited ? "" : ErrorCategories.Timeout
                };
            }
            case "list-windows":
            {
                var windows = await _native.ListWindowsAsync(step.NativeArgs.GetValueOrDefault("filter"), ct);
                return new StepExecutionResult { Success = true, Message = $"windows={windows.Count}", Stdout = System.Text.Json.JsonSerializer.Serialize(windows) };
            }
            case "find-window":
            {
                var w = await _native.FindWindowAsync(step.NativeArgs.GetValueOrDefault("title", ""), ct);
                if (w is null)
                    return new StepExecutionResult { Success = false, Message = "window not found", Category = ErrorCategories.DialogUnknown };
                session.WindowHandle = w.Handle;
                var capture = step.NativeArgs.GetValueOrDefault("capture");
                if (!string.IsNullOrWhiteSpace(capture))
                    await _native.CaptureAsync(w.Handle, capture, ct);
                return new StepExecutionResult
                {
                    Success = true,
                    Message = $"hwnd={w.Handle}",
                    Artifacts = string.IsNullOrWhiteSpace(capture) ? [] : [Path.GetFileName(capture)],
                    Stdout = System.Text.Json.JsonSerializer.Serialize(w)
                };
            }
            case "uia-dump":
            {
                var hwnd = long.TryParse(step.NativeArgs.GetValueOrDefault("hwnd", "0"), out var parsed) ? parsed : 0;
                if (hwnd == 0) hwnd = session.WindowHandle ?? 0;
                if (hwnd == 0 && !string.IsNullOrWhiteSpace(step.NativeArgs.GetValueOrDefault("title")))
                {
                    var w = await _native.FindWindowAsync(step.NativeArgs["title"], ct);
                    hwnd = w?.Handle ?? 0;
                }
                var elements = await _native.DumpUiaAsync(hwnd, ct);
                var json = System.Text.Json.JsonSerializer.Serialize(elements);
                var outName = step.NativeArgs.GetValueOrDefault("out", "");
                var artifacts = new List<string>();
                if (!string.IsNullOrWhiteSpace(outName))
                {
                    var outPath = Path.IsPathRooted(outName) ? outName : Path.Combine(workDirectory, outName);
                    await File.WriteAllTextAsync(outPath, json, ct);
                    artifacts.Add(Path.GetFileName(outPath));
                }
                return new StepExecutionResult
                {
                    Success = elements.Count > 0,
                    Message = $"uia elements={elements.Count}",
                    Artifacts = artifacts,
                    Stdout = json
                };
            }
            case "uia-select":
            {
                var hwnd = long.Parse(step.NativeArgs.GetValueOrDefault("hwnd", "0"));
                if (hwnd == 0) hwnd = session.WindowHandle ?? 0;
                var e = await _native.SelectListItemAsync(hwnd,
                    step.NativeArgs.GetValueOrDefault("listId", ""),
                    step.NativeArgs.GetValueOrDefault("item", ""),
                    step.NativeArgs.GetValueOrDefault("button", "OK|确定"), ct);
                return e is null
                    ? new StepExecutionResult { Success = false, Message = "uia item not found", Category = ErrorCategories.ProductDialog }
                    : new StepExecutionResult { Success = true, Message = $"selected={e.Name}", Stdout = System.Text.Json.JsonSerializer.Serialize(e) };
            }
            case "uia-invoke":
            {
                var hwnd = session.WindowHandle
                           ?? (long.TryParse(step.NativeArgs.GetValueOrDefault("hwnd", "0"), out var ih) ? ih : 0);
                var e = await _native.InvokeUiaAsync(hwnd,
                    step.NativeArgs.GetValueOrDefault("name"),
                    step.NativeArgs.GetValueOrDefault("id"), ct);
                return e is null
                    ? new StepExecutionResult { Success = false, Message = "uia invoke target not found", Category = ErrorCategories.DialogUnknown }
                    : new StepExecutionResult { Success = true, Message = $"invoked={e.Name}", Stdout = System.Text.Json.JsonSerializer.Serialize(e) };
            }
            case "uia-set-text":
            {
                var hwnd = session.WindowHandle
                           ?? (long.TryParse(step.NativeArgs.GetValueOrDefault("hwnd", "0"), out var th) ? th : 0);
                var e = await _native.SetUiaTextAsync(hwnd,
                    step.NativeArgs.GetValueOrDefault("text", ""),
                    step.NativeArgs.GetValueOrDefault("name"),
                    step.NativeArgs.GetValueOrDefault("id"), ct);
                return e is null
                    ? new StepExecutionResult { Success = false, Message = "uia text target not found", Category = ErrorCategories.DialogUnknown }
                    : new StepExecutionResult { Success = true, Message = $"text set on {e.Name}" };
            }
            case "click":
            {
                var hwnd = session.WindowHandle
                           ?? (long.TryParse(step.NativeArgs.GetValueOrDefault("hwnd", "0"), out var ch) ? ch : 0);
                var foreground = step.NativeArgs.GetValueOrDefault("inputMode", "background").Equals("foreground", StringComparison.OrdinalIgnoreCase);
                var unit = step.NativeArgs.GetValueOrDefault("unit", "normalized");
                if (unit.Equals("client", StringComparison.OrdinalIgnoreCase))
                {
                    var x = int.Parse(step.NativeArgs.GetValueOrDefault("x", "0"));
                    var y = int.Parse(step.NativeArgs.GetValueOrDefault("y", "0"));
                    var text = await _native.ClickAsync(hwnd, x, y, foreground, ct);
                    return new StepExecutionResult { Success = text.Contains("clicked"), Message = text };
                }
                var nx = double.Parse(step.NativeArgs.GetValueOrDefault("x", "0"), System.Globalization.CultureInfo.InvariantCulture);
                var ny = double.Parse(step.NativeArgs.GetValueOrDefault("y", "0"), System.Globalization.CultureInfo.InvariantCulture);
                if (nx is < 0 or > 1 || ny is < 0 or > 1)
                    return new StepExecutionResult { Success = false, Message = "normalized click coordinates must be 0..1", Category = ErrorCategories.Internal };
                var clickText = await _native.ClickNormalizedAsync(hwnd, nx, ny, foreground, ct);
                return new StepExecutionResult { Success = clickText.Contains("clicked"), Message = clickText };
            }
            case "capture":
            {
                var hwnd = long.Parse(step.NativeArgs.GetValueOrDefault("hwnd", "0"));
                if (hwnd == 0) hwnd = session.WindowHandle ?? 0;
                var output = step.NativeArgs.GetValueOrDefault("capture",
                    step.NativeArgs.GetValueOrDefault("out", "window.png"));
                var outputPath = Path.IsPathRooted(output) ? output : Path.Combine(workDirectory, output);
                await _native.CaptureAsync(hwnd, outputPath, ct);
                return new StepExecutionResult { Success = File.Exists(outputPath), Artifacts = [Path.GetFileName(outputPath)], Message = "captured" };
            }
            default:
                return new StepExecutionResult { Success = false, Message = $"Unsupported native command: {command}", Category = ErrorCategories.Internal };
        }
    }

    private async Task<StepExecutionResult> RunMaaAsync(
        ProfilePackage profile, ProfileStep step, string profileDirectory, string workdir,
        VariableContext ctx, ProfileDefaults defaults, CancellationToken ct)
    {
        if (string.IsNullOrWhiteSpace(step.Entry))
            return new StepExecutionResult { Success = false, Message = "MAA step has no entry pipeline node", Category = ErrorCategories.Internal };
        var resource = _compiler.Compile(profile, profileDirectory, workdir, ctx);
        var titleRegex = profile.Windows.FirstOrDefault()?.TitleRegex ?? "";
        try
        {
            await _maa.RunPipelineAsync(profile, resource, step.Entry, titleRegex, defaults, ct);
            return new StepExecutionResult { Success = true, Message = $"maa entry={step.Entry}", Artifacts = step.Expect.ToList() };
        }
        catch (Exception ex)
        {
            var message = ex.GetBaseException().Message;
            return new StepExecutionResult
            {
                Success = false,
                Message = message,
                Category = message.Contains("license", StringComparison.OrdinalIgnoreCase)
                    ? ErrorCategories.License
                    : ErrorCategories.Internal
            };
        }
    }

    private async Task<StepExecutionResult> RunCheckAsync(ProfileStep step, VariableContext ctx, CancellationToken ct)
    {
        var kind = step.NativeArgs.GetValueOrDefault("check", "file");
        if (kind == "file")
        {
            var path = step.NativeArgs.GetValueOrDefault("path", ctx.InputPath);
            return File.Exists(path)
                ? new StepExecutionResult { Success = true, Message = $"exists: {path}" }
                : new StepExecutionResult { Success = false, Message = $"missing: {path}", Category = ErrorCategories.MissingFile };
        }
        if (kind == "port")
        {
            var host = step.NativeArgs.GetValueOrDefault("host", "127.0.0.1");
            var port = int.Parse(step.NativeArgs.GetValueOrDefault("port", "5280"));
            try
            {
                using var client = new System.Net.Sockets.TcpClient();
                await client.ConnectAsync(host, port, ct);
                return new StepExecutionResult { Success = true, Message = $"{host}:{port} open" };
            }
            catch (Exception ex)
            {
                return new StepExecutionResult { Success = false, Message = $"{host}:{port} closed: {ex.Message}", Category = ErrorCategories.License };
            }
        }
        return new StepExecutionResult { Success = false, Message = $"unknown check: {kind}", Category = ErrorCategories.Internal };
    }

    private static string? ResolveTool(string tool)
    {
        if (string.IsNullOrWhiteSpace(tool)) return null;
        if (File.Exists(tool)) return Path.GetFullPath(tool);
        var envRoot = Environment.GetEnvironmentVariable("CADENCE_ROOT") ?? @"D:\software\Cadence\SPB_25.1";
        var candidates = new[]
        {
            Path.Combine(envRoot, tool),
            Path.Combine(envRoot, "tools", "bin", tool),
            Path.Combine(envRoot, "tools", "bin", "32bit", tool),
            Path.Combine(AppContext.BaseDirectory, tool),
        };
        return candidates.FirstOrDefault(File.Exists);
    }

    private static string ClassifyException(Exception ex)
    {
        var msg = ex.GetBaseException().Message;
        if (msg.Contains("license", StringComparison.OrdinalIgnoreCase)) return ErrorCategories.License;
        if (msg.Contains("not found", StringComparison.OrdinalIgnoreCase)) return ErrorCategories.MissingFile;
        return ErrorCategories.Internal;
    }
}
