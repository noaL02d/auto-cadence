using System.Diagnostics;
using System.Text;
using System.Text.RegularExpressions;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public interface IRouterRunner
{
    Task<RouterRunResult> RunAsync(
        RouterPlan plan,
        ProfileDefaults defaults,
        string dsnPath,
        string workDirectory,
        CancellationToken ct = default);
}

public sealed class RouterRunner : IRouterRunner
{
    private readonly NativeBridge _native;
    private readonly RouterCompiler _compiler = new();

    public RouterRunner(NativeBridge native) => _native = native;

    public async Task<RouterRunResult> RunAsync(
        RouterPlan plan,
        ProfileDefaults defaults,
        string dsnPath,
        string workDirectory,
        CancellationToken ct = default)
    {
        var compiled = _compiler.Compile(plan);
        var doPath = Path.Combine(workDirectory, "router.do");
        await File.WriteAllTextAsync(doPath, compiled.DoText, ct);
        var root = Environment.GetEnvironmentVariable("CADENCE_ROOT") ?? @"D:\software\Cadence\SPB_25.1";
        var exe = Path.Combine(root, "tools", "bin", "32bit", "specctra.exe");
        if (!File.Exists(exe)) throw new FileNotFoundException("specctra.exe not found", exe);

        var stdoutPath = Path.Combine(workDirectory, "router.stdout.txt");
        var stderrPath = Path.Combine(workDirectory, "router.stderr.txt");
        var psi = new ProcessStartInfo(exe)
        {
            WorkingDirectory = workDirectory,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true,
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8
        };
        foreach (var arg in new[] { Path.GetFullPath(dsnPath), "-do", "router.do", "-quit", "-s", "monitor.sts" })
            psi.ArgumentList.Add(arg);

        using var process = Process.Start(psi) ?? throw new InvalidOperationException("Failed to start specctra.");
        var stdoutTask = process.StandardOutput.ReadToEndAsync(ct);
        var stderrTask = process.StandardError.ReadToEndAsync(ct);
        var product = await SelectProductAsync(process, plan.ProductChoice, ct);
        var timeout = TimeSpan.FromSeconds(defaults.StepTimeoutSeconds > 0 ? defaults.StepTimeoutSeconds : 600);
        using var timeoutCts = CancellationTokenSource.CreateLinkedTokenSource(ct);
        timeoutCts.CancelAfter(timeout);
        var exited = false;
        try { await process.WaitForExitAsync(timeoutCts.Token); exited = true; }
        catch (OperationCanceledException) when (!ct.IsCancellationRequested)
        {
            try { process.Kill(entireProcessTree: true); } catch { }
        }
        var stdout = await stdoutTask;
        var stderr = await stderrTask;
        await File.WriteAllTextAsync(stdoutPath, stdout, ct);
        await File.WriteAllTextAsync(stderrPath, stderr, ct);

        var statusPath = Path.Combine(workDirectory, compiled.StatusFile);
        if (!File.Exists(statusPath))
            statusPath = Path.Combine(workDirectory, "router_status.sts");
        var result = File.Exists(statusPath)
            ? RouterReportParser.Parse(statusPath)
            : new RouterRunResult();
        result.RunId = Guid.NewGuid().ToString("N")[..12];
        result.RequestedProduct = plan.ProductChoice;
        result.SelectedProduct = product;
        result.ExitCode = exited ? process.ExitCode : -1;
        result.Status = !exited ? "timeout" : (result.Completion is >= 99.999 ? "success" : "partial");
        if (exited && process.ExitCode != 0)
            result.Warnings.Add($"specctra exit code={process.ExitCode}; validated status file took precedence");
        result.DoFile = doPath;
        result.Stdout = stdoutPath;
        result.Stderr = stderrPath;
        result.StatusFile = statusPath;
        result.RouteFile = Path.Combine(workDirectory, compiled.RouteFile);
        var didFile = Directory.EnumerateFiles(workDirectory, "*.did", SearchOption.TopDirectoryOnly)
            .OrderByDescending(File.GetLastWriteTimeUtc)
            .FirstOrDefault();
        result.DidFile = didFile;
        if (didFile is not null)
        {
            var didText = await File.ReadAllTextAsync(didFile, ct);
            var selected = Regex.Match(didText, @"(?im)^select_product\s+(.+?)\s*$");
            if (selected.Success) result.SelectedProduct = selected.Groups[1].Value.Trim();
        }
        result.ProductSelectionVerified = result.SelectedProduct?.Contains("256U", StringComparison.OrdinalIgnoreCase) == true;
        if (!string.IsNullOrWhiteSpace(result.SelectedProduct))
            result.Warnings.Add(result.ProductSelectionVerified
                ? $"product={result.SelectedProduct}; highest Router tier verified"
                : $"product={result.SelectedProduct}; highest Router tier was not confirmed");
        else
            result.Warnings.Add("product selection was not discovered in the .did file");
        result.Artifacts = new[] { doPath, stdoutPath, stderrPath, statusPath, result.RouteFile, didFile }
            .Where(x => x is not null && File.Exists(x))
            .Select(x => x!)
            .ToList();
        result.Warnings.AddRange(compiled.Warnings);
        if (!exited) result.Status = "timeout";
        return result;
    }

    private async Task<string?> SelectProductAsync(Process process, string choice, CancellationToken ct)
    {
        var deadline = DateTime.UtcNow.AddSeconds(30);
        while (DateTime.UtcNow < deadline && !process.HasExited && !ct.IsCancellationRequested)
        {
            try
            {
                var windows = await _native.ListWindowsAsync(null, ct);
                var w = windows.Where(x => x.Visible
                        && x.ProcessId == process.Id
                        && Regex.IsMatch(x.Title, "product|router|cadence|specctra", RegexOptions.IgnoreCase))
                    .OrderByDescending(x => Regex.IsMatch(x.Title, "product selection|product choice|产品选择", RegexOptions.IgnoreCase))
                    .ThenByDescending(x => x.ClassName.Equals("#32770", StringComparison.OrdinalIgnoreCase))
                    .FirstOrDefault();
                if (w is not null)
                {
                    var picked = await _native.SelectProductAsync(w.Handle,
                        choice.Equals("highest", StringComparison.OrdinalIgnoreCase) ? "Router" : choice,
                        highest: true, ct: ct);
                    if (picked is not null) return picked.Name;
                }
            }
            catch { }
            await Task.Delay(350, ct);
        }
        return null;
    }
}

public static class RouterReportParser
{
    public static RouterRunResult Parse(string path)
    {
        var text = File.ReadAllText(path);
        var result = new RouterRunResult { StatusFile = path };
        result.Completion = MatchDouble(text, @"Completion\s*=\s*([0-9.]+)%");
        result.Unconnected = MatchInt(text, @"Unconnections\s*=\s*(\d+)");
        result.Vias = MatchInt(text, @"Total Vias\s*=\s*(\d+)");
        result.ActualManhattanRatio = MatchDouble(text, @"Ratio\s+Actual\s*/\s*Manhattan\s*=\s*([0-9.]+)");
        foreach (var line in text.Split('\n'))
        {
            var cells = line.Split('|').Select(x => x.Trim()).ToArray();
            if (cells.Length < 9 || !new[] { "Bus", "Fanout", "Route", "Clean" }.Contains(cells[1])) continue;
            if (!int.TryParse(cells[2], out var number)) continue;
            result.Passes.Add(new RouterPass
            {
                Name = cells[1], Number = number,
                Conflicts = ParseCell(cells, 3),
                Clear = ParseCell(cells, 4),
                Fail = ParseCell(cells, 5),
                Unrouted = ParseCell(cells, 6),
                Vias = ParseCell(cells, 7)
            });
        }
        if (result.Completion is null)
            result.Warnings.Add("status file parsed but completion was not found");
        return result;
    }

    private static double? MatchDouble(string text, string pattern)
    {
        var m = Regex.Match(text, pattern, RegexOptions.IgnoreCase);
        return m.Success && double.TryParse(m.Groups[1].Value, System.Globalization.CultureInfo.InvariantCulture, out var value)
            ? value : null;
    }

    private static int? MatchInt(string text, string pattern)
    {
        var m = Regex.Match(text, pattern, RegexOptions.IgnoreCase);
        return m.Success && int.TryParse(m.Groups[1].Value, out var value) ? value : null;
    }

    private static int ParseCell(string[] cells, int index) =>
        index < cells.Length && int.TryParse(cells[index], out var value) ? value : 0;
}
