using System.Text;
using System.Text.Json;
using CadenceAuto.Core;
using CadenceAuto.Core.Models;
using CadenceAuto.Core.Services;

namespace CadenceAuto.Cli;

internal sealed class GuiCommands
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true
    };

    private readonly CadenceAutoRuntime _runtime;
    private readonly string[] _args;
    private GuiSession? _session;

    public GuiCommands(CadenceAutoRuntime runtime, string[] args)
    {
        _runtime = runtime;
        _args = args;
    }

    public async Task<int> RunAsync(CancellationToken ct = default)
    {
        if (_args.Length < 2 || _args[1] is "help" or "-h" or "--help")
        {
            PrintHelp();
            return 0;
        }
        var command = _args[1].ToLowerInvariant();
        try
        {
            return command switch
            {
                "windows" or "list" or "ls" => await WindowsAsync(ct),
                "inspect" or "read" => await InspectAsync(ct),
                "tree" or "ui" => await TreeAsync(ct),
                "screenshot" or "capture" => await ScreenshotAsync(ct),
                "click" => await ClickAsync(ct),
                "input" or "type" or "text" => await InputAsync(ct),
                "command" => await CommandAsync(ct),
                "tcl" => await CommandAsync(ct),
                "skill" => await SkillAsync(ct),
                "menu" => await MenuAsync(ct),
                "key" or "keys" => await KeyAsync(ct),
                "ocr" => await OcrAsync(ct),
                "find-image" => await FindImageAsync(ct, click: false),
                "click-image" => await FindImageAsync(ct, click: true),
                "click-text" => await ClickTextAsync(ct),
                "select-product" => await SelectProductAsync(ct),
                "focus" => await FocusAsync(ct),
                "close" => await CloseAsync(ct),
                "shell" or "repl" => await ShellAsync(ct),
                _ => Unknown(command)
            };
        }
        catch (OperationCanceledException)
        {
            Console.Error.WriteLine("cancelled");
            return 5;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"ERROR: {ex.GetBaseException().Message}");
            if (Has("--json"))
                Console.WriteLine(JsonSerializer.Serialize(new { status = "error", message = ex.GetBaseException().Message }, JsonOptions));
            return 10;
        }
    }

    private async Task<int> WindowsAsync(CancellationToken ct)
    {
        var windows = await _runtime.Gui.ListWindowsAsync(Value("--filter"), ct);
        if (Has("--json"))
        {
            Console.WriteLine(JsonSerializer.Serialize(windows, JsonOptions));
            return 0;
        }
        foreach (var w in windows)
        {
            Console.WriteLine(
                $"hwnd={w.Handle} pid={w.ProcessId} process={w.ProcessName} foreground={w.Foreground} " +
                $"client={w.ClientWidth}x{w.ClientHeight}@dpi{w.Dpi} title={w.Title}");
        }
        return 0;
    }

    private async Task<int> InspectAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var outPath = Value("--out") ?? $"gui-{SafeName(window.ProcessName)}-{DateTime.Now:HHmmss}.png";
        var inspection = await _runtime.Gui.InspectAsync(window, outPath, Has("--ocr"), Roi(), ct,
            Value("--filter-type") ?? Value("--type"));
        var treePath = Value("--tree-out");
        if (!string.IsNullOrWhiteSpace(treePath) && !Has("--filter-name") && !Has("--filter-id") && !Has("--filter-type"))
        {
            treePath = Path.GetFullPath(treePath);
            Directory.CreateDirectory(Path.GetDirectoryName(treePath)!);
            await File.WriteAllTextAsync(treePath, JsonSerializer.Serialize(inspection.Elements, JsonOptions), ct);
            inspection.TreeNodeFile = treePath;
        }
        InspectionElements(inspection);
        if (Has("--json"))
        {
            Console.WriteLine(JsonSerializer.Serialize(inspection, JsonOptions));
            return 0;
        }
        Console.WriteLine($"window hwnd={window.Handle} pid={window.ProcessId} process={window.ProcessName}");
        Console.WriteLine($"title={window.Title}");
        Console.WriteLine($"client={window.ClientWidth}x{window.ClientHeight} dpi={window.Dpi} foreground={window.Foreground}");
        Console.WriteLine($"screenshot={inspection.Screenshot}");
        if (inspection.TreeNodeFile is not null) Console.WriteLine($"tree={inspection.TreeNodeFile}");
        foreach (var warning in inspection.Warnings) Console.WriteLine($"warning={warning}");
        PrintElements(inspection.Elements);
        PrintOcr(inspection.Ocr);
        return 0;
    }

    private async Task<int> TreeAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var elements = FilterElements(await _runtime.Native.DumpUiaAsync(window.Handle, ct,
            Value("--type"), Int("--max") ?? 900));
        if (Has("--json"))
        {
            Console.WriteLine(JsonSerializer.Serialize(elements, JsonOptions));
            return 0;
        }
        Console.WriteLine($"hwnd={window.Handle} title={window.Title} elements={elements.Count}");
        PrintElements(elements);
        return 0;
    }

    private async Task<int> ScreenshotAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var outPath = Value("--out") ?? $"gui-{SafeName(window.ProcessName)}-{DateTime.Now:HHmmss}.png";
        string path;
        if (Has("--screen"))
        {
            path = Path.GetFullPath(outPath);
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            await _runtime.Native.CaptureScreenAsync(window.Handle, path, ct);
        }
        else
        {
            path = await _runtime.Gui.CaptureAsync(window, outPath, ct);
        }
        if (Has("--json"))
            Console.WriteLine(JsonSerializer.Serialize(new { window, screenshot = path }, JsonOptions));
        else Console.WriteLine(path);
        return 0;
    }

    private async Task<int> ClickAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        if (Has("--x") || Has("--y"))
        {
            var x = Double("--x");
            var y = Double("--y");
            if (x is < 0 or > 1 || y is < 0 or > 1)
                throw new ArgumentException("--x and --y must be normalized values from 0 to 1.");
            var result = await _runtime.Gui.ClickNormalizedAsync(window, x, y, Has("--foreground"), ct);
            if (Has("--json"))
                Console.WriteLine(JsonSerializer.Serialize(new { clicked = true, window.Handle, x, y, native = result }, JsonOptions));
            else Console.WriteLine($"clicked hwnd={window.Handle} normalized={x:0.###},{y:0.###}");
            return 0;
        }
        var element = await _runtime.Gui.ClickElementAsync(window, Value("--name"), Value("--id"),
            Value("--type"), Int("--index"), Has("--foreground"), ct);
        if (element is null)
        {
            Console.Error.WriteLine("No matching UIA element was clicked.");
            return 2;
        }
        Console.WriteLine(Has("--json")
            ? JsonSerializer.Serialize(element, JsonOptions)
            : $"clicked index={element.Index} type={element.ControlType} id={element.AutomationId} name={element.Name}");
        return 0;
    }

    private async Task<int> InputAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var text = RequiredValue("--text");
        await RuntimeInputAsync(window, text, Has("--enter"), ct);
        if (Has("--json"))
            Console.WriteLine(JsonSerializer.Serialize(new { typed = true, window = window.Handle, characters = text.Length }, JsonOptions));
        else Console.WriteLine($"typed {text.Length} characters into hwnd={window.Handle}");
        return 0;
    }

    private async Task<int> CommandAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var text = Value("--text") ?? Value("--command") ?? RequiredValue("--expr");
        await RuntimeInputAsync(window, text, pressEnter: !Has("--no-enter"), ct);
        Console.WriteLine($"command sent to hwnd={window.Handle}: {text}");
        return 0;
    }

    private async Task<int> SkillAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var expression = Value("--expr");
        var file = Value("--file");
        if (expression is null && file is not null)
            expression = await File.ReadAllTextAsync(Path.GetFullPath(file), ct);
        if (string.IsNullOrWhiteSpace(expression))
            throw new ArgumentException("Use --expr <skill> or --file <script.il>.");

        var text = expression.Trim();
        if (!Has("--raw") && !text.StartsWith("skill ", StringComparison.OrdinalIgnoreCase))
            text = "skill " + text;
        await RuntimeInputAsync(window, text, pressEnter: !Has("--no-enter"), ct);
        Console.WriteLine($"SKILL sent to hwnd={window.Handle}: {text}");
        return 0;
    }

    private async Task<int> KeyAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var name = RequiredValue("--key");
        var (modifier, vk) = ParseChord(name);
        await _runtime.Gui.PressKeyAsync(window, vk, modifier, ct);
        Console.WriteLine($"pressed key={name} modifier={modifier} vk={vk} hwnd={window.Handle}");
        return 0;
    }

    private async Task<int> MenuAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var name = Value("--name") ?? RequiredValue("--menu");
        var explicitKey = Value("--key-char");
        var keyChar = explicitKey is { Length: > 0 }
            ? explicitKey[0]
            : name.FirstOrDefault(char.IsLetterOrDigit);
        if (keyChar == '\0') throw new ArgumentException("Could not derive a menu mnemonic.");
        await _runtime.Gui.PressKeyAsync(window, VirtualKey(keyChar.ToString()), 18, ct);
        Console.WriteLine($"opened menu={name} via Alt+{char.ToUpperInvariant(keyChar)} hwnd={window.Handle}");
        return 0;
    }

    private async Task<int> OcrAsync(CancellationToken ct)
    {
        var image = Value("--image");
        var matches = image is not null
            ? await _runtime.Gui.Vision.RecognizeImageTextAsync(Path.GetFullPath(image), Roi(), ct)
            : await _runtime.Gui.ReadTextAsync(await ResolveAsync(ct), Roi(), ct);
        var pattern = Value("--text");
        if (!string.IsNullOrWhiteSpace(pattern))
            matches = matches.Where(x => System.Text.RegularExpressions.Regex.IsMatch(
                x.Text, pattern, System.Text.RegularExpressions.RegexOptions.IgnoreCase)).ToList();
        if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(matches, JsonOptions));
        else PrintOcr(matches);
        return 0;
    }

    private async Task<int> FindImageAsync(CancellationToken ct, bool click)
    {
        var window = await ResolveAsync(ct);
        var template = RequiredValue("--template");
        var mode = Value("--mode") ?? "feature";
        var threshold = Double("--threshold", 0.75);
        GuiVisualMatch? match;
        if (click)
            match = await _runtime.Gui.ClickImageAsync(window, template, mode, threshold, Roi(), ct);
        else
            match = await _runtime.Gui.FindImageAsync(window, template, mode, threshold, Roi(), ct);
        if (match is null)
        {
            Console.Error.WriteLine("Visual template was not found.");
            return 2;
        }
        Console.WriteLine(Has("--json")
            ? JsonSerializer.Serialize(match, JsonOptions)
            : $"match kind={match.Kind} score={(match.Score > 0 ? match.Score.ToString("0.###") : "n/a")} " +
              $"box={match.X},{match.Y},{match.Width},{match.Height}");
        return 0;
    }

    private async Task<int> ClickTextAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var match = await _runtime.Gui.ClickTextAsync(window, RequiredValue("--text"), Roi(), ct);
        if (match is null)
        {
            Console.Error.WriteLine("OCR text was not found.");
            return 2;
        }
        Console.WriteLine(Has("--json")
            ? JsonSerializer.Serialize(match, JsonOptions)
            : $"clicked OCR text={match.Text} box={match.X},{match.Y},{match.Width},{match.Height}");
        return 0;
    }

    private async Task<int> SelectProductAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var item = Value("--item") ?? "Router";
        var highest = !Has("--exact");
        var selected = await _runtime.Native.SelectProductAsync(window.Handle, item,
            Has("--foreground"), highest, ct);
        if (selected is null)
        {
            Console.Error.WriteLine("No matching product was selected.");
            return 2;
        }
        Console.WriteLine($"selected product={selected.Name} hwnd={window.Handle}");
        return 0;
    }

    private async Task<int> FocusAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        await _runtime.Native.FocusWindowAsync(window.Handle, ct);
        Console.WriteLine($"focused hwnd={window.Handle} title={window.Title}");
        return 0;
    }

    private async Task<int> CloseAsync(CancellationToken ct)
    {
        var window = await ResolveAsync(ct);
        var closed = await _runtime.Native.CloseWindowAsync(window.Handle, ct);
        Console.WriteLine(closed ? $"closed hwnd={window.Handle}" : $"close requested hwnd={window.Handle}");
        return closed ? 0 : 2;
    }

    private async Task<int> ShellAsync(CancellationToken ct)
    {
        _session ??= new GuiSession();
        _session.Target = Value("--target") ?? Value("--process") ?? Value("--title") ?? _session.Target;
        Console.WriteLine("Cadence GUI shell. Commands: windows, inspect, tree, screenshot, click, input, command, skill, ocr, click-text, click-image, target, quit");
        Console.WriteLine($"target={_session.Target ?? "auto"}");
        while (!ct.IsCancellationRequested)
        {
            Console.Write("cadence-gui> ");
            var line = Console.ReadLine();
            if (line is null || line.Equals("quit", StringComparison.OrdinalIgnoreCase)
                || line.Equals("exit", StringComparison.OrdinalIgnoreCase)) break;
            if (string.IsNullOrWhiteSpace(line)) continue;
            var tokens = Tokenize(line);
            if (tokens.Count == 0) continue;
            if (tokens[0].Equals("target", StringComparison.OrdinalIgnoreCase))
            {
                _session.Target = tokens.Count > 1 ? tokens[1] : null;
                Console.WriteLine($"target={_session.Target ?? "auto"}");
                continue;
            }
            if (tokens[0].Equals("help", StringComparison.OrdinalIgnoreCase))
            {
                PrintShellHelp();
                continue;
            }
            var command = tokens[0].Equals("open", StringComparison.OrdinalIgnoreCase) ? "inspect" : tokens[0];
            var shellArgs = new[] { "gui", command }.Concat(tokens.Skip(1)).ToList();
            shellArgs.AddRange(SelectorArguments());
            var nested = new GuiCommands(_runtime, shellArgs.ToArray()) { _session = _session };
            await nested.RunAsync(ct);
        }
        return 0;
    }

    private IEnumerable<string> SelectorArguments()
    {
        foreach (var name in new[] { "--target", "--process", "--title", "--hwnd" })
        {
            var value = Value(name);
            if (value is not null)
            {
                yield return name;
                yield return value;
            }
        }
        if (Value("--target") is null && _session?.Target is { Length: > 0 } target)
        {
            yield return "--target";
            yield return target;
        }
    }

    private async Task RuntimeInputAsync(NativeWindowInfo window, string text, bool pressEnter,
        CancellationToken ct)
    {
        if (Has("--x") || Has("--y"))
        {
            var x = Double("--x");
            var y = Double("--y");
            if (x is < 0 or > 1 || y is < 0 or > 1)
                throw new ArgumentException("--x and --y must be normalized values from 0 to 1.");
            await _runtime.Gui.ClickNormalizedAsync(window, x, y, foreground: true, ct);
            await Task.Delay(150, ct);
        }
        await _runtime.Gui.InputTextAsync(window, text,
            Value("--focus-name"), Value("--focus-id"), Value("--focus-type"),
            Int("--focus-index"), pressEnter, !Has("--background"), ct,
            Value("--focus-path"), Has("--focus-editable") ? true : null,
            Value("--focus-after-id"));
    }

    private async Task<NativeWindowInfo> ResolveAsync(CancellationToken ct)
    {
        var window = await _runtime.Gui.ResolveWindowAsync(
            Value("--target") ?? _session?.Target,
            Value("--process"),
            Value("--title"),
            Long("--hwnd"),
            ct);
        _session ??= new GuiSession();
        _session.LastWindow = window;
        return window;
    }

    private List<NativeUiaElement> FilterElements(List<NativeUiaElement> elements)
    {
        var name = Value("--filter-name") ?? Value("--name");
        var id = Value("--filter-id") ?? Value("--id");
        var type = Value("--filter-type") ?? Value("--type");
        return GuiAutomationService.FindElements(elements, name, id, type);
    }

    private void InspectionElements(GuiInspection inspection)
    {
        if (Has("--filter-name") || Has("--filter-id") || Has("--filter-type"))
            inspection.Elements = FilterElements(inspection.Elements);
    }

    private static void PrintElements(IEnumerable<NativeUiaElement> elements)
    {
        foreach (var e in elements)
        {
            var flags = new List<string>();
            if (e.Focused) flags.Add("focus");
            if (e.Invokable) flags.Add("invoke");
            if (e.Editable) flags.Add("edit");
            if (e.Selected) flags.Add("selected");
            if (e.Offscreen) flags.Add("offscreen");
            Console.WriteLine(
                $"[{e.Index,3}] d={e.Depth,2} {e.ControlType,-12} " +
                $"box={e.X},{e.Y},{e.Width},{e.Height} id={Quote(e.AutomationId)} " +
                $"name={Quote(e.Name)} value={Quote(e.Value)} flags={string.Join(",", flags)}");
        }
    }

    private static void PrintOcr(IEnumerable<GuiTextMatch> matches)
    {
        foreach (var match in matches)
            Console.WriteLine($"OCR score={match.Score:0.###} box={match.X},{match.Y},{match.Width},{match.Height} text={Quote(match.Text)}");
    }

    private int[]? Roi()
    {
        var text = Value("--roi");
        if (string.IsNullOrWhiteSpace(text)) return null;
        var values = text.Split(',', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries)
            .Select(x => int.Parse(x)).ToArray();
        if (values.Length != 4) throw new ArgumentException("--roi must be x,y,width,height.");
        return values;
    }

    private string? Value(string name)
    {
        var index = Array.IndexOf(_args, name);
        return index >= 0 && index + 1 < _args.Length ? _args[index + 1] : null;
    }

    private string RequiredValue(string name) =>
        Value(name) ?? throw new ArgumentException($"Missing {name}.");

    private bool Has(string name) => _args.Contains(name, StringComparer.OrdinalIgnoreCase);

    private int? Int(string name) => int.TryParse(Value(name), out var value) ? value : null;
    private long? Long(string name) => long.TryParse(Value(name), out var value) ? value : null;

    private double Double(string name, double? fallback = null)
    {
        var value = Value(name);
        if (value is null && fallback is not null) return fallback.Value;
        return double.TryParse(value, System.Globalization.NumberStyles.Float,
            System.Globalization.CultureInfo.InvariantCulture, out var number)
            ? number
            : throw new ArgumentException($"Missing or invalid {name}.");
    }

    private static int VirtualKey(string key) => key.ToUpperInvariant() switch
    {
        "ENTER" or "RETURN" => 13,
        "TAB" => 9,
        "ESC" or "ESCAPE" => 27,
        "SPACE" => 32,
        "BACKSPACE" => 8,
        "DELETE" => 46,
        "UP" => 38,
        "DOWN" => 40,
        "LEFT" => 37,
        "RIGHT" => 39,
        "HOME" => 36,
        "END" => 35,
        _ when int.TryParse(key, out var code) => code,
        _ when key.Length == 1 => char.ToUpperInvariant(key[0]),
        _ when key.StartsWith('F') && int.TryParse(key[1..], out var f) && f is >= 1 and <= 24 => 111 + f,
        _ => throw new ArgumentException($"Unsupported key: {key}")
    };

    private static (int Modifier, int Key) ParseChord(string chord)
    {
        var parts = chord.Split('+', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries);
        if (parts.Length == 1) return (0, VirtualKey(parts[0]));
        var modifier = 0;
        foreach (var part in parts[..^1])
        {
            modifier |= part.ToUpperInvariant() switch
            {
                "ALT" or "ALT_L" => 18,
                "CTRL" or "CONTROL" or "CONTROL_L" => 17,
                "SHIFT" or "SHIFT_L" => 16,
                _ => throw new ArgumentException($"Unsupported modifier: {part}")
            };
        }
        // The native helper currently accepts one modifier. Reject ambiguous combinations
        // rather than silently sending the wrong shortcut.
        if (modifier is not (16 or 17 or 18))
            throw new ArgumentException("Use exactly one of Alt, Ctrl, or Shift in a chord.");
        return (modifier, VirtualKey(parts[^1]));
    }

    private static List<string> Tokenize(string line)
    {
        var result = new List<string>();
        var current = new StringBuilder();
        char quote = '\0';
        for (var i = 0; i < line.Length; i++)
        {
            var ch = line[i];
            if (quote != '\0')
            {
                if (ch == quote) quote = '\0';
                else if (ch == '\\' && i + 1 < line.Length) current.Append(line[++i]);
                else current.Append(ch);
            }
            else if (ch is '"' or '\'') quote = ch;
            else if (char.IsWhiteSpace(ch))
            {
                if (current.Length > 0) { result.Add(current.ToString()); current.Clear(); }
            }
            else current.Append(ch);
        }
        if (current.Length > 0) result.Add(current.ToString());
        return result;
    }

    private static string SafeName(string value) =>
        string.Concat(value.Select(c => char.IsLetterOrDigit(c) || c is '-' or '_' ? c : '_'));

    private static string Quote(string value) => $"\"{value.Replace("\"", "\\\"")}\"";

    private static int Unknown(string command)
    {
        Console.Error.WriteLine($"Unknown GUI command: {command}");
        PrintShellHelp();
        return 2;
    }

    private static void PrintShellHelp() => Console.WriteLine("""
  windows [--filter regex]
  inspect [--out png] [--ocr] [--json]
  tree [--name regex] [--id regex] [--type regex]
  screenshot [--out png] [--screen]
  click --name regex | --id regex | --index n | --x 0.5 --y 0.5
  input --text "text" [--focus-name regex] [--focus-after-id id] [--enter]
  command --text "..." [--enter] [--no-enter]
  tcl --text "puts hello" [--x 0.5 --y 0.7]
  skill --expr "axlDBGetDesign()->name" [--raw]
  menu --name File [--key-char f]
  key --key Enter|Tab|Escape|F1|...
  ocr [--text regex] [--roi x,y,w,h]
  find-image --template png [--mode feature|template] [--threshold 0.75]
  click-image --template png
  click-text --text regex
  select-product [--item regex] [--exact]
  focus | close
  target orcadx|capture|allegro|router|auto
""");

    private static void PrintHelp()
    {
        Console.WriteLine("""
Cadence GUI control
  cadence-auto gui windows [--filter regex] [--json]
  cadence-auto gui inspect [--target orcadx|capture|allegro] [--out screenshot.png] [--ocr] [--json]
  cadence-auto gui tree [--name regex] [--id regex] [--type regex] [--json]
  cadence-auto gui screenshot [--out screenshot.png] [--screen]
  cadence-auto gui click (--name regex | --id regex | --index n | --x 0.5 --y 0.5)
  cadence-auto gui input --text "text" [--focus-name regex] [--enter]
  cadence-auto gui command --text "..." [--focus-name regex]
  cadence-auto gui skill --expr "axlDBGetDesign()->name" [--raw]
  cadence-auto gui menu --name File
  cadence-auto gui key --key Enter|Tab|Escape|F1|...
  cadence-auto gui ocr [--image screenshot.png] [--text regex] [--roi x,y,w,h]
  cadence-auto gui find-image --template controls\ok.png [--mode feature|template]
  cadence-auto gui click-image --template controls\ok.png
  cadence-auto gui click-text --text "OK|确定"
  cadence-auto gui shell [--target orcadx|capture|allegro]

Selectors: --target orcadx|capture|allegro|router, or --process / --title / --hwnd.
""");
    }

    private sealed class GuiSession
    {
        public string? Target { get; set; }
        public NativeWindowInfo? LastWindow { get; set; }
    }
}
