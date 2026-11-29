using System.Diagnostics;
using System.Text.Json;
using CadenceAuto.Core;
using CadenceAuto.Cli;
using CadenceAuto.Core.Models;
using CadenceAuto.Core.Services;

var cli = new CliApp(args);
return await cli.RunAsync();

internal sealed class CliApp
{
    private readonly string[] _args;
    private readonly CadenceAutoRuntime _runtime;
    private readonly StateStore _stateStore;
    private readonly CliState _state;
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true,
        Converters = { new System.Text.Json.Serialization.JsonStringEnumConverter() }
    };

    public CliApp(string[] args)
    {
        _args = NormalizeArgs(args);
        _stateStore = new StateStore();
        var builtin = Path.Combine(AppContext.BaseDirectory, "profiles");
        if (!Directory.Exists(builtin)) builtin = Path.Combine(Environment.CurrentDirectory, "profiles");
        var builtinRouters = Path.Combine(AppContext.BaseDirectory, "routers");
        if (!Directory.Exists(builtinRouters)) builtinRouters = Path.Combine(Environment.CurrentDirectory, "routers");
        var builtinPlugins = Path.Combine(AppContext.BaseDirectory, "plugins");
        if (!Directory.Exists(builtinPlugins)) builtinPlugins = Path.Combine(Environment.CurrentDirectory, "plugins");
        _stateStore.EnsureBuiltinWorkflows(builtin);
        _stateStore.EnsureBuiltinRouters(builtinRouters);
        _stateStore.EnsureBuiltinPlugins(builtinPlugins);
        _state = _stateStore.Load();
        _runtime = CadenceAutoRuntime.Create(
            _stateStore.WorkflowsRoot,
            Environment.GetEnvironmentVariable("CADENCE_AGENT_PATH"),
            _stateStore.RoutersRoot,
            _stateStore.PluginsRoot);
        if (string.IsNullOrWhiteSpace(_state.SelectedWorkflowUid) &&
            !string.IsNullOrWhiteSpace(_state.SelectedWorkflow))
        {
            try
            {
                var selected = _runtime.Store.Load(_state.SelectedWorkflow);
                _state.SelectedWorkflow = selected.Id;
                _state.SelectedWorkflowUid = selected.Uid;
                _stateStore.Save(_state);
            }
            catch (FileNotFoundException) { }
        }
    }

    private static string[] NormalizeArgs(string[] args)
    {
        var known = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
        {
            "file","workflow","config","exec","profile","run",
            "add","del","delete","view","list","clear","open","create",
            "step","modify","set","get","reset","select",
            "router","r","wf","f","x","stage","plan","report","compare","gui","product","capabilities"
            ,"plugin","plugins","location","warnings","bind"
        };
        return args.Select(a => a.StartsWith('-')
                                && !a.StartsWith("--")
                                && known.Contains(a.TrimStart('-'))
            ? a.TrimStart('-')
            : a).ToArray();
    }

    public async Task<int> RunAsync()
    {
        if (_args.Length == 0)
            return await InteractiveAsync();
        if (_args[0] is "-h" or "--help" or "help")
        {
            PrintHelp();
            return 0;
        }
        try
        {
            return _args[0] switch
            {
                "shell" => await InteractiveAsync(),
                "doctor" => await DoctorAsync(),
                "file" => FileCommand(),
                "workflow" => await WorkflowCommandAsync(),
                "router" or "r" => await RouterCommandAsync(),
                "plugin" or "plugins" => PluginCommand(),
                "wf" => await WorkflowCommandAsync(),
                "f" => FileCommand(),
                "x" => await ExecCommandAsync(),
                "create" => CreateWorkflowTopLevel(),
                "config" => ConfigCommand(),
                "exec" => await ExecCommandAsync(),
                "profile" => await ProfileAsync(),
                "run" => await RunProfileAsync(),
                "coverage" => Coverage(),
                "gui" => await GuiCommandAsync(),
                _ => Unknown()
            };
        }
        catch (WorkflowValidationException ex)
        {
            foreach (var issue in ex.Issues)
                WriteValidationIssue(issue, ignored: false);
            if (ex.Issues.Any(x => x.Severity == "warning"))
                Console.WriteLine(
                    "Use --ignore-warning <CODE> or config set ignoreWarnings <CODE,...> to bypass warnings.");
            if (Has("--json"))
                Console.WriteLine(JsonSerializer.Serialize(new
                {
                    status = "validation-failed",
                    issues = ex.Issues
                }, JsonOptions));
            return 10;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"ERROR: {ex.GetBaseException().Message}");
            if (Has("--json"))
                Console.WriteLine(JsonSerializer.Serialize(new { status = "error", message = ex.GetBaseException().Message }, JsonOptions));
            return 10;
        }
    }

    private async Task<int> InteractiveAsync()
    {
        Console.WriteLine("Cadence Auto interactive CLI");
        Console.WriteLine("Enter commands without the `cadence-auto` prefix. Type `help` or `exit`.");
        while (true)
        {
            Console.Write("cadence-auto> ");
            var line = Console.ReadLine();
            if (line is null) break;
            line = line.Trim();
            if (line.Length == 0) continue;
            if (line.StartsWith("cadence-auto>", StringComparison.OrdinalIgnoreCase))
                line = line["cadence-auto>".Length..].TrimStart();
            if (line.Length == 0) continue;
            var tokens = TokenizeCommandLine(line);
            if (tokens.Count == 0) continue;

            var command = tokens[0];
            if (command.Equals("cadence-auto", StringComparison.OrdinalIgnoreCase)
                || command.Equals("cadence-auto.cmd", StringComparison.OrdinalIgnoreCase))
            {
                tokens.RemoveAt(0);
                if (tokens.Count == 0) continue;
                command = tokens[0];
            }

            if (command is "exit" or "quit") break;
            if (command is "help" or "-h" or "--help")
            {
                PrintHelp();
                continue;
            }
            if (command.Equals("pwd", StringComparison.OrdinalIgnoreCase))
            {
                Console.WriteLine(Environment.CurrentDirectory);
                continue;
            }
            if (command.Equals("cd", StringComparison.OrdinalIgnoreCase))
            {
                if (tokens.Count < 2)
                {
                    Console.Error.WriteLine("Usage: cd <directory>");
                    continue;
                }
                var path = Environment.ExpandEnvironmentVariables(tokens[1]);
                if (!Path.IsPathRooted(path)) path = Path.Combine(Environment.CurrentDirectory, path);
                path = Path.GetFullPath(path);
                if (!Directory.Exists(path))
                {
                    Console.Error.WriteLine($"Directory not found: {path}");
                    continue;
                }
                Environment.CurrentDirectory = path;
                continue;
            }
            if (command.Equals("cls", StringComparison.OrdinalIgnoreCase)
                || command.Equals("clear", StringComparison.OrdinalIgnoreCase))
            {
                Console.Clear();
                continue;
            }

            try
            {
                var nested = new CliApp(tokens.ToArray());
                var code = await nested.RunAsync();
                if (code != 0) Console.Error.WriteLine($"(command exited with code {code})");
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"ERROR: {ex.GetBaseException().Message}");
            }
        }
        Console.WriteLine("Bye.");
        return 0;
    }

    private static List<string> TokenizeCommandLine(string line)
    {
        var result = new List<string>();
        var current = new System.Text.StringBuilder();
        char quote = '\0';
        for (var i = 0; i < line.Length; i++)
        {
            var ch = line[i];
            if (quote != '\0')
            {
                if (ch == quote) quote = '\0';
                else if (ch == '\\' && i + 1 < line.Length
                         && line[i + 1] is '"' or '\'' or '\\')
                    current.Append(line[++i]);
                else current.Append(ch);
            }
            else if (ch is '"' or '\'') quote = ch;
            else if (char.IsWhiteSpace(ch))
            {
                if (current.Length == 0) continue;
                result.Add(current.ToString());
                current.Clear();
            }
            else current.Append(ch);
        }
        if (current.Length > 0) result.Add(current.ToString());
        return result;
    }

    private async Task<int> DoctorAsync()
    {
        var report = await _runtime.Doctor.RunAsync();
        if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(report, JsonOptions));
        else
        {
            Console.WriteLine("Cadence Autopilot doctor");
            foreach (var item in report.Items)
                Console.WriteLine($"  [{item.Status}] {item.Name}: {item.Detail}");
            Console.WriteLine(report.Ok ? "OK" : "ISSUES FOUND");
        }
        return report.Ok ? 0 : 4;
    }

    private int FileCommand()
    {
        if (_args.Length < 2) { PrintHelp(); return 2; }
        switch (_args[1])
        {
            case "add":
                AddFiles(_args.Skip(2));
                return 0;
            case "del":
            case "delete":
                DeleteFiles(_args.Skip(2));
                return 0;
            case "view":
            case "list":
                ViewFiles();
                return 0;
            case "clear":
                _state.Files.Clear();
                Persist();
                Console.WriteLine("file list cleared");
                return 0;
            case "open":
                return PickFiles();
            default:
                return Unknown();
        }
    }

    private void AddFiles(IEnumerable<string> rawPaths)
    {
        var added = 0;
        foreach (var raw in rawPaths)
        {
            foreach (var path in ExpandPath(raw))
            {
                var full = Path.GetFullPath(path);
                if (!File.Exists(full)) { Console.Error.WriteLine($"skip missing: {raw}"); continue; }
                if (_state.Files.Contains(full, StringComparer.OrdinalIgnoreCase)) continue;
                _state.Files.Add(full);
                added++;
            }
        }
        Persist();
        Console.WriteLine($"added={added} selected={_state.Files.Count}");
    }

    private void DeleteFiles(IEnumerable<string> rawPaths)
    {
        var remove = new HashSet<int>();
        foreach (var raw in rawPaths)
        {
            if (int.TryParse(raw, out var idx)) { remove.Add(idx - 1); continue; }
            var full = Path.GetFullPath(raw);
            var i = _state.Files.FindIndex(x => string.Equals(x, full, StringComparison.OrdinalIgnoreCase));
            if (i >= 0) remove.Add(i);
        }
        for (var i = _state.Files.Count - 1; i >= 0; i--)
            if (remove.Contains(i)) _state.Files.RemoveAt(i);
        Persist();
        Console.WriteLine($"selected={_state.Files.Count}");
    }

    private void ViewFiles()
    {
        if (_state.Files.Count == 0) { Console.WriteLine("(empty)"); return; }
        for (var i = 0; i < _state.Files.Count; i++)
        {
            var path = _state.Files[i];
            var info = new FileInfo(path);
            Console.WriteLine($"{i + 1,3}  {(info.Exists ? "ok" : "missing"),-7}  {info.Length,12}  {path}");
        }
    }

    private static IEnumerable<string> ExpandPath(string raw)
    {
        if (raw.IndexOfAny(['*', '?']) >= 0)
        {
            var dir = Path.GetDirectoryName(raw);
            if (string.IsNullOrWhiteSpace(dir)) dir = Environment.CurrentDirectory;
            var pattern = Path.GetFileName(raw);
            return Directory.Exists(dir) ? Directory.EnumerateFiles(dir, pattern) : [];
        }
        if (Directory.Exists(raw))
        {
            return Directory.EnumerateFiles(raw, "*", SearchOption.TopDirectoryOnly)
                .Where(x => new[] { ".brd", ".dsn", ".mcm", ".sip" }.Contains(Path.GetExtension(x), StringComparer.OrdinalIgnoreCase));
        }
        return [raw];
    }

    private int PickFiles()
    {
        const string script = "Add-Type -AssemblyName System.Windows.Forms; $d=New-Object System.Windows.Forms.OpenFileDialog; $d.Multiselect=$true; $d.Filter='Cadence|*.brd;*.dsn;*.mcm;*.sip|All files|*.*'; if($d.ShowDialog() -eq 'OK'){ $d.FileNames | ForEach-Object { [Console]::Out.WriteLine($_) } }";
        var psi = new ProcessStartInfo("powershell.exe")
        {
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true
        };
        psi.ArgumentList.Add("-NoProfile");
        psi.ArgumentList.Add("-STA");
        psi.ArgumentList.Add("-Command");
        psi.ArgumentList.Add(script);
        using var p = Process.Start(psi) ?? throw new InvalidOperationException("Failed to open file picker.");
        var lines = p.StandardOutput.ReadToEnd().Split(['\r', '\n'], StringSplitOptions.RemoveEmptyEntries);
        p.WaitForExit();
        AddFiles(lines);
        return 0;
    }

    private async Task<int> WorkflowCommandAsync()
    {
        if (_args.Length < 2) { PrintHelp(); return 2; }
        switch (_args[1])
        {
            case "list":
                foreach (var p in _runtime.Store.List())
                    Console.WriteLine(
                        $"{p.Id}\t{p.Name}\tsteps={p.Steps.Count}\t" +
                        $"routers={p.Steps.Count(x => x.Kind.Equals("router", StringComparison.OrdinalIgnoreCase))}");
                return 0;
            case "view":
                return RenderWorkflow(
                    _args.Length > 2 && _args[2] != "warnings" ? _args[2] : SelectedWorkflowReference(),
                    _args.Contains("warnings", StringComparer.OrdinalIgnoreCase) || Has("--warnings"));
            case "warnings":
                return ViewWorkflowWarnings(_args.Length > 2 ? _args[2] : SelectedWorkflowReference());
            case "add":
            case "create":
                return CreateWorkflow();
            case "open":
            {
                var target = _args.Length > 2 && !_args[2].StartsWith("--")
                    ? _args[2]
                    : SelectedWorkflowReference();
                if (string.IsNullOrWhiteSpace(target))
                {
                    Console.Error.WriteLine("No workflow selected. Use `workflow open <id>`.");
                    return 2;
                }
                return await OpenWorkflowAsync(target);
            }
            case "rename":
                return RenameWorkflow(Required(2, "workflow id or uid"));
            case "del":
            case "delete":
                return DeleteWorkflow();
            case "step":
                return await WorkflowStepCommandAsync();
            case "location":
                return WorkflowLocationCommand();
            case "ignore-warning":
                return WorkflowIgnoreWarning(add: true);
            case "unignore-warning":
                return WorkflowIgnoreWarning(add: false);
            case "select":
                var selected = _runtime.Store.Load(Required(2, "workflow id or uid"));
                _state.SelectedWorkflow = selected.Id;
                _state.SelectedWorkflowUid = selected.Uid;
                Persist();
                Console.WriteLine($"selected workflow={_state.SelectedWorkflow}");
                return 0;
            default:
                return Unknown();
        }
    }

    private int ViewWorkflow(string? id)
    {
        return RenderWorkflow(id, warningsOnly: false);
    }

    private int ViewWorkflowWarnings(string? id)
    {
        return RenderWorkflow(id, warningsOnly: true);
    }

    private int RenderWorkflow(string? id, bool warningsOnly)
    {
        if (string.IsNullOrWhiteSpace(id))
        {
            Console.Error.WriteLine("No workflow selected.");
            return 2;
        }
        var path = _runtime.Store.ResolvePath(id);
        var p = _runtime.Store.Load(id);
        if (!warningsOnly)
        {
            Console.WriteLine($"{p.Id}\t{p.Name}\t{p.Version}");
            if (p.Locations.Count > 0)
            {
                Console.WriteLine("Locations:");
                foreach (var location in p.Locations.OrderBy(x => x.Key, StringComparer.Ordinal))
                    Console.WriteLine($"  {location.Key} = {location.Value}");
            }
            for (var i = 0; i < p.Steps.Count; i++)
            {
                var s = p.Steps[i];
                var args = s.Args.Count > 0 ? string.Join(" ", s.Args) : "";
                var paramsText = s.NativeArgs.Count > 0 ? string.Join(" ", s.NativeArgs.Select(x => $"{x.Key}={x.Value}")) : "";
                var configDisplay = ResolvePluginConfigDisplay(s);
                var plugin = string.IsNullOrWhiteSpace(s.Plugin) ? "" : $"plugin={s.Plugin}\tconfig={configDisplay}\t";
                var router = string.IsNullOrWhiteSpace(s.RouterId) ? "" : $"router={s.RouterId}\t";
                var bindings = s.Bindings.Count > 0
                    ? string.Join(" ", s.Bindings.Select(x => $"{x.Key}<-{x.Value}"))
                    : "";
                Console.WriteLine(
                    $"{i + 1,3}. {s.Id}\t{s.Name}\tkind={s.Kind}\t{plugin}{router}tool={s.Tool}\t" +
                    $"args={args}\tparams={paramsText}\tbind={bindings}\tenabled={s.Enabled}");
            }
        }

        var input = Value("--input")
                    ?? (_state.Files.FirstOrDefault(x => File.Exists(x)));
        var workflowDir = Path.GetDirectoryName(path)!;
        var previewRun = Path.Combine(Path.GetTempPath(), "CadenceAuto", "preview", p.Id);
        var validation = _runtime.WorkflowValidator.Validate(
            p,
            _runtime.Plugins,
            _runtime.Routers,
            workflowDir,
            input,
            previewRun,
            "preview",
            LocationOverrides());
        var routerIds = _runtime.Routers.List()
            .Select(x => x.Id)
            .ToHashSet(StringComparer.OrdinalIgnoreCase);
        var structural = _runtime.Validator.Validate(p, workflowDir, routerIds);
        var issues = structural.Issues.Concat(validation.Issues).ToList();
        var ignored = IgnoredWarnings();
        ignored.UnionWith(p.Validation.IgnoreWarnings);
        Console.WriteLine("Resolved paths:");
        if (string.IsNullOrWhiteSpace(input))
            Console.WriteLine("  INPUT = <runtime: select an input file>");
        foreach (var location in validation.ResolvedLocations.OrderBy(x => x.Key, StringComparer.Ordinal))
            Console.WriteLine($"  {location.Key} = {location.Value}");
        if (issues.Count == 0)
            Console.WriteLine("Warnings: none");
        else
        {
            Console.WriteLine("Validation:");
            foreach (var issue in issues.OrderBy(x => x.Severity == "error" ? 0 : 1)
                         .ThenBy(x => x.Code, StringComparer.Ordinal))
            {
                WriteValidationIssue(issue, issue.Severity == "warning" && ignored.Contains(issue.Code));
            }
        }
        return issues.Any(x => x.Severity == "error") ? 2 : 0;
    }

    private int WorkflowLocationCommand()
    {
        if (_args.Length < 3) { PrintHelp(); return 2; }
        var action = _args[2];
        if (action is "list" or "view")
        {
            var workflow = _runtime.Store.Load(Required(3, "workflow id"));
            foreach (var location in workflow.Locations.OrderBy(x => x.Key, StringComparer.Ordinal))
                Console.WriteLine($"{location.Key}\t{location.Value}");
            return 0;
        }
        if (action == "set")
        {
            var workflow = _runtime.Store.Load(Required(3, "workflow id"));
            var name = Required(4, "location name");
            var expression = Required(5, "location expression");
            if (name is "INPUT" or "RUN_DIR" or "RUN_ID" or "WORKFLOW_DIR")
            {
                Console.Error.WriteLine($"reserved location variable: {name}");
                return 2;
            }
            workflow.Locations[name] = expression;
            _runtime.Store.Save(workflow);
            Console.WriteLine($"location set: {workflow.Id}.{name}={expression}");
            return 0;
        }
        if (action is "del" or "delete")
        {
            var workflow = _runtime.Store.Load(Required(3, "workflow id"));
            var name = Required(4, "location name");
            workflow.Locations.Remove(name);
            _runtime.Store.Save(workflow);
            Console.WriteLine($"location deleted: {workflow.Id}.{name}");
            return 0;
        }
        return Unknown();
    }

    private int WorkflowIgnoreWarning(bool add)
    {
        var workflow = _runtime.Store.Load(Required(2, "workflow id"));
        var codes = _args.Skip(3)
            .Where(x => !x.StartsWith("--"))
            .SelectMany(x => x.Split([',', ';'], StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
            .ToList();
        if (codes.Count == 0)
        {
            Console.Error.WriteLine("At least one warning code is required.");
            return 2;
        }
        if (add)
        {
            foreach (var code in codes)
                if (!workflow.Validation.IgnoreWarnings.Contains(code, StringComparer.OrdinalIgnoreCase))
                    workflow.Validation.IgnoreWarnings.Add(code);
        }
        else
        {
            workflow.Validation.IgnoreWarnings.RemoveAll(x =>
                codes.Contains(x, StringComparer.OrdinalIgnoreCase));
        }
        _runtime.Store.Save(workflow);
        Console.WriteLine(
            $"workflow {workflow.Id} ignoreWarnings=" +
            string.Join(",", workflow.Validation.IgnoreWarnings));
        return 0;
    }

    private static void WriteValidationIssue(ValidationIssue issue, bool ignored)
    {
        var previous = Console.ForegroundColor;
        if (issue.Severity == "warning")
            Console.ForegroundColor = ConsoleColor.Yellow;
        var prefix = issue.Severity == "error" ? "ERROR E" : "WARNING W";
        Console.WriteLine(
            $"{prefix} {issue.Code}: {issue.Message}" +
            (ignored ? " [ignored]" : ""));
        Console.ForegroundColor = previous;
    }

    private static void WriteRunEvent(RunEvent runEvent)
    {
        var previous = Console.ForegroundColor;
        if (runEvent.Kind.StartsWith("validation-warning", StringComparison.OrdinalIgnoreCase))
            Console.ForegroundColor = ConsoleColor.Yellow;
        var suffix = runEvent.Error is null
            ? ""
            : $" actions={string.Join(",", runEvent.Error.AllowedActions)}";
        Console.WriteLine(
            $"[{runEvent.Kind}] {Path.GetFileName(runEvent.File ?? "")} " +
            $"{runEvent.Step}: {runEvent.Message}{suffix}");
        Console.ForegroundColor = previous;
    }

    private int CreateWorkflow()
    {
        return CreateWorkflowWithId(Required(2, "workflow id"));
    }

    private int CreateWorkflowTopLevel()
    {
        return CreateWorkflowWithId(Required(1, "workflow id"));
    }

    private int CreateWorkflowWithId(string id)
    {
        var name = Value("--name") ?? id;
        var p = new ProfilePackage
        {
            Id = id,
            Name = name,
            Description = "User workflow",
            Defaults = new ProfileDefaults { OutputDirectory = _state.Config.ResultRoot },
            ErrorPolicy = new ErrorPolicy
            {
                Rules =
                [
                    new ErrorRule
                    {
                        Id = "default", Priority = 100, Category = "*", DefaultAction = ErrorActions.PauseForUser,
                        AllowedActions = [ErrorActions.PauseForUser, ErrorActions.SkipFile, ErrorActions.AbortRun]
                    }
                ]
            }
        };
        _runtime.Store.Save(p);
        _state.SelectedWorkflow = id;
        _state.SelectedWorkflowUid = p.Uid;
        Persist();
        Console.WriteLine($"created workflow={id}");
        return 0;
    }

    private async Task<int> OpenWorkflowAsync(string idOrUid)
    {
        var workflow = _runtime.Store.Load(idOrUid);
        _state.SelectedWorkflow = workflow.Id;
        _state.SelectedWorkflowUid = workflow.Uid;
        Persist();
        Console.WriteLine(
            $"Opened workflow '{workflow.Name}' ({workflow.Id})");
        Console.WriteLine("Type `help` for workflow commands, or `close` to exit.");
        return await WorkflowShellAsync(workflow.Uid);
    }

    private async Task<int> WorkflowShellAsync(string workflowUid)
    {
        while (true)
        {
            ProfilePackage workflow;
            try { workflow = _runtime.Store.Load(workflowUid); }
            catch (FileNotFoundException) { Console.Error.WriteLine("Workflow no longer exists."); return 2; }

            Console.Write($"workflow({workflow.Id})> ");
            var line = Console.ReadLine();
            if (line is null) break;
            var tokens = TokenizeCommandLine(line.Trim());
            if (tokens.Count == 0) continue;
            var command = tokens[0].ToLowerInvariant();
            if (command is "exit" or "close" or "quit" or "deactivate") break;
            if (command == "help")
            {
                PrintWorkflowShellHelp();
                continue;
            }

            string[] nestedArgs;
            switch (command)
            {
                case "view":
                    nestedArgs = ["workflow", "view", workflowUid, .. tokens.Skip(1)];
                    break;
                case "warnings":
                    nestedArgs = ["workflow", "warnings", workflowUid, .. tokens.Skip(1)];
                    break;
                case "exec":
                    nestedArgs = ["exec", workflowUid, .. tokens.Skip(1)];
                    break;
                case "location":
                    if (tokens.Count < 2) { PrintWorkflowShellHelp(); continue; }
                    nestedArgs = ["workflow", "location", tokens[1], workflowUid, .. tokens.Skip(2)];
                    break;
                case "step":
                    if (tokens.Count < 2) { PrintWorkflowShellHelp(); continue; }
                    nestedArgs = ["workflow", "step", tokens[1], workflowUid, .. tokens.Skip(2)];
                    break;
                case "ignore-warning":
                case "unignore-warning":
                    nestedArgs = ["workflow", command, workflowUid, .. tokens.Skip(1)];
                    break;
                case "rename":
                    if (tokens.Count < 2) { Console.Error.WriteLine("Usage: rename <new-id> [--name <name>]"); continue; }
                    nestedArgs = ["workflow", "rename", workflowUid, .. tokens.Skip(1)];
                    break;
                case "attach":
                    if (tokens.Count < 2) { Console.Error.WriteLine("Usage: attach <router> [--step <id>]"); continue; }
                    nestedArgs = ["router", "attach", workflowUid, .. tokens.Skip(1)];
                    break;
                case "router":
                case "plugin":
                case "file":
                case "config":
                    nestedArgs = [command, .. tokens.Skip(1)];
                    break;
                default:
                    Console.Error.WriteLine($"Unknown workflow command: {command}");
                    PrintWorkflowShellHelp();
                    continue;
            }

            try
            {
                var nested = new CliApp(nestedArgs);
                var exitCode = await nested.RunAsync();
                if (exitCode != 0) Console.Error.WriteLine($"(command exited with code {exitCode})");
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"ERROR: {ex.GetBaseException().Message}");
            }
        }
        Console.WriteLine("Workflow closed.");
        return 0;
    }

    private static void PrintWorkflowShellHelp() => Console.WriteLine("""
Workflow session commands
  view [warnings]                    View this workflow and resolved locations
  warnings                           Show validation issues only
  location set <NAME> <expression>   Set a location variable
  location list|del [NAME]           List or delete location variables
  step add|modify|del|view ...       Edit workflow steps; workflow id is implicit
  attach <router> [--step <id>]      Attach cadence.router to this workflow
  router ...                         Router management commands
  plugin ...                         Plugin discovery commands
  file ...                           Input file list commands
  exec [options]                     Execute this workflow
  ignore-warning <CODE> [...]        Persist ignored warnings in this workflow
  rename <new-id> [--name <name>]    Rename id/display name without changing uid
  close | deactivate                 Leave the workflow session
""");

    private int DeleteWorkflow()
    {
        var id = Required(2, "workflow id");
        _runtime.Store.Delete(id);
        if (_state.SelectedWorkflow == id || _state.SelectedWorkflowUid == id)
        {
            _state.SelectedWorkflow = null;
            _state.SelectedWorkflowUid = null;
        }
        Persist();
        Console.WriteLine($"deleted workflow={id}");
        return 0;
    }

    private int RenameWorkflow(string idOrUid)
    {
        var workflow = _runtime.Store.Load(idOrUid);
        var newId = _args.Length > 3 && !_args[3].StartsWith("--")
            ? _args[3]
            : workflow.Id;
        var existing = _runtime.Store.List().FirstOrDefault(x =>
            x.Id.Equals(newId, StringComparison.OrdinalIgnoreCase) &&
            !x.Uid.Equals(workflow.Uid, StringComparison.Ordinal));
        if (existing is not null)
        {
            Console.Error.WriteLine($"workflow id already exists: {newId}");
            return 2;
        }
        workflow = _runtime.Store.Rename(
            workflow.Uid, newId, Value("--name") ?? workflow.Name);
        if (_state.SelectedWorkflowUid == workflow.Uid)
            _state.SelectedWorkflow = newId;
        Persist();
        Console.WriteLine($"renamed workflow id={workflow.Id} name={workflow.Name}");
        return 0;
    }

    private async Task<int> WorkflowStepCommandAsync()
    {
        if (_args.Length < 3) { PrintHelp(); return 2; }
        var action = _args[2];
        if (action is "add" or "create")
        {
            var wfId = Required(3, "workflow id");
            var stepId = Required(4, "step id");
            var p = _runtime.Store.Load(wfId);
            if (p.Steps.Any(x => x.Id.Equals(stepId, StringComparison.OrdinalIgnoreCase)))
            {
                Console.Error.WriteLine($"step already exists: {stepId}");
                return 2;
            }
            var parsedStep = ParseStep(stepId);
            if (parsedStep.Kind.Equals("router", StringComparison.OrdinalIgnoreCase))
            {
                if (string.IsNullOrWhiteSpace(parsedStep.RouterId))
                {
                    Console.Error.WriteLine("Router step requires --router <router-id>.");
                    return 2;
                }
                if (!_runtime.Routers.Exists(parsedStep.RouterId))
                {
                    Console.Error.WriteLine($"router not found: {parsedStep.RouterId}");
                    return 2;
                }
            }
            if (parsedStep.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase) &&
                !_runtime.Plugins.Exists(parsedStep.Plugin))
            {
                Console.Error.WriteLine($"plugin not found: {parsedStep.Plugin}");
                return 2;
            }
            p.Steps.Add(parsedStep);
            _runtime.Store.Save(p);
            Console.WriteLine($"step added: {wfId}/{stepId}");
            return 0;
        }
        if (action is "del" or "delete")
        {
            var wfId = Required(3, "workflow id");
            var stepId = Required(4, "step id");
            var p = _runtime.Store.Load(wfId);
            p.Steps.RemoveAll(x => x.Id.Equals(stepId, StringComparison.OrdinalIgnoreCase));
            _runtime.Store.Save(p);
            Console.WriteLine($"step deleted: {wfId}/{stepId}");
            return 0;
        }
        if (action == "modify")
        {
            var wfId = Required(3, "workflow id");
            var stepId = Required(4, "step id");
            var p = _runtime.Store.Load(wfId);
            var step = p.Steps.FirstOrDefault(x => x.Id.Equals(stepId, StringComparison.OrdinalIgnoreCase));
            if (step is null) { Console.Error.WriteLine($"step not found: {stepId}"); return 2; }
            ApplyStepOptions(step);
            if (step.Kind.Equals("router", StringComparison.OrdinalIgnoreCase) &&
                !_runtime.Routers.Exists(step.RouterId))
            {
                Console.Error.WriteLine($"router not found: {step.RouterId}");
                return 2;
            }
            if (step.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase) &&
                !_runtime.Plugins.Exists(step.Plugin))
            {
                Console.Error.WriteLine($"plugin not found: {step.Plugin}");
                return 2;
            }
            _runtime.Store.Save(p);
            Console.WriteLine($"step modified: {wfId}/{stepId}");
            return 0;
        }
        if (action == "view")
        {
            var wfId = Required(3, "workflow id");
            var p = _runtime.Store.Load(wfId);
            var stepId = _args.Length > 4 ? _args[4] : null;
            foreach (var s in p.Steps.Where(x => stepId is null || x.Id.Equals(stepId, StringComparison.OrdinalIgnoreCase)))
                Console.WriteLine(
                    $"{s.Id}\t{s.Name}\tkind={s.Kind}\tplugin={s.Plugin}\t" +
                    $"config={ResolvePluginConfigDisplay(s)}\t" +
                    $"router={s.RouterId}\tbind={string.Join(" ", s.Bindings.Select(x => $"{x.Key}={x.Value}"))}\t" +
                    $"tool={s.Tool}\targs={string.Join(" ", s.Args)}\t" +
                    $"params={string.Join(" ", s.NativeArgs.Select(x => $"{x.Key}={x.Value}"))}");
            return 0;
        }
        return Unknown();
    }

    private string ResolvePluginConfigDisplay(ProfileStep step)
    {
        if (step.Plugin.Equals("cadence.router", StringComparison.OrdinalIgnoreCase) &&
            !string.IsNullOrWhiteSpace(step.ConfigUid))
        {
            try { return _runtime.Routers.Load(step.ConfigUid).Id; }
            catch (FileNotFoundException) { }
        }
        return step.Config;
    }

    private async Task<int> RouterCommandAsync()
    {
        if (_args.Length < 2) { PrintHelp(); return 2; }
        switch (_args[1])
        {
            case "list":
                foreach (var router in _runtime.Routers.List())
                    Console.WriteLine($"{router.Id}\t{router.Name}\tstages={router.Stages.Count}\tproduct={router.ProductChoice}");
                return 0;
            case "view":
                return ViewRouter(Required(2, "router id"));
            case "create":
                return CreateRouter(Required(2, "router id"));
            case "rename":
                return RenameRouter(Required(2, "router id or uid"));
            case "del":
            case "delete":
                return DeleteRouter(Required(2, "router id"));
            case "stage":
                return RouterStageCommandAsync();
            case "product":
                return RouterProductCommand();
            case "capabilities":
                return RouterCapabilitiesCommand();
            case "plan":
                return RouterPlanCommand(Required(2, "router id"));
            case "run":
                return await RouterRunCommandAsync(Required(2, "router id"));
            case "attach":
            case "link":
            case "insert":
                return RouterAttachCommand(
                    Required(2, "workflow id"),
                    Required(3, "router id"));
            case "migrate":
                return MigrateLegacyRouter(Required(2, "workflow id"));
            case "report":
                return RouterReportCommand(Required(2, "run id or directory"));
            case "compare":
                return RouterCompareCommand(Required(2, "run A"), Required(3, "run B"));
            case "gui":
                return RouterGuiCommand();
            default:
                return Unknown();
        }
    }

    private int PluginCommand()
    {
        if (_args.Length < 2 || _args[1] is "list")
        {
            foreach (var plugin in _runtime.Plugins.List())
                Console.WriteLine(
                    $"{plugin.Id}\t{plugin.Name}\tversion={plugin.Version}\t" +
                    $"inputs={string.Join(",", plugin.Inputs.Keys)}\toutputs={string.Join(",", plugin.Outputs.Keys)}");
            return 0;
        }
        if (_args[1] is "view" or "show")
        {
            var plugin = _runtime.Plugins.Load(Required(2, "plugin id"));
            if (Has("--json"))
            {
                Console.WriteLine(JsonSerializer.Serialize(plugin, JsonOptions));
                return 0;
            }
            Console.WriteLine($"{plugin.Id}\t{plugin.Name}\tversion={plugin.Version}\trunner={plugin.Runner}");
            foreach (var (name, port) in plugin.Inputs)
                Console.WriteLine($"input {name}\tkind={port.Kind}\tformat={port.Format}\text={string.Join(",", port.Extensions)}");
            foreach (var (name, port) in plugin.Outputs)
                Console.WriteLine($"output {name}\tkind={port.Kind}\trequired={port.Required}");
            return 0;
        }
        return Unknown();
    }

    private int CreateRouter(string id)
    {
        if (_runtime.Routers.Exists(id))
        {
            Console.Error.WriteLine($"router already exists: {id}");
            return 2;
        }
        var name = Value("--name") ?? id;
        var product = Value("--product") ?? "Allegro PCB Router";
        var unit = Value("--unit") ?? "mil";
        var router = new RouterDefinition
        {
            Id = id,
            Name = name,
            Description = "Reusable router parameters",
            ProductChoice = product,
            Unit = unit
        };
        _runtime.Routers.Save(router);
        Console.WriteLine($"created router={id}");
        return 0;
    }

    private int ViewRouter(string id)
    {
        var router = _runtime.Routers.Load(id);
        if (Has("--json"))
        {
            Console.WriteLine(JsonSerializer.Serialize(router, JsonOptions));
            return 0;
        }
        Console.WriteLine(
            $"{router.Id}\t{router.Name}\tversion={router.Version}\tunit={router.Unit}\tproduct={router.ProductChoice}");
        foreach (var stage in router.Stages)
            Console.WriteLine(
                $"{stage.Id}\tkind={stage.Kind}\tenabled={stage.Enabled}\t" +
                $"params={string.Join(" ", stage.Params.Select(x => $"{x.Key}={x.Value}"))}\t" +
                $"raw={string.Join(" | ", stage.RawLines)}");
        return 0;
    }

    private int DeleteRouter(string id)
    {
        var target = _runtime.Routers.Load(id);
        var references = _runtime.Store.List()
            .Where(p => p.Steps.Any(s =>
                s.Kind.Equals("router", StringComparison.OrdinalIgnoreCase) &&
                (s.RouterId.Equals(id, StringComparison.OrdinalIgnoreCase) ||
                 s.RouterId.Equals(target.Uid, StringComparison.Ordinal)) ||
                s.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase) &&
                (s.ConfigUid.Equals(target.Uid, StringComparison.Ordinal) ||
                 s.Config.Equals(target.Id, StringComparison.OrdinalIgnoreCase))))
            .Select(p => p.Id)
            .ToList();
        if (references.Count > 0 && !Has("--force"))
        {
            Console.Error.WriteLine(
                $"router is referenced by workflow(s): {string.Join(", ", references)}; use --force to delete");
            return 2;
        }
        _runtime.Routers.Delete(target.Uid);
        Console.WriteLine($"deleted router={target.Id}");
        return 0;
    }

    private int RenameRouter(string idOrUid)
    {
        var router = _runtime.Routers.Load(idOrUid);
        var newId = _args.Length > 3 && !_args[3].StartsWith("--")
            ? _args[3]
            : router.Id;
        var existing = _runtime.Routers.List().FirstOrDefault(x =>
            x.Id.Equals(newId, StringComparison.OrdinalIgnoreCase) &&
            !x.Uid.Equals(router.Uid, StringComparison.Ordinal));
        if (existing is not null)
        {
            Console.Error.WriteLine($"router id already exists: {newId}");
            return 2;
        }

        var oldId = router.Id;
        router = _runtime.Routers.Rename(
            router.Uid, newId, Value("--name") ?? router.Name);

        foreach (var workflow in _runtime.Store.List())
        {
            var changed = false;
            foreach (var step in workflow.Steps)
            {
                if (step.Plugin.Equals("cadence.router", StringComparison.OrdinalIgnoreCase) &&
                    (step.ConfigUid.Equals(router.Uid, StringComparison.Ordinal) ||
                     step.Config.Equals(oldId, StringComparison.OrdinalIgnoreCase)))
                {
                    step.Config = router.Id;
                    step.ConfigUid = router.Uid;
                    changed = true;
                }
                if (step.Kind.Equals("router", StringComparison.OrdinalIgnoreCase) &&
                    step.RouterId.Equals(oldId, StringComparison.OrdinalIgnoreCase))
                {
                    step.RouterId = router.Id;
                    changed = true;
                }
            }
            if (changed) _runtime.Store.Save(workflow);
        }
        Console.WriteLine($"renamed router id={router.Id} name={router.Name}");
        return 0;
    }

    private int RouterAttachCommand(string workflowId, string routerId)
    {
        var router = _runtime.Routers.Load(routerId);
        var workflow = _runtime.Store.Load(workflowId);
        var stepId = Value("--step") ?? router.Id;
        if (workflow.Steps.Any(x => x.Id.Equals(stepId, StringComparison.OrdinalIgnoreCase)))
        {
            Console.Error.WriteLine($"step already exists: {stepId}");
            return 2;
        }
        var inputBinding = Value("--input-binding") ?? "INPUT";
        var outputBinding = Value("--output-binding") ?? "OUTPUT";
        if (new[] { "INPUT", "RUN_DIR", "RUN_ID", "WORKFLOW_DIR" }
            .Contains(outputBinding, StringComparer.Ordinal))
        {
            Console.Error.WriteLine($"reserved output location variable: {outputBinding}");
            return 2;
        }
        if (!workflow.Locations.ContainsKey(outputBinding))
            workflow.Locations[outputBinding] = $"${{RUN_DIR}}/{stepId}";
        workflow.Steps.Add(new ProfileStep
        {
            Id = stepId,
            Name = Value("--name") ?? $"Router: {router.Id}",
            Kind = "plugin",
            Plugin = "cadence.router",
            Config = router.Id,
            ConfigUid = router.Uid,
            Bindings = new(StringComparer.Ordinal)
            {
                ["INPUT"] = inputBinding,
                ["OUTPUT"] = outputBinding
            },
            Enabled = !Has("--disable")
        });
        _runtime.Store.Save(workflow);
        Console.WriteLine($"router attached: workflow={workflowId} step={stepId} router={router.Id}");
        return 0;
    }

    private int MigrateLegacyRouter(string workflowId)
    {
        var workflow = _runtime.Store.Load(workflowId);
        if (workflow.RouterPlan is null)
        {
            Console.WriteLine($"workflow has no inline routerPlan: {workflowId}");
            return 0;
        }
        var routerId = Value("--router") ?? workflowId;
        if (_runtime.Routers.Exists(routerId))
        {
            Console.Error.WriteLine($"router already exists: {routerId}");
            return 2;
        }
        var router = new RouterDefinition
        {
            Id = routerId,
            Name = Value("--name") ?? $"{workflow.Name} Router",
            Description = $"Migrated from workflow {workflow.Id}",
            Unit = workflow.RouterPlan.Unit,
            ProductChoice = workflow.RouterPlan.ProductChoice,
            Stages = workflow.RouterPlan.Stages
        };
        var stepId = Value("--step") ?? "router";
        if (workflow.Steps.Any(x => x.Id.Equals(stepId, StringComparison.OrdinalIgnoreCase)))
        {
            Console.Error.WriteLine($"step already exists: {stepId}");
            return 2;
        }
        _runtime.Routers.Save(router);
        if (!workflow.Locations.ContainsKey("OUTPUT"))
            workflow.Locations["OUTPUT"] = $"${{RUN_DIR}}/{stepId}";
        workflow.Steps.Add(new ProfileStep
        {
            Id = stepId,
            Name = $"Router: {routerId}",
            Kind = "plugin",
            Plugin = "cadence.router",
            Config = router.Id,
            ConfigUid = router.Uid,
            Bindings = new(StringComparer.Ordinal)
            {
                ["INPUT"] = "INPUT",
                ["OUTPUT"] = "OUTPUT"
            }
        });
        workflow.RouterPlan = null;
        _runtime.Store.Save(workflow);
        Console.WriteLine($"migrated workflow={workflowId} router={routerId} step={stepId}");
        return 0;
    }

    private int RouterStageCommandAsync()
    {
        if (_args.Length < 3) { PrintHelp(); return 2; }
        var action = _args[2];
        if (action is "list" or "view")
        {
            var routerId = Required(3, "router id");
            var router = _runtime.Routers.Load(routerId);
            var stages = router.Stages;
            if (action == "view" && _args.Length > 4)
                stages = stages.Where(x => x.Id.Equals(_args[4], StringComparison.OrdinalIgnoreCase)).ToList();
            foreach (var s in stages)
                Console.WriteLine($"{s.Id}\t{s.Kind}\tenabled={s.Enabled}\tparams={string.Join(" ", s.Params.Select(x => $"{x.Key}={x.Value}"))}\traw={string.Join(" | ", s.RawLines)}");
            return 0;
        }
        if (action is "add" or "create")
        {
            var routerId = Required(3, "router id");
            var id = Required(4, "stage id");
            var router = _runtime.Routers.Load(routerId);
            if (router.Stages.Any(x => x.Id.Equals(id, StringComparison.OrdinalIgnoreCase)))
            { Console.Error.WriteLine($"stage exists: {id}"); return 2; }
            var stage = ParseRouterStage(id);
            router.Stages.Add(stage);
            if (Value("--unit") is { Length: > 0 } unit) router.Unit = unit;
            _runtime.Routers.Save(router);
            Console.WriteLine($"stage added: {routerId}/{id}");
            return 0;
        }
        if (action == "modify")
        {
            var routerId = Required(3, "router id");
            var id = Required(4, "stage id");
            var router = _runtime.Routers.Load(routerId);
            var stage = router.Stages.FirstOrDefault(x => x.Id.Equals(id, StringComparison.OrdinalIgnoreCase));
            if (stage is null) { Console.Error.WriteLine($"stage not found: {id}"); return 2; }
            ApplyRouterStageOptions(stage);
            if (Value("--unit") is { Length: > 0 } unit) router.Unit = unit;
            _runtime.Routers.Save(router);
            Console.WriteLine($"stage modified: {routerId}/{id}");
            return 0;
        }
        if (action is "del" or "delete")
        {
            var routerId = Required(3, "router id");
            var id = Required(4, "stage id");
            var router = _runtime.Routers.Load(routerId);
            router.Stages.RemoveAll(x => x.Id.Equals(id, StringComparison.OrdinalIgnoreCase));
            _runtime.Routers.Save(router);
            Console.WriteLine($"stage deleted: {routerId}/{id}");
            return 0;
        }
        return Unknown();
    }

    private RouterStage ParseRouterStage(string id)
    {
        var stage = new RouterStage { Id = id, Kind = Value("--kind") ?? "raw" };
        ApplyRouterStageOptions(stage);
        return stage;
    }

    private void ApplyRouterStageOptions(RouterStage stage)
    {
        stage.Kind = Value("--kind") ?? stage.Kind;
        stage.Notes = Value("--notes") ?? stage.Notes;
        foreach (var key in new[] { "unit", "clearance", "width", "grid", "passes", "effort", "mode", "what", "file", "routes", "status" })
        {
            var value = Value("--" + key);
            if (value is not null) stage.Params[key] = value;
        }
        if (Has("--raw")) stage.RawLines = Values("--raw").ToList();
        if (Has("--line")) stage.RawLines.AddRange(Values("--line"));
        if (Has("--disable")) stage.Enabled = false;
        if (Has("--enable")) stage.Enabled = true;
    }

    private int RouterPlanCommand(string routerId)
    {
        var path = _runtime.Routers.ResolvePath(routerId);
        var router = _runtime.Routers.Load(path);
        var compiled = new RouterCompiler().Compile(router.ToPlan());
        var outPath = Path.Combine(Path.GetDirectoryName(path)!, "router.do");
        File.WriteAllText(outPath, compiled.DoText);
        Console.Write(compiled.DoText);
        Console.Error.WriteLine($"do={outPath}");
        foreach (var warning in compiled.Warnings) Console.Error.WriteLine("WARN " + warning);
        return 0;
    }

    private int RouterProductCommand()
    {
        if (_args.Length < 3) { PrintHelp(); return 2; }
        var action = _args[2];
        var routerId = Required(3, "router id");
        var path = _runtime.Routers.ResolvePath(routerId);
        var router = _runtime.Routers.Load(path);
        if (action is "view" or "show")
        {
            Console.WriteLine($"productChoice={router.ProductChoice}");
            return 0;
        }
        if (action == "set")
        {
            var choice = Required(4, "product regex or highest");
            router.ProductChoice = choice;
            _runtime.Routers.Save(router);
            Console.WriteLine($"productChoice={choice}");
            return 0;
        }
        return Unknown();
    }

    private int RouterCapabilitiesCommand()
    {
        var capabilities = RouterCompiler.Capabilities();
        if (Has("--json"))
        {
            Console.WriteLine(JsonSerializer.Serialize(capabilities, JsonOptions));
            return 0;
        }
        foreach (var c in capabilities)
            Console.WriteLine($"{c.Kind}\t{c.Status}\tparams={string.Join(",", c.Parameters)}\t{c.Syntax}\t{c.Notes}");
        return 0;
    }

    private async Task<int> RouterRunCommandAsync(string routerId)
    {
        var router = _runtime.Routers.Load(routerId);
        var validation = _runtime.Validator.ValidateRouter(router);
        if (!validation.IsValid)
        {
            Console.Error.WriteLine(string.Join(
                Environment.NewLine,
                validation.Issues.Where(x => x.Severity == "error").Select(x => x.Message)));
            return 2;
        }
        if (_runtime.RouterRunner is null)
        {
            Console.Error.WriteLine("Router runner is not configured.");
            return 2;
        }
        var dsn = Value("--dsn");
        var inputs = dsn is not null ? new List<string> { dsn } : _state.Files.Where(x => x.EndsWith(".dsn", StringComparison.OrdinalIgnoreCase)).ToList();
        if (inputs.Count == 0) { Console.Error.WriteLine("No .dsn input. Use --dsn or file add."); return 2; }

        var stamp = $"{DateTime.Now:yyyyMMdd_HHmmss}_{router.Id}_{Guid.NewGuid().ToString("N")[..6]}";
        var resultRoot = Value("--out") ?? _state.Config.ResultRoot;
        if (Path.IsPathRooted(resultRoot))
            resultRoot = Path.GetFullPath(resultRoot);
        var runDirectory = Path.Combine(resultRoot, stamp);
        Directory.CreateDirectory(runDirectory);
        var results = new List<RouterRunResult>();
        foreach (var input in inputs)
        {
            var work = Path.Combine(runDirectory, $"{results.Count + 1:000}_{Path.GetFileNameWithoutExtension(input)}");
            Directory.CreateDirectory(work);
            var copied = Path.Combine(work, "design.dsn");
            File.Copy(Path.GetFullPath(input), copied, overwrite: true);
            var defaults = new ProfileDefaults
            {
                InputName = "design.dsn",
                StepTimeoutSeconds = 600
            };
            var result = await _runtime.RouterRunner.RunAsync(
                router.ToPlan(), defaults, copied, work);
            await File.WriteAllTextAsync(
                Path.Combine(work, "router-result.json"),
                JsonSerializer.Serialize(result, JsonOptions));
            results.Add(result);
            Console.WriteLine(
                $"file={input} status={result.Status} completion={result.Completion} " +
                $"unconnected={result.Unconnected} vias={result.Vias} " +
                $"product={result.SelectedProduct ?? "unknown"} productVerified={result.ProductSelectionVerified}");
            if (result.Status != "success" && !Has("--continue-on-error")) break;
        }
        await File.WriteAllTextAsync(
            Path.Combine(runDirectory, "router-run.json"),
            JsonSerializer.Serialize(new { routerId, runDirectory, results }, JsonOptions));
        Console.WriteLine($"router={routerId} dir={runDirectory}");
        return results.Count == inputs.Count && results.All(x => x.Status == "success")
            ? 0
            : results.Any(x => x.Status == "success") ? 4 : 10;
    }

    private int RouterReportCommand(string run)
    {
        var saved = LoadRouterResult(run);
        if (saved is not null)
        {
            if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(saved, JsonOptions));
            else
            {
                Console.WriteLine($"completion={saved.Completion} unconnected={saved.Unconnected} vias={saved.Vias} ratio={saved.ActualManhattanRatio}");
                Console.WriteLine($"product={saved.SelectedProduct ?? "unknown"} productVerified={saved.ProductSelectionVerified}");
                foreach (var p in saved.Passes) Console.WriteLine($"pass={p.Name}/{p.Number}");
                foreach (var warning in saved.Warnings) Console.WriteLine($"warning={warning}");
            }
            return 0;
        }
        var status = FindStatusFile(run);
        if (status is null) { Console.Error.WriteLine("No .sts status file found."); return 2; }
        var result = RouterReportParser.Parse(status);
        if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(result, JsonOptions));
        else
        {
            Console.WriteLine($"status={status}");
            Console.WriteLine($"completion={result.Completion} unconnected={result.Unconnected} vias={result.Vias} ratio={result.ActualManhattanRatio}");
            foreach (var p in result.Passes) Console.WriteLine($"pass={p.Name}/{p.Number}");
        }
        return 0;
    }

    private int RouterCompareCommand(string a, string b)
    {
        var ra = LoadRouterResult(a);
        var rb = LoadRouterResult(b);
        if (ra is null || rb is null) { Console.Error.WriteLine("One or both Router results not found."); return 2; }
        var cmp = new RouterCompareResult
        {
            A = ra, B = rb,
            CompletionDelta = (rb.Completion ?? 0) - (ra.Completion ?? 0),
            UnconnectedDelta = (rb.Unconnected ?? 0) - (ra.Unconnected ?? 0),
            ViasDelta = (rb.Vias ?? 0) - (ra.Vias ?? 0)
        };
        Console.WriteLine(JsonSerializer.Serialize(cmp, JsonOptions));
        return 0;
    }

    private RouterRunResult? LoadRouterResult(string runOrDir)
    {
        var json = FindUnderRun(runOrDir, "router-result.json");
        if (json is not null)
        {
            try { return JsonSerializer.Deserialize<RouterRunResult>(File.ReadAllText(json), JsonOptions); }
            catch (JsonException) { }
        }
        var status = FindStatusFile(runOrDir);
        return status is null ? null : RouterReportParser.Parse(status);
    }

    private string? FindStatusFile(string runOrDir)
    {
        if (File.Exists(runOrDir)) return runOrDir;
        var root = Directory.Exists(runOrDir)
            ? runOrDir
            : Directory.EnumerateDirectories(Environment.CurrentDirectory, "*", SearchOption.AllDirectories)
                .FirstOrDefault(x => x.Contains(runOrDir, StringComparison.OrdinalIgnoreCase));
        if (root is null) return null;
        return Directory.EnumerateFiles(root, "*.sts", SearchOption.AllDirectories)
            .OrderBy(x => x.EndsWith("final.sts", StringComparison.OrdinalIgnoreCase) ? 0 : 1)
            .FirstOrDefault();
    }

    private static string? FindUnderRun(string runOrDir, string fileName)
    {
        if (File.Exists(runOrDir)) return Path.GetFileName(runOrDir).Equals(fileName, StringComparison.OrdinalIgnoreCase) ? runOrDir : null;
        var root = Directory.Exists(runOrDir)
            ? runOrDir
            : Directory.EnumerateDirectories(Environment.CurrentDirectory, "*", SearchOption.AllDirectories)
                .FirstOrDefault(x => x.Contains(runOrDir, StringComparison.OrdinalIgnoreCase));
        return root is null
            ? null
            : Directory.EnumerateFiles(root, fileName, SearchOption.AllDirectories).FirstOrDefault();
    }

    private int RouterGuiCommand()
    {
        // Batch-first implementation: expose window reconnaissance; interactive menu
        // actions remain on the controlled GUI roadmap.
        var action = _args.Length > 2 ? _args[2] : "dump";
        if (action == "dump")
        {
            var title = Value("--title") ?? "Router|SPECCTRA|Cadence";
            var w = _runtime.Native.FindWindowAsync(title).GetAwaiter().GetResult();
            if (w is null) { Console.Error.WriteLine("Router window not found."); return 2; }
            var elements = _runtime.Native.DumpUiaAsync(w.Handle).GetAwaiter().GetResult();
            Console.WriteLine(JsonSerializer.Serialize(elements, JsonOptions));
            return 0;
        }
        Console.Error.WriteLine("Interactive router GUI actions are batch-first roadmap items. Use `router gui dump` now.");
        return 2;
    }

    private ProfileStep ParseStep(string stepId)
    {
        var step = new ProfileStep { Id = stepId, Name = Value("--name") ?? stepId, Kind = Value("--kind") ?? "cli" };
        ApplyStepOptions(step);
        return step;
    }

    private void ApplyStepOptions(ProfileStep step)
    {
        step.Name = Value("--name") ?? step.Name;
        step.Kind = Value("--kind") ?? step.Kind;
        step.Plugin = Value("--plugin") ?? step.Plugin;
        var configValue = Value("--config");
        if (configValue is not null)
        {
            step.Config = configValue;
            step.ConfigUid = "";
            if (step.Plugin.Equals("cadence.router", StringComparison.OrdinalIgnoreCase))
            {
                try
                {
                    var router = _runtime.Routers.Load(configValue);
                    step.Config = router.Id;
                    step.ConfigUid = router.Uid;
                }
                catch (FileNotFoundException) { }
            }
        }
        step.ConfigUid = Value("--config-uid") ?? step.ConfigUid;
        step.RouterId = Value("--router") ?? Value("--router-id") ?? step.RouterId;
        if (!string.IsNullOrWhiteSpace(step.Plugin) && !Has("--kind"))
            step.Kind = "plugin";
        if (!string.IsNullOrWhiteSpace(step.RouterId) && !Has("--kind"))
            step.Kind = "router";
        if (!step.Kind.Equals("router", StringComparison.OrdinalIgnoreCase))
            step.RouterId = "";
        if (!step.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase))
        {
            step.Plugin = "";
            step.Config = "";
            step.ConfigUid = "";
            step.Bindings.Clear();
        }
        if (Has("--bind"))
        {
            foreach (var binding in Values("--bind"))
            {
                var parts = binding.Split('=', 2);
                if (parts.Length == 2)
                    step.Bindings[parts[0]] = parts[1];
            }
        }
        if (Has("--unbind"))
            foreach (var port in Values("--unbind"))
                step.Bindings.Remove(port);
        step.Tool = Value("--tool") ?? step.Tool;
        step.Entry = Value("--entry") ?? step.Entry;
        if (Has("--arg")) step.Args = Values("--arg").ToList();
        if (Has("--expect")) step.Expect = Values("--expect").ToList();
        if (Has("--param"))
            foreach (var kv in Values("--param"))
            {
                var parts = kv.Split('=', 2);
                if (parts.Length == 2) step.NativeArgs[parts[0]] = parts[1];
            }
        if (int.TryParse(Value("--timeout"), out var timeout)) step.TimeoutSeconds = timeout;
        if (int.TryParse(Value("--retries"), out var retries)) step.MaxRetries = retries;
        if (Has("--disable")) step.Enabled = false;
        if (Has("--enable")) step.Enabled = true;
    }

    private int ConfigCommand()
    {
        if (_args.Length < 2) { PrintHelp(); return 2; }
        switch (_args[1])
        {
            case "view":
                Console.WriteLine(JsonSerializer.Serialize(_state.Config, JsonOptions));
                return 0;
            case "get":
                Console.WriteLine(ConfigValue(Required(2, "config key")));
                return 0;
            case "set":
            {
                var key = Required(2, "config key");
                var value = Required(3, "config value");
                switch (key.ToLowerInvariant())
                {
                    case "versionaction":
                        if (!new[] { "ask", "convert", "skip" }.Contains(value, StringComparer.OrdinalIgnoreCase))
                        { Console.Error.WriteLine("versionAction must be ask|convert|skip"); return 2; }
                        _state.Config.VersionIssueAction = value.ToLowerInvariant(); break;
                    case "resultpathmode":
                        if (!new[] { "absolute", "relative" }.Contains(value, StringComparer.OrdinalIgnoreCase))
                        { Console.Error.WriteLine("resultPathMode must be absolute|relative"); return 2; }
                        _state.Config.ResultPathMode = value.ToLowerInvariant(); break;
                    case "resultroot": _state.Config.ResultRoot = value; break;
                    case "continueonerror": _state.Config.ContinueOnError = bool.Parse(value); break;
                    case "ignorewarnings":
                        _state.Config.IgnoredWarnings = value.Equals("none", StringComparison.OrdinalIgnoreCase)
                            ? new List<string>()
                            : value.Split([',', ';'], StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
                                .ToList();
                        break;
                    default: Console.Error.WriteLine($"unknown config key: {key}"); return 2;
                }
                Persist();
                Console.WriteLine($"{key}={ConfigValue(key)}");
                return 0;
            }
            case "reset":
                _state.Config = new AppConfig();
                Persist();
                Console.WriteLine("config reset");
                return 0;
            default:
                return Unknown();
        }
    }

    private string ConfigValue(string key) => key.ToLowerInvariant() switch
    {
        "versionaction" => _state.Config.VersionIssueAction,
        "resultpathmode" => _state.Config.ResultPathMode,
        "resultroot" => _state.Config.ResultRoot,
        "continueonerror" => _state.Config.ContinueOnError.ToString(),
        "ignorewarnings" => string.Join(",", _state.Config.IgnoredWarnings),
        _ => ""
    };

    private async Task<int> ExecCommandAsync()
    {
        var workflow = Value("--workflow");
        if (string.IsNullOrWhiteSpace(workflow) && _args.Length > 1 && !_args[1].StartsWith("--"))
            workflow = _args[1];
        workflow ??= SelectedWorkflowReference();
        if (string.IsNullOrWhiteSpace(workflow))
        {
            Console.Error.WriteLine("No workflow. Use `workflow select <id>` or `exec <id>`.");
            return 2;
        }
        if (_state.Files.Count == 0)
        {
            Console.Error.WriteLine("No files. Use `file add ...` or `file open`.");
            return 2;
        }
        var choices = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        if (_state.Config.VersionIssueAction.Equals("skip", StringComparison.OrdinalIgnoreCase))
            choices[ErrorCategories.VersionIssue] = ErrorActions.SkipFile;
        else if (_state.Config.VersionIssueAction.Equals("convert", StringComparison.OrdinalIgnoreCase))
            choices[ErrorCategories.VersionIssue] = ErrorActions.ContinueProfile;
        var request = new RunRequest
        {
            ProfileId = workflow,
            Inputs = _state.Files.ToList(),
            ResultPathMode = _state.Config.ResultPathMode,
            ResultRoot = _state.Config.ResultRoot,
            ContinueOnError = Has("--continue-on-error") ? true : _state.Config.ContinueOnError,
            ErrorChoices = choices,
            IgnoredWarnings = IgnoredWarnings(),
            LocationOverrides = LocationOverrides()
        };
        var progress = new Progress<RunEvent>(e =>
        {
            if (Has("--json")) return;
            WriteRunEvent(e);
        });
        var result = await _runtime.Runs.RunAsync(request, progress: progress);
        if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(result, JsonOptions));
        else Console.WriteLine($"run={result.RunId} status={result.Status} dir={result.RunDirectory}");
        return result.Status switch
        {
            RunStatus.Succeeded => 0,
            RunStatus.Warning => 4,
            RunStatus.WaitingForUser or RunStatus.Blocked => 3,
            _ => 10
        };
    }

    private void Persist() => _stateStore.Save(_state);

    private string? SelectedWorkflowReference() =>
        !string.IsNullOrWhiteSpace(_state.SelectedWorkflowUid)
            ? _state.SelectedWorkflowUid
            : _state.SelectedWorkflow;

    private async Task<int> ProfileAsync()
    {
        if (_args.Length < 2) { PrintHelp(); return 2; }
        var sub = _args[1];
        switch (sub)
        {
            case "list":
            {
                var profiles = _runtime.Store.List();
                if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(profiles, JsonOptions));
                else foreach (var p in profiles) Console.WriteLine($"{p.Id}\t{p.Name}\t{p.Version}\tsteps={p.Steps.Count}");
                return 0;
            }
            case "show":
            {
                var id = Required(2, "profile id");
                var p = _runtime.Store.Load(id);
                Console.WriteLine(JsonSerializer.Serialize(p, JsonOptions));
                return 0;
            }
            case "validate":
            {
                var id = Required(2, "profile id");
                var path = _runtime.Store.ResolvePath(id);
                var p = _runtime.Store.Load(path);
                var routerIds = _runtime.Routers.List()
                    .Select(x => x.Id)
                    .ToHashSet(StringComparer.OrdinalIgnoreCase);
                var v = _runtime.Validator.Validate(p, Path.GetDirectoryName(path), routerIds);
                var workflowDir = Path.GetDirectoryName(path)!;
                var previewInput = Value("--input")
                                   ?? _state.Files.FirstOrDefault(x => File.Exists(x));
                var wf = _runtime.WorkflowValidator.Validate(
                    p,
                    _runtime.Plugins,
                    _runtime.Routers,
                    workflowDir,
                    previewInput,
                    Path.Combine(Path.GetTempPath(), "CadenceAuto", "preview", p.Id),
                    "preview",
                    LocationOverrides());
                v.Issues.AddRange(wf.Issues);
                if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(v, JsonOptions));
                else foreach (var i in v.Issues) Console.WriteLine($"[{i.Severity}] {i.Code}: {i.Message}");
                if (!Has("--json")) Console.WriteLine(v.IsValid ? "VALID" : "INVALID");
                return v.IsValid ? 0 : 2;
            }
            case "duplicate":
            {
                var id = Required(2, "source profile id");
                var newId = Required(3, "new profile id");
                var p = _runtime.Store.Duplicate(id, newId);
                Console.WriteLine($"created {p.Id}");
                return 0;
            }
            case "export":
            {
                var id = Required(2, "profile id");
                var dest = Required(3, "destination directory");
                var src = _runtime.Store.ResolvePath(id);
                Directory.CreateDirectory(dest);
                File.Copy(src, Path.Combine(dest, "profile.json"), overwrite: true);
                Console.WriteLine(Path.Combine(dest, "profile.json"));
                return 0;
            }
            case "import":
            {
                var path = Required(2, "profile.json path");
                var p = _runtime.Store.Load(path);
                _runtime.Store.Save(p);
                Console.WriteLine($"imported {p.Id}");
                return 0;
            }
            default:
                return Unknown();
        }
    }

    private async Task<int> RunProfileAsync()
    {
        var profileId = Required(1, "profile id");
        var inputs = Values("--input").ToList();
        var inputDir = Value("--input-dir");
        if (!string.IsNullOrWhiteSpace(inputDir))
        {
            var recursive = Has("--recursive");
            inputs.AddRange(Directory.EnumerateFiles(inputDir, "*", recursive ? SearchOption.AllDirectories : SearchOption.TopDirectoryOnly));
        }
        var profile = _runtime.Store.Load(profileId);
        if (profile.AppliesTo.Count > 0)
            inputs = inputs.Where(x => profile.AppliesTo.Contains(Path.GetExtension(x), StringComparer.OrdinalIgnoreCase)).ToList();
        if (inputs.Count == 0)
        {
            Console.Error.WriteLine("No input files matched the profile.");
            return 2;
        }
        var choices = Values("--error-choice")
            .Select(x => x.Split('=', 2))
            .Where(x => x.Length == 2)
            .ToDictionary(x => x[0], x => x[1], StringComparer.OrdinalIgnoreCase);
        var request = new RunRequest
        {
            ProfileId = profileId,
            Inputs = inputs,
            OutputDirectory = Value("--out"),
            ContinueOnError = Has("--continue-on-error") ? true : null,
            ErrorChoices = choices,
            IgnoredWarnings = IgnoredWarnings(),
            LocationOverrides = LocationOverrides(),
            DryRun = Has("--dry-run")
        };
        if (request.DryRun)
        {
            Console.WriteLine($"profile={profile.Id} files={inputs.Count}");
            return 0;
        }

        var progress = new Progress<RunEvent>(e =>
        {
            if (Has("--json")) return;
            WriteRunEvent(e);
        });
        using var cts = new CancellationTokenSource();
        Console.CancelKeyPress += (_, e) => { e.Cancel = true; cts.Cancel(); };
        var result = await _runtime.Runs.RunAsync(request, progress: progress, ct: cts.Token);
        if (Has("--json"))
            Console.WriteLine(JsonSerializer.Serialize(result, JsonOptions));
        else
            Console.WriteLine($"run={result.RunId} status={result.Status} dir={result.RunDirectory}");
        return result.Status switch
        {
            RunStatus.Succeeded => 0,
            RunStatus.Warning => 4,
            RunStatus.WaitingForUser or RunStatus.Blocked => 3,
            RunStatus.Cancelled => 5,
            _ => 10
        };
    }

    private int Coverage()
    {
        var path = Path.Combine(AppContext.BaseDirectory, "resources", "menus.json");
        if (!File.Exists(path)) path = Path.Combine(Environment.CurrentDirectory, "resources", "menus.json");
        if (!File.Exists(path))
        {
            Console.Error.WriteLine("resources/menus.json not found");
            return 2;
        }
        using var doc = JsonDocument.Parse(File.ReadAllText(path));
        var items = doc.RootElement.EnumerateArray().ToList();
        if (Has("--json")) Console.WriteLine(JsonSerializer.Serialize(items, JsonOptions));
        else
        {
            foreach (var group in items.GroupBy(x => x.GetProperty("application").GetString()))
                Console.WriteLine($"{group.Key}: {group.Count()} menu entries");
            Console.WriteLine($"TOTAL: {items.Count}");
        }
        return 0;
    }

    private async Task<int> GuiCommandAsync() =>
        await new GuiCommands(_runtime, _args).RunAsync();

    private int Unknown()
    {
        Console.Error.WriteLine($"Unknown command: {string.Join(" ", _args)}");
        PrintHelp();
        return 2;
    }

    private string? Value(string name)
    {
        var i = Array.IndexOf(_args, name);
        return i >= 0 && i + 1 < _args.Length ? _args[i + 1] : null;
    }

    private IEnumerable<string> Values(string name)
    {
        for (var i = 0; i < _args.Length - 1; i++)
            if (_args[i] == name) yield return _args[i + 1];
    }

    private bool Has(string name) => _args.Contains(name, StringComparer.OrdinalIgnoreCase);

    private HashSet<string> IgnoredWarnings()
    {
        var result = new HashSet<string>(_state.Config.IgnoredWarnings, StringComparer.OrdinalIgnoreCase);
        foreach (var value in Values("--ignore-warning"))
            foreach (var code in value.Split([',', ';'], StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
                result.Add(code);
        return result;
    }

    private Dictionary<string, string> LocationOverrides()
    {
        var result = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (var value in Values("--location"))
        {
            var parts = value.Split('=', 2);
            if (parts.Length == 2) result[parts[0]] = parts[1];
        }
        return result;
    }

    private string Required(int index, string label)
    {
        if (index >= _args.Length || _args[index].StartsWith("--"))
            throw new ArgumentException($"Missing {label}.");
        return _args[index];
    }

    private static void PrintHelp() => Console.WriteLine("""
Cadence Autopilot CLI

  cadence-auto                         # interactive shell
  cadence-auto shell                   # interactive shell
  cadence-auto doctor [--json]
  cadence-auto file add <path|dir|glob> ...
  cadence-auto file del <index|path> ...
  cadence-auto file view
  cadence-auto file clear
  cadence-auto file open
  cadence-auto workflow list
  cadence-auto workflow view [id]
  cadence-auto workflow view <id> warnings
  cadence-auto workflow warnings [id]
  cadence-auto workflow create <id> [--name <name>]
  cadence-auto workflow open [id|uid]
  cadence-auto workflow rename <id|uid> [<new-id>] [--name <name>]
  cadence-auto workflow del <id>
  cadence-auto workflow location set <workflow> <NAME> <absolute-path-expression>
  cadence-auto workflow location list|del <workflow> [NAME]
  cadence-auto workflow ignore-warning <workflow> <CODE> [...]
  cadence-auto workflow unignore-warning <workflow> <CODE> [...]
  cadence-auto workflow step add <workflow> <step> [--kind cli|native|maa|check|plugin|router]
                    [--plugin <plugin-id>] [--config <profile-id>]
                    [--bind <PORT>=<LOCATION> ...] [--unbind <PORT> ...]
                    [--router <router-id>]
                    [--tool <exe>] [--arg <value> ...] [--param <key=value> ...]
                    [--expect <file> ...] [--timeout <sec>] [--retries <n>]
  cadence-auto workflow step modify <workflow> <step> [same options] [--enable|--disable]
  cadence-auto workflow step del <workflow> <step>
  cadence-auto workflow step view <workflow> [step]
  cadence-auto plugin list
  cadence-auto plugin view <plugin-id> [--json]
  cadence-auto config view
  cadence-auto config set versionAction ask|convert|skip
  cadence-auto config set resultPathMode absolute|relative
  cadence-auto config set resultRoot <path>
  cadence-auto config set continueOnError true|false
  cadence-auto config set ignoreWarnings F001,W001
  cadence-auto exec <workflow> [--ignore-warning <code> ...]
                    [--location <NAME>=<absolute-path-expression> ...]
                    [--continue-on-error] [--json]
  cadence-auto router list
  cadence-auto router view <router>
  cadence-auto router create <router> [--name <name>] [--product <regex>] [--unit <unit>]
  cadence-auto router rename <router> [<new-id>] [--name <name>]
  cadence-auto router del <router> [--force]
  cadence-auto router attach <workflow> <router> [--step <id>] [--name <name>]
  cadence-auto router migrate <legacy-workflow> [--router <id>] [--step <id>]
  cadence-auto router product view|set <router> [choice]
  cadence-auto router capabilities [--json]
  cadence-auto router stage add <router> <stage> --kind <kind> [--passes <n>] [--effort <n>] [--raw <line>]
  cadence-auto router stage list|view|modify|del <router> [stage]
  cadence-auto router plan <router>
  cadence-auto router run <router> --dsn <file> [--out <dir>]
  cadence-auto router report <run-id|dir> [--json]
  cadence-auto router compare <run-a> <run-b>
  cadence-auto router gui dump [--title <regex>]
  cadence-auto profile list|show|validate|import|export|duplicate ...
  cadence-auto run <profile> --input <file> [--input <file> ...]
                    [--input-dir <dir> [--recursive]]
                    [--out <dir>] [--continue-on-error] [--json]
                    [--error-choice <category>=<action>]
  cadence-auto coverage [--json]
  cadence-auto gui windows|inspect|tree|screenshot|click|input|command|skill|ocr|...
  cadence-auto gui shell [--target orcadx|capture|allegro]

Error actions: retry-step, retry-file, skip-step, skip-file, continue-profile,
run-recovery-step, pause-for-user, abort-run, mark-review.
""");
}
