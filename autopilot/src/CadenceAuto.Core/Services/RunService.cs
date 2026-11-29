using System.Text.Json;
using System.Text.Json.Serialization;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public interface IErrorDecisionProvider
{
    Task<ErrorDecision> DecideAsync(ErrorEvent error, IReadOnlyList<string> allowedActions, CancellationToken ct);
}

public sealed class AutoErrorDecisionProvider : IErrorDecisionProvider
{
    private readonly IReadOnlyDictionary<string, string> _choices;
    private readonly bool _continueOnError;

    public AutoErrorDecisionProvider(IReadOnlyDictionary<string, string>? choices, bool continueOnError)
    {
        _choices = choices ?? new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        _continueOnError = continueOnError;
    }

    public Task<ErrorDecision> DecideAsync(ErrorEvent error, IReadOnlyList<string> allowedActions, CancellationToken ct)
    {
        var requested = _choices.GetValueOrDefault(error.Category)
                        ?? _choices.GetValueOrDefault(error.Code);
        if (!string.IsNullOrWhiteSpace(requested) && allowedActions.Contains(requested, StringComparer.OrdinalIgnoreCase))
            return Task.FromResult(new ErrorDecision { Action = requested });
        return Task.FromResult(new ErrorDecision
        {
            Action = _continueOnError && allowedActions.Contains(ErrorActions.SkipFile)
                ? ErrorActions.SkipFile
                : allowedActions.Contains(ErrorActions.PauseForUser)
                    ? ErrorActions.PauseForUser
                    : allowedActions[0]
        });
    }
}

public sealed class RunService
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        WriteIndented = true,
        Converters = { new JsonStringEnumConverter() }
    };

    private readonly ProfileStore _store;
    private readonly ProfileValidator _validator;
    private readonly StepRunner _stepRunner;
    private readonly IRouterRunner? _routerRunner;
    private readonly RouterStore? _routerStore;
    private readonly PluginStore? _pluginStore;
    private readonly WorkflowValidator _workflowValidator;
    private readonly ErrorPolicyEngine _errorEngine = new();

    public RunService(
        ProfileStore store,
        ProfileValidator validator,
        StepRunner stepRunner,
        IRouterRunner? routerRunner = null,
        RouterStore? routerStore = null,
        PluginStore? pluginStore = null,
        WorkflowValidator? workflowValidator = null)
    {
        _store = store;
        _validator = validator;
        _stepRunner = stepRunner;
        _routerRunner = routerRunner;
        _routerStore = routerStore;
        _pluginStore = pluginStore;
        _workflowValidator = workflowValidator ?? new WorkflowValidator();
    }

    public async Task<RunResult> RunAsync(
        RunRequest request,
        IErrorDecisionProvider? decisionProvider = null,
        IProgress<RunEvent>? progress = null,
        CancellationToken ct = default)
    {
        var profilePath = _store.ResolvePath(request.ProfileId);
        var profile = _store.Load(profilePath);
        var profileDir = Path.GetDirectoryName(profilePath)!;
        var routerIds = _routerStore?.List()
            .Select(x => x.Id)
            .ToHashSet(StringComparer.OrdinalIgnoreCase);
        var validation = _validator.Validate(profile, profileDir, routerIds);
        if (!validation.IsValid)
            throw new InvalidDataException(string.Join(Environment.NewLine, validation.Issues.Where(x => x.Severity == "error").Select(x => x.Message)));

        var resultMode = (request.ResultPathMode ?? "absolute").Trim().ToLowerInvariant();
        var resultRoot = request.OutputDirectory
                         ?? request.ResultRoot
                         ?? profile.Defaults.OutputDirectory;
        var inputs = request.Inputs.Select(Path.GetFullPath).ToList();
        var stamp = $"{DateTime.Now:yyyyMMdd_HHmmss}_{profile.Id}_{Guid.NewGuid().ToString("N")[..6]}";
        var runRoot = resultMode == "relative" && inputs.Count > 0
            ? Path.Combine(Path.GetDirectoryName(inputs[0])!, resultRoot, stamp)
            : Path.Combine(Path.GetFullPath(resultRoot), stamp);
        var result = new RunResult
        {
            ProfileUid = profile.Uid,
            ProfileId = profile.Id,
            RunDirectory = runRoot,
            Status = RunStatus.Running
        };
        Directory.CreateDirectory(result.RunDirectory);
        var eventPath = Path.Combine(result.RunDirectory, "events.jsonl");
        var decision = decisionProvider ?? new AutoErrorDecisionProvider(
            request.ErrorChoices,
            request.ContinueOnError ?? profile.Defaults.ContinueOnError);

        async Task Emit(RunEvent ev)
        {
            ev.RunId = result.RunId;
            await File.AppendAllTextAsync(eventPath, JsonSerializer.Serialize(ev, JsonOptions) + Environment.NewLine, ct);
            progress?.Report(ev);
        }

        await Emit(new RunEvent { Kind = "run-started", Message = $"{profile.Name} :: {request.Inputs.Count} file(s)" });

        foreach (var input in inputs)
        {
            ct.ThrowIfCancellationRequested();
            var fileResult = await RunFileAsync(
                profile, profileDir, input, result, resultMode, resultRoot,
                request.IgnoredWarnings, request.LocationOverrides, decision, Emit, ct);
            result.Files.Add(fileResult);
            if (result.Status is RunStatus.WaitingForUser or RunStatus.Blocked && !(request.ContinueOnError ?? profile.Defaults.ContinueOnError))
                break;
        }

        result.EndedAt = DateTimeOffset.Now;
        result.Status = CombineStatus(result);
        result.Artifacts = result.Files.SelectMany(x => x.Artifacts).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
        if (result.Status == RunStatus.Running) result.Status = RunStatus.Succeeded;
        await Emit(new RunEvent { Kind = "run-finished", Message = $"{result.Status}" });
        await File.WriteAllTextAsync(Path.Combine(result.RunDirectory, "run.json"),
            JsonSerializer.Serialize(result, JsonOptions), ct);
        await File.WriteAllTextAsync(Path.Combine(result.RunDirectory, "state.json"),
            JsonSerializer.Serialize(new { result.RunId, result.Status, result.StartedAt, result.EndedAt, files = result.Files.Select(x => new { x.InputPath, x.Status, x.WorkDirectory }) }, JsonOptions), ct);
        return result;
    }

    private async Task<FileRunResult> RunFileAsync(
        ProfilePackage profile, string profileDir, string input, RunResult run, string resultMode, string resultRoot,
        IReadOnlySet<string> requestIgnoredWarnings,
        IReadOnlyDictionary<string, string> locationOverrides,
        IErrorDecisionProvider decision, Func<RunEvent, Task> emit, CancellationToken ct)
    {
        var index = run.Files.Count + 1;
        var stem = Path.GetFileNameWithoutExtension(input);
        var work = resultMode == "relative"
            ? Path.Combine(Path.GetDirectoryName(input)!, resultRoot, run.RunId, $"{index:000}_{Safe(stem)}")
            : Path.Combine(run.RunDirectory, $"{index:000}_{Safe(stem)}");
        Directory.CreateDirectory(work);
        var copiedInput = Path.Combine(work, string.IsNullOrWhiteSpace(profile.Defaults.InputName)
            ? Path.GetFileName(input) : profile.Defaults.InputName);
        if (profile.Defaults.InputMode.Equals("copy", StringComparison.OrdinalIgnoreCase))
            File.Copy(input, copiedInput, overwrite: true);
        else
            copiedInput = input;

        var result = new FileRunResult { InputPath = input, WorkDirectory = work, Status = RunStatus.Running };
        var workflowValidation = ValidateWorkflowForInput(
            profile, profileDir, input, work, run.RunId, locationOverrides);
        var ignoredWarnings = new HashSet<string>(requestIgnoredWarnings, StringComparer.OrdinalIgnoreCase);
        ignoredWarnings.UnionWith(profile.Validation.IgnoreWarnings);
        var blockingIssues = workflowValidation.Issues.Where(x =>
            x.Severity == "error" ||
            x.Severity == "warning" && !ignoredWarnings.Contains(x.Code)).ToList();
        if (blockingIssues.Count > 0)
            throw new WorkflowValidationException(blockingIssues);
        var guiSession = new GuiSessionState();
        var ctx = new VariableContext
        {
            InputPath = copiedInput,
            WorkDirectory = work,
            OutputDirectory = run.RunDirectory,
            ProfileDirectory = profileDir,
            RunId = run.RunId,
            FileStem = stem,
            Extension = Path.GetExtension(input)
        };
        foreach (var pair in workflowValidation.ResolvedLocations)
            result.ResolvedLocations[pair.Key] = pair.Value;
        foreach (var pair in workflowValidation.ResolvedBindings)
            result.ResolvedBindings[pair.Key] = new Dictionary<string, string>(
                pair.Value, StringComparer.OrdinalIgnoreCase);
        foreach (var warning in workflowValidation.Issues.Where(x => x.Severity == "warning"))
            await emit(new RunEvent
            {
                File = input,
                Kind = ignoredWarnings.Contains(warning.Code)
                    ? "validation-warning-ignored"
                    : "validation-warning",
                Message = FormatValidationIssue(warning)
            });
        await emit(new RunEvent { File = input, Kind = "file-started", Message = "file started" });

        var workflowSteps = new List<(ProfileStep Step, RouterPlan? InlineRouter)>();
        if (profile.RouterPlan is { Stages.Count: > 0 })
        {
            workflowSteps.Add((
                new ProfileStep
                {
                    Id = "router-plan",
                    Name = "Legacy inline Router",
                    Kind = "router",
                    Enabled = true
                },
                profile.RouterPlan));
        }
        workflowSteps.AddRange(profile.Steps.Where(x => x.Enabled).Select(x => (x, (RouterPlan?)null)));

        for (var i = 0; i < workflowSteps.Count; i++)
        {
            ct.ThrowIfCancellationRequested();
            var (step, inlineRouter) = workflowSteps[i];
            result.CurrentStep = step.Id;
            var stepResult = await RunStepAsync(
                profile, profileDir, step, ctx, guiSession, decision, emit, ct,
                inlineRouter, workflowValidation.ResolvedLocations);
            result.Steps.Add(stepResult);
            RecordRouterResult(result, stepResult);

            if (stepResult.Status is StepStatus.Failed)
            {
                var error = new ErrorEvent
                {
                    RunId = run.RunId,
                    File = input,
                    Step = step.Id,
                    Category = string.IsNullOrWhiteSpace(stepResult.Message) ? ErrorCategories.Internal : Classify(stepResult.Message),
                    Code = step.Kind.Equals("router", StringComparison.OrdinalIgnoreCase) ? "ROUTER_FAILED" : "STEP_FAILED",
                    Severity = "error",
                    Source = step.Kind,
                    Message = stepResult.Message ?? "Step failed"
                };
                var (rule, allowed) = _errorEngine.Decide(profile.ErrorPolicy, error);
                error.AllowedActions = allowed;
                run.Errors.Add(error);
                await emit(new RunEvent { File = input, Step = step.Id, Kind = "error", Message = error.Message, Error = error });
                var decisionResult = await decision.DecideAsync(error, allowed, ct);
                error.ChosenAction = decisionResult.Action;
                await emit(new RunEvent { File = input, Step = step.Id, Kind = "error-decision", Message = decisionResult.Action, Error = error });
                var action = decisionResult.Action;

                if (action == ErrorActions.RetryStep && stepResult.Attempt <= Math.Max(step.MaxRetries, rule.MaxRetries))
                {
                    i--;
                    continue;
                }
                if (action == ErrorActions.ContinueProfile || action == ErrorActions.MarkReview || action == ErrorActions.SkipStep)
                {
                    if (action == ErrorActions.MarkReview)
                    {
                        stepResult.Status = StepStatus.Warning;
                        result.Status = RunStatus.Warning;
                    }
                    else if (action == ErrorActions.SkipStep)
                    {
                        stepResult.Status = StepStatus.Skipped;
                    }
                    continue;
                }
                if (action == ErrorActions.RunRecovery && !string.IsNullOrWhiteSpace(rule.RecoveryStep))
                {
                    var recovery = profile.Steps.FirstOrDefault(x => x.Id == rule.RecoveryStep);
                    if (recovery is not null)
                    {
                        var rr = await RunStepAsync(
                            profile, profileDir, recovery, ctx, guiSession, decision, emit, ct,
                            resolvedLocations: workflowValidation.ResolvedLocations);
                        result.Steps.Add(rr);
                        RecordRouterResult(result, rr);
                        if (rr.Status == StepStatus.Succeeded) { continue; }
                    }
                }
                if (action == ErrorActions.PauseForUser)
                {
                    result.Status = RunStatus.WaitingForUser;
                    run.Status = RunStatus.WaitingForUser;
                    error.Resolved = false;
                    break;
                }
                if (action == ErrorActions.AbortRun)
                {
                    result.Status = RunStatus.Failed;
                    run.Status = RunStatus.Blocked;
                    error.Resolved = true;
                    break;
                }
                if (action == ErrorActions.SkipFile)
                {
                    result.Status = RunStatus.Warning;
                    break;
                }
            }
            else if (stepResult.Status == StepStatus.Warning)
            {
                result.Status = RunStatus.Warning;
            }
        }

        result.EndedAt = DateTimeOffset.Now;
        if (result.Status == RunStatus.Running) result.Status = RunStatus.Succeeded;
        foreach (var s in result.Steps) result.Artifacts.AddRange(s.Artifacts.Select(x => Path.Combine(work, x)));
        result.Artifacts = result.Artifacts.Distinct(StringComparer.OrdinalIgnoreCase).ToList();
        await emit(new RunEvent { File = input, Kind = "file-finished", Message = result.Status.ToString() });
        return result;
    }

    private Task<StepRunResult> RunStepAsync(
        ProfilePackage profile,
        string profileDir,
        ProfileStep step,
        VariableContext ctx,
        GuiSessionState guiSession,
        IErrorDecisionProvider decision,
        Func<RunEvent, Task> emit,
        CancellationToken ct,
        RouterPlan? inlineRouter = null,
        IReadOnlyDictionary<string, string>? resolvedLocations = null)
    {
        if (inlineRouter is not null)
            return RunRouterStepAsync(profile, step, ctx, emit, ct, inlineRouter);
        if (step.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase))
            return RunPluginStepAsync(profile, step, ctx, resolvedLocations, emit, ct);
        return step.Kind.Equals("router", StringComparison.OrdinalIgnoreCase)
            ? RunRouterStepAsync(profile, step, ctx, emit, ct)
            : RunOneStepAsync(profile, profileDir, step, ctx, guiSession, decision, emit, ct);
    }

    private Task<StepRunResult> RunPluginStepAsync(
        ProfilePackage profile,
        ProfileStep step,
        VariableContext ctx,
        IReadOnlyDictionary<string, string>? resolvedLocations,
        Func<RunEvent, Task> emit,
        CancellationToken ct)
    {
        if (_pluginStore is null)
            return Task.FromResult(FailedStep(step, "Plugin store is not configured."));
        PluginDefinition plugin;
        try { plugin = _pluginStore.Load(step.Plugin); }
        catch (Exception ex) { return Task.FromResult(FailedStep(step, ex.GetBaseException().Message)); }
        if (!plugin.Runner.Equals("router", StringComparison.OrdinalIgnoreCase))
            return Task.FromResult(FailedStep(
                step, $"Plugin runner '{plugin.Runner}' is not implemented."));
        var input = ResolveBinding(step, plugin, "INPUT", resolvedLocations);
        var output = ResolveBinding(step, plugin, "OUTPUT", resolvedLocations);
        if (input is null || output is null)
            return Task.FromResult(FailedStep(
                step, "Router plugin requires bound INPUT and OUTPUT ports."));
        return RunRouterStepAsync(profile, step, ctx, emit, ct, null, input, output);
    }

    private static string? ResolveBinding(
        ProfileStep step,
        PluginDefinition plugin,
        string port,
        IReadOnlyDictionary<string, string>? resolvedLocations)
    {
        if (!plugin.Inputs.ContainsKey(port) && !plugin.Outputs.ContainsKey(port))
            return null;
        if (!step.Bindings.TryGetValue(port, out var variable) ||
            string.IsNullOrWhiteSpace(variable))
            return null;
        return resolvedLocations?.GetValueOrDefault(variable);
    }

    private async Task<StepRunResult> RunRouterStepAsync(
        ProfilePackage profile,
        ProfileStep step,
        VariableContext ctx,
        Func<RunEvent, Task> emit,
        CancellationToken ct,
        RouterPlan? inlineRouter = null,
        string? inputPath = null,
        string? outputDirectory = null)
    {
        var output = new StepRunResult
        {
            StepId = step.Id,
            Name = step.Name,
            RouterId = string.IsNullOrWhiteSpace(step.Config) ? step.RouterId : step.Config,
            Status = StepStatus.Running
        };
        var maxAttempts = Math.Max(1, step.MaxRetries + 1);
        for (var attempt = 0; attempt < maxAttempts; attempt++)
        {
            output.Attempt = attempt + 1;
            await emit(new RunEvent
            {
                File = inputPath ?? ctx.InputPath,
                Step = step.Id,
                Kind = "step-started",
                Message = $"router {output.RouterId} attempt {attempt + 1}"
            });
            var t0 = DateTime.UtcNow;
            try
            {
                if (_routerRunner is null)
                    throw new InvalidOperationException("Router runner is not configured.");

                RouterPlan plan;
                if (inlineRouter is not null)
                {
                    plan = inlineRouter;
                }
                else
                {
                    if (_routerStore is null)
                        throw new InvalidOperationException("Router store is not configured.");
                    var configId = !string.IsNullOrWhiteSpace(step.ConfigUid)
                        ? step.ConfigUid
                        : string.IsNullOrWhiteSpace(step.Config) ? step.RouterId : step.Config;
                    if (string.IsNullOrWhiteSpace(configId))
                        throw new InvalidOperationException($"Router step '{step.Id}' has no router config.");
                    var router = _routerStore.Load(configId);
                    var validation = _validator.ValidateRouter(router);
                    if (!validation.IsValid)
                        throw new InvalidDataException(string.Join(
                            Environment.NewLine,
                            validation.Issues.Where(x => x.Severity == "error").Select(x => x.Message)));
                    plan = router.ToPlan();
                }

                var actualInput = inputPath ?? ctx.InputPath;
                var actualOutput = outputDirectory ?? ctx.WorkDirectory;
                try
                {
                    Directory.CreateDirectory(actualOutput);
                }
                catch (Exception ex)
                {
                    throw new InvalidDataException(
                        $"ERROR E V002: Router output directory cannot be created: {actualOutput}. " +
                        ex.GetBaseException().Message,
                        ex);
                }
                var rr = await _routerRunner.RunAsync(
                    plan, profile.Defaults, actualInput, actualOutput, ct);
                var resultName = File.Exists(Path.Combine(actualOutput, "router-result.json"))
                    ? $"router-{Safe(step.Id)}-result.json"
                    : "router-result.json";
                var routerResultPath = Path.Combine(actualOutput, resultName);
                await File.WriteAllTextAsync(
                    routerResultPath, JsonSerializer.Serialize(rr, JsonOptions), ct);
                if (!rr.Artifacts.Contains(routerResultPath, StringComparer.OrdinalIgnoreCase))
                    rr.Artifacts.Add(routerResultPath);

                output.RouterResult = rr;
                output.Seconds = Math.Round((DateTime.UtcNow - t0).TotalSeconds, 2);
                output.ExitCode = rr.ExitCode;
                output.Message =
                    $"router={output.RouterId} status={rr.Status} completion={rr.Completion} " +
                    $"unconnected={rr.Unconnected} vias={rr.Vias} product={rr.SelectedProduct ?? "unknown"} " +
                    $"productVerified={rr.ProductSelectionVerified}";
                output.Artifacts = rr.Artifacts.ToList();
                output.Status = rr.Status switch
                {
                    "success" => StepStatus.Succeeded,
                    "partial" => StepStatus.Warning,
                    "timeout" => StepStatus.Failed,
                    _ => StepStatus.Failed
                };
            }
            catch (OperationCanceledException) { throw; }
            catch (Exception ex)
            {
                output.Seconds = Math.Round((DateTime.UtcNow - t0).TotalSeconds, 2);
                output.Status = StepStatus.Failed;
                output.Message = ex.GetBaseException().Message;
            }

            await emit(new RunEvent
            {
                File = inputPath ?? ctx.InputPath,
                Step = step.Id,
                Kind = "step-finished",
                Message = $"{output.Status} in {output.Seconds}s {output.Message}"
            });
            if (output.Status is StepStatus.Succeeded or StepStatus.Warning) return output;
            if (attempt + 1 >= maxAttempts) break;
        }
        return output;
    }

    private WorkflowValidationResult ValidateWorkflowForInput(
        ProfilePackage profile,
        string profileDirectory,
        string input,
        string workDirectory,
        string runId,
        IReadOnlyDictionary<string, string>? locationOverrides = null)
    {
        if (_pluginStore is null || _routerStore is null)
            return new WorkflowValidationResult();
        return _workflowValidator.Validate(
            profile,
            _pluginStore,
            _routerStore,
            profileDirectory,
            Path.GetFullPath(input),
            workDirectory,
            runId,
            locationOverrides);
    }

    private static StepRunResult FailedStep(ProfileStep step, string message) => new()
    {
        StepId = step.Id,
        Name = step.Name,
        Status = StepStatus.Failed,
        Message = message
    };

    private static string FormatValidationIssue(ValidationIssue issue) =>
        $"{(issue.Severity == "error" ? "ERROR E" : "WARNING W")} {issue.Code}: {issue.Message}";

    private static void RecordRouterResult(FileRunResult result, StepRunResult stepResult)
    {
        if (stepResult.RouterResult is null) return;
        result.RouterResult ??= stepResult.RouterResult;
        result.RouterResults.Add(stepResult.RouterResult);
        result.Artifacts.AddRange(stepResult.RouterResult.Artifacts);
    }

    private async Task<StepRunResult> RunOneStepAsync(
        ProfilePackage profile, string profileDir, ProfileStep step, VariableContext ctx, GuiSessionState guiSession,
        IErrorDecisionProvider decision, Func<RunEvent, Task> emit, CancellationToken ct)
    {
        var output = new StepRunResult { StepId = step.Id, Name = step.Name, Status = StepStatus.Running };
        var maxAttempts = Math.Max(1, step.MaxRetries + 1);
        for (var attempt = 0; attempt < maxAttempts; attempt++)
        {
            output.Attempt = attempt + 1;
            await emit(new RunEvent { File = ctx.InputPath, Step = step.Id, Kind = "step-started", Message = $"attempt {attempt + 1}" });
            var t0 = DateTime.UtcNow;
            var r = await _stepRunner.RunAsync(profile, step, profileDir, ctx.WorkDirectory, ctx, profile.Defaults, guiSession, ct);
            output.Seconds = Math.Round((DateTime.UtcNow - t0).TotalSeconds, 2);
            output.ExitCode = r.ExitCode;
            output.Message = r.Message;
            output.Artifacts = r.Artifacts;
            output.Status = r.Success ? (r.Warning ? StepStatus.Warning : StepStatus.Succeeded) : StepStatus.Failed;
            await emit(new RunEvent
            {
                File = ctx.InputPath, Step = step.Id, Kind = "step-finished",
                Message = $"{output.Status} in {output.Seconds}s {r.Message}"
            });
            if (output.Status is StepStatus.Succeeded or StepStatus.Warning) return output;
            if (attempt + 1 >= maxAttempts) break;
        }
        return output;
    }

    private static RunStatus CombineStatus(RunResult run)
    {
        if (run.Files.Any(x => x.Status == RunStatus.WaitingForUser)) return RunStatus.WaitingForUser;
        if (run.Files.Any(x => x.Status == RunStatus.Failed)) return RunStatus.Failed;
        if (run.Files.Any(x => x.Status == RunStatus.Blocked)) return RunStatus.Blocked;
        if (run.Files.Any(x => x.Status == RunStatus.Cancelled)) return RunStatus.Cancelled;
        if (run.Files.Any(x => x.Status == RunStatus.Warning)) return RunStatus.Warning;
        return RunStatus.Succeeded;
    }

    private static string Classify(string message)
    {
        if (message.Contains("license", StringComparison.OrdinalIgnoreCase)) return ErrorCategories.License;
        if (System.Text.RegularExpressions.Regex.IsMatch(message, "version|upgrade|convert|升级|转换", System.Text.RegularExpressions.RegexOptions.IgnoreCase))
            return ErrorCategories.VersionIssue;
        if (message.Contains("timeout", StringComparison.OrdinalIgnoreCase)) return ErrorCategories.Timeout;
        if (message.Contains("not found", StringComparison.OrdinalIgnoreCase)) return ErrorCategories.MissingFile;
        if (message.Contains("window", StringComparison.OrdinalIgnoreCase)) return ErrorCategories.DialogUnknown;
        return ErrorCategories.Internal;
    }

    private static string Safe(string stem) =>
        string.Concat(stem.Select(c => char.IsLetterOrDigit(c) || c is '-' or '_' ? c : '_'));
}
