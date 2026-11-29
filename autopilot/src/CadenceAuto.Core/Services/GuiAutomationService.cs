using System.Text.RegularExpressions;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class GuiAutomationService
{
    private static readonly Dictionary<string, (string Process, string Title)> Targets =
        new(StringComparer.OrdinalIgnoreCase)
        {
            ["orcadx"] = (@"orcadx|unison", @"OrCAD X|Cadence Product Choices"),
            ["orcad"] = (@"orcadx|unison", @"OrCAD X|Cadence Product Choices"),
            ["capture"] = (@"capture|orcadx|unison", @"Capture|OrCAD X|Cadence Product Choices"),
            ["allegro"] = (@"allegro|pcbeditor", @"Allegro|Cadence Product Choices"),
            ["router"] = (@"specctra|router", @"Router|SPECCTRA|Cadence Product Choices"),
            ["cadence"] = (@"orcadx|unison|capture|allegro|specctra|apd|aurora", @"Cadence|OrCAD|Allegro|Capture")
        };

    private readonly NativeBridge _native;

    public GuiAutomationService(NativeBridge native, MaaVisionService vision)
    {
        _native = native;
        Vision = vision;
    }

    public MaaVisionService Vision { get; }

    public Task<List<NativeWindowInfo>> ListWindowsAsync(string? filter = null, CancellationToken ct = default) =>
        _native.ListWindowsAsync(filter, ct);

    public async Task<NativeWindowInfo> ResolveWindowAsync(string? target = null, string? process = null,
        string? title = null, long? hwnd = null, CancellationToken ct = default)
    {
        var windows = await _native.ListWindowsAsync(null, ct);
        if (hwnd is > 0)
        {
            var exact = windows.FirstOrDefault(x => x.Handle == hwnd.Value);
            return exact ?? throw new InvalidOperationException($"Window handle not found: {hwnd.Value}");
        }

        if (!string.IsNullOrWhiteSpace(target) && Targets.TryGetValue(target, out var known))
        {
            process ??= known.Process;
            title ??= known.Title;
        }
        if (string.IsNullOrWhiteSpace(process) && string.IsNullOrWhiteSpace(title))
        {
            process = Targets["cadence"].Process;
            title = Targets["cadence"].Title;
        }

        var candidates = windows.Where(x => x.Visible
                                            && Matches(x.ProcessName, process)
                                            && Matches(x.Title, title)).ToList();
        if (candidates.Count == 0)
            throw new InvalidOperationException(
                $"No visible window matched process='{process ?? "*"}', title='{title ?? "*"}'.");

        // Prefer the foreground Cadence window, then document/product windows over generic launchers.
        return candidates
            .OrderByDescending(x => x.Foreground)
            .ThenByDescending(x => Regex.IsMatch(x.Title, @"design|board|\.brd|\.dsn|schematic|png|\.mcm|\.sip",
                RegexOptions.IgnoreCase))
            .ThenByDescending(x => x.Width * x.Height)
            .First();
    }

    public async Task<GuiInspection> InspectAsync(NativeWindowInfo window, string? screenshotPath,
        bool includeOcr, int[]? roi, CancellationToken ct = default, string? controlType = null)
    {
        screenshotPath = string.IsNullOrWhiteSpace(screenshotPath)
            ? Path.Combine(Environment.CurrentDirectory, "gui-capture.png")
            : Path.GetFullPath(screenshotPath);
        Directory.CreateDirectory(Path.GetDirectoryName(screenshotPath)!);
        var inspection = new GuiInspection { Window = window, Screenshot = screenshotPath };
        await _native.CaptureAsync(window.Handle, screenshotPath, ct);
        inspection.Elements = await _native.DumpUiaAsync(window.Handle, ct, controlType, 600);
        if (includeOcr)
        {
            try { inspection.Ocr = await ReadTextAsync(window, roi, ct); }
            catch (Exception ex) { inspection.Warnings.Add(ex.GetBaseException().Message); }
        }
        return inspection;
    }

    public async Task<string> CaptureAsync(NativeWindowInfo window, string outputPath,
        CancellationToken ct = default)
    {
        outputPath = Path.GetFullPath(outputPath);
        Directory.CreateDirectory(Path.GetDirectoryName(outputPath)!);
        await _native.CaptureAsync(window.Handle, outputPath, ct);
        return outputPath;
    }

    public static List<NativeUiaElement> FindElements(IEnumerable<NativeUiaElement> elements,
        string? name = null, string? automationId = null, string? controlType = null)
    {
        return elements.Where(x =>
                (string.IsNullOrWhiteSpace(name) || Matches(x.Name, name))
                && (string.IsNullOrWhiteSpace(automationId) || Matches(x.AutomationId, automationId))
                && (string.IsNullOrWhiteSpace(controlType) || Matches(x.ControlType, controlType)))
            .ToList();
    }

    public async Task<NativeUiaElement?> ClickElementAsync(NativeWindowInfo window, string? name,
        string? automationId, string? controlType, int? index, bool foreground,
        CancellationToken ct = default, string? path = null, bool? editable = null,
        string? afterAutomationId = null)
    {
        if (string.IsNullOrWhiteSpace(name) && string.IsNullOrWhiteSpace(automationId)
            && string.IsNullOrWhiteSpace(controlType) && index is null)
        {
            var elements = await _native.DumpUiaAsync(window.Handle, ct);
            var first = elements.FirstOrDefault(x => x.Invokable && x.Enabled && !x.Offscreen);
            index = first?.Index;
        }
        return await _native.ClickUiaAsync(window.Handle, name, automationId, controlType, index, foreground,
            ct, path, editable, afterAutomationId);
    }

    public async Task InputTextAsync(NativeWindowInfo window, string text, string? focusName,
        string? focusAutomationId, string? focusControlType, int? focusIndex, bool pressEnter,
        bool foreground, CancellationToken ct = default, string? focusPath = null, bool? focusEditable = null,
        string? focusAfterAutomationId = null)
    {
        if (!string.IsNullOrWhiteSpace(focusName) || !string.IsNullOrWhiteSpace(focusAutomationId)
            || !string.IsNullOrWhiteSpace(focusControlType) || focusIndex is not null)
        {
            var focused = await ClickElementAsync(window, focusName, focusAutomationId,
                focusControlType ?? "Edit|Document|Pane|Custom", focusIndex, foreground, ct,
                focusPath, focusEditable, focusAfterAutomationId);
            if (focused is null)
                throw new InvalidOperationException("Input target was not found.");
            await Task.Delay(120, ct);
        }
        await _native.TypeTextAsync(window.Handle, text, ct);
        if (pressEnter) await _native.PressKeyAsync(window.Handle, 13, 0, ct);
    }

    public Task<string> PressKeyAsync(NativeWindowInfo window, int virtualKey,
        CancellationToken ct = default) => _native.PressKeyAsync(window.Handle, virtualKey, 0, ct);

    public Task<string> PressKeyAsync(NativeWindowInfo window, int virtualKey, int modifierVirtualKey,
        CancellationToken ct = default) =>
        _native.PressKeyAsync(window.Handle, virtualKey, modifierVirtualKey, ct);

    public Task<string> ClickNormalizedAsync(NativeWindowInfo window, double x, double y, bool foreground,
        CancellationToken ct = default) =>
        _native.ClickNormalizedAsync(window.Handle, x, y, foreground, ct);

    public async Task<GuiVisualMatch?> FindImageAsync(NativeWindowInfo window, string templatePath,
        string mode, double threshold, int[]? roi, CancellationToken ct = default) =>
        await Vision.FindWindowImageAsync(window.Handle, Path.GetFullPath(templatePath), mode, threshold, roi, ct);

    public async Task<List<GuiTextMatch>> ReadTextAsync(NativeWindowInfo window, int[]? roi,
        CancellationToken ct = default)
    {
        var matches = await Vision.RecognizeWindowTextAsync(window.Handle, roi, ct);
        foreach (var match in matches)
        {
            match.SourceHandle = window.Handle;
            match.SourceX = match.X;
            match.SourceY = match.Y;
        }
        var windows = await _native.ListWindowsAsync(null, ct);
        var popups = windows.Where(x => x.Visible
                                        && x.ProcessId == window.ProcessId
                                        && x.Handle != window.Handle
                                        && x.Width > 20 && x.Height > 20
                                        && x.X >= window.X - 8 && x.Y >= window.Y - 8
                                        && x.X + x.Width <= window.X + window.Width + 8
                                        && x.Y + x.Height <= window.Y + window.Height + 8)
            .GroupBy(x => (x.X, x.Y, x.Width, x.Height, x.ClassName))
            .Select(x => x.First())
            .ToList();
        foreach (var popup in popups)
        {
            try
            {
                var popupMatches = await Vision.RecognizeWindowTextAsync(popup.Handle, roi, ct);
                foreach (var match in popupMatches)
                {
                    match.SourceHandle = popup.Handle;
                    match.SourceX = match.X;
                    match.SourceY = match.Y;
                    match.X += popup.X - window.X;
                    match.Y += popup.Y - window.Y;
                    matches.Add(match);
                }
            }
            catch { }
        }
        return matches;
    }

    public async Task<GuiTextMatch?> ClickTextAsync(NativeWindowInfo window, string textPattern,
        int[]? roi, CancellationToken ct = default)
    {
        var matches = await ReadTextAsync(window, roi, ct);
        var match = matches.FirstOrDefault(x => Matches(x.Text, textPattern));
        if (match is null) return null;
        await Vision.ClickWindowAsync(match.SourceHandle, match.SourceX + match.Width / 2,
            match.SourceY + match.Height / 2, ct);
        return match;
    }

    public async Task<GuiVisualMatch?> ClickImageAsync(NativeWindowInfo window, string templatePath,
        string mode, double threshold, int[]? roi, CancellationToken ct = default)
    {
        var match = await FindImageAsync(window, templatePath, mode, threshold, roi, ct);
        if (match is null) return null;
        await Vision.ClickWindowAsync(window.Handle, match.X + match.Width / 2,
            match.Y + match.Height / 2, ct);
        return match;
    }

    private static bool Matches(string? value, string? pattern)
    {
        if (string.IsNullOrWhiteSpace(pattern)) return true;
        try { return Regex.IsMatch(value ?? "", pattern, RegexOptions.IgnoreCase); }
        catch (ArgumentException) { return (value ?? "").Contains(pattern, StringComparison.OrdinalIgnoreCase); }
    }
}
