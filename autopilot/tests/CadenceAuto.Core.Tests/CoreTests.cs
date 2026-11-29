using CadenceAuto.Core.Models;
using CadenceAuto.Core.Services;
using System.Text.Json.Nodes;

namespace CadenceAuto.Core.Tests;

public sealed class CoreTests
{
    [Fact]
    public void Validator_Detects_Missing_Entry()
    {
        var profile = new ProfilePackage
        {
            Id = "test",
            Name = "test",
            Steps =
            [
                new ProfileStep { Id = "s1", Name = "s1", Kind = "maa", Entry = "missing" }
            ]
        };
        var result = new ProfileValidator().Validate(profile);
        Assert.False(result.IsValid);
        Assert.Contains(result.Issues, x => x.Code == "STEP_ENTRY");
    }

    [Fact]
    public void Validator_Accepts_Minimal_Cli_Profile()
    {
        var profile = new ProfilePackage
        {
            Id = "test",
            Name = "test",
            Steps =
            [
                new ProfileStep { Id = "s1", Name = "s1", Kind = "cli", Tool = "cmd.exe" }
            ]
        };
        var result = new ProfileValidator().Validate(profile);
        Assert.True(result.IsValid);
    }

    [Fact]
    public void ErrorPolicy_Picks_Lowest_Priority_Number()
    {
        var policy = new ErrorPolicy
        {
            Rules =
            [
                new ErrorRule { Id = "later", Priority = 50, Category = ErrorCategories.Timeout, DefaultAction = ErrorActions.SkipFile, AllowedActions = [ErrorActions.SkipFile] },
                new ErrorRule { Id = "first", Priority = 5, Category = ErrorCategories.Timeout, DefaultAction = ErrorActions.RetryStep, AllowedActions = [ErrorActions.RetryStep] }
            ]
        };
        var (rule, allowed) = new ErrorPolicyEngine().Decide(policy, new ErrorEvent
        {
            Category = ErrorCategories.Timeout,
            Message = "timeout"
        });
        Assert.Equal("first", rule.Id);
        Assert.Equal(ErrorActions.RetryStep, rule.DefaultAction);
        Assert.Contains(ErrorActions.RetryStep, allowed);
    }

    [Fact]
    public void Variables_Resolve_All_Context_Keys()
    {
        var ctx = new VariableContext
        {
            InputPath = "in.brd",
            WorkDirectory = "work",
            OutputDirectory = "out",
            ProfileDirectory = "profile",
            RunId = "run",
            FileStem = "board",
            Extension = ".brd"
        };
        var text = "${input}|${workdir}|${output}|${profile}|${run_id}|${file_stem}|${ext}";
        var result = new VariableResolver().Resolve(text, ctx);
        Assert.Equal("in.brd|work|out|profile|run|board|.brd", result);
    }

    [Fact]
    public async Task RunService_Processes_Multiple_Files()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-autopilot-test-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var profiles = Path.Combine(root, "profiles");
        var inputs = Path.Combine(root, "input");
        Directory.CreateDirectory(profiles);
        Directory.CreateDirectory(inputs);
        File.WriteAllText(Path.Combine(inputs, "a.brd"), "a");
        File.WriteAllText(Path.Combine(inputs, "b.brd"), "b");
        var profile = new ProfilePackage
        {
            Id = "copy-profile",
            Name = "copy",
            Defaults = new ProfileDefaults { InputName = "design.brd", OutputDirectory = Path.Combine(root, "runs") },
            AppliesTo = [".brd"],
            Steps =
            [
                new ProfileStep
                {
                    Id = "copy",
                    Name = "copy",
                    Kind = "cli",
                    Tool = Path.Combine(Environment.SystemDirectory, "cmd.exe"),
                    Args = ["/c", "copy", "/y", "design.brd", "copy.bin"],
                    Expect = ["copy.bin"]
                }
            ]
        };
        new ProfileStore(profiles).Save(profile);
        var runtime = CadenceAutoRuntime.Create(profiles, Path.Combine(root, "missing-agent.exe"));
        var result = await runtime.Runs.RunAsync(new RunRequest
        {
            ProfileId = "copy-profile",
            Inputs = [Path.Combine(inputs, "a.brd"), Path.Combine(inputs, "b.brd")]
        });
        Assert.Equal(2, result.Files.Count);
        Assert.All(result.Files, x => Assert.Equal(RunStatus.Succeeded, x.Status));
        Assert.All(result.Files, x => Assert.Contains("copy.bin", x.Artifacts.Select(Path.GetFileName)));
    }

    [Fact]
    public void RouterCompiler_EmitsTypedStages()
    {
        var plan = new RouterPlan
        {
            Stages =
            [
                new RouterStage { Id = "setup", Kind = "setup", Params = new() { ["clearance"] = "7", ["width"] = "7", ["grid"] = "smart" } },
                new RouterStage { Id = "fanout", Kind = "fanout", Params = new() { ["passes"] = "5" } },
                new RouterStage { Id = "route", Kind = "route", Params = new() { ["passes"] = "25" } },
                new RouterStage { Id = "clean", Kind = "clean", Params = new() { ["passes"] = "2" } },
                new RouterStage { Id = "output", Kind = "output", Params = new() { ["routes"] = "final.rte", ["status"] = "final.sts" } }
            ]
        };
        var text = new RouterCompiler().Compile(plan).DoText;
        Assert.Contains("rule pcb (clearance 7", text);
        Assert.Contains("fanout 5", text);
        Assert.Contains("route 25", text);
        Assert.Contains("clean 2", text);
        Assert.Contains("write routes final.rte", text);
    }

    [Fact]
    public void RouterReportParser_ParsesStatus()
    {
        var path = Path.Combine(Path.GetTempPath(), "router-" + Guid.NewGuid().ToString("N") + ".sts");
        File.WriteAllText(path, """
            Completion = 100.00% Unconnections = 0
            Total Vias=193
            Ratio Actual / Manhattan= 1.0625
            | Bus      |  0|     0|     0|   0|  149|    0|    0|   0|   |  0:00:00|  0:00:00|
            | Fanout   |  1|     0|     0|   0|  203|  197|    0|   0|   |  0:00:00|  0:00:00|
            | Route    |  2|   425|   111|   0|    0|  201|    0|   0|  0|  0:00:01|  0:00:01|
            """);
        var result = RouterReportParser.Parse(path);
        Assert.Equal(100, result.Completion);
        Assert.Equal(0, result.Unconnected);
        Assert.Equal(193, result.Vias);
        Assert.Equal(1.0625, result.ActualManhattanRatio);
        Assert.Equal(3, result.Passes.Count);
        Assert.Equal(197, result.Passes[1].Vias);
    }

    [Fact]
    public void RouterCompiler_BusStageUsesInstalledTutorialSyntax()
    {
        var plan = new RouterPlan
        {
            Stages =
            [
                new RouterStage { Id = "bus", Kind = "bus", Params = new() { ["mode"] = "diagonal" } },
                new RouterStage { Id = "output", Kind = "output" }
            ]
        };
        var result = new RouterCompiler().Compile(plan);
        Assert.Contains("bus diagonal", result.DoText);
        Assert.Empty(result.Warnings);
    }

    [Fact]
    public void RouterCompiler_RawStageIsExplicitlyUnverified()
    {
        var plan = new RouterPlan
        {
            Stages =
            [
                new RouterStage { Id = "center", Kind = "center", RawLines = ["center wires"] },
                new RouterStage { Id = "output", Kind = "output" }
            ]
        };
        var result = new RouterCompiler().Compile(plan);
        Assert.Contains("center wires", result.DoText);
        Assert.Contains(result.Warnings, x => x.Contains("unverified-syntax"));
    }

    [Fact]
    public void RouterCompiler_UnverifiedStageWithoutRawFailsClosed()
    {
        var plan = new RouterPlan
        {
            Stages = [new RouterStage { Id = "miter", Kind = "miter" }]
        };
        var ex = Assert.Throws<InvalidOperationException>(() => new RouterCompiler().Compile(plan));
        Assert.Contains("--raw", ex.Message);
    }

    [Fact]
    public void Validator_Requires_Existing_Router_For_Router_Step()
    {
        var profile = new ProfilePackage
        {
            Id = "router-workflow",
            Name = "router workflow",
            Steps =
            [
                new ProfileStep
                {
                    Id = "route",
                    Name = "route",
                    Kind = "router",
                    RouterId = "missing-router"
                }
            ]
        };
        var routerIds = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "route-params" };
        var result = new ProfileValidator().Validate(profile, routerIds: routerIds);
        Assert.False(result.IsValid);
        Assert.Contains(result.Issues, x => x.Code == "ROUTER_REFERENCE");
    }

    [Fact]
    public void Builtin_RouterAutoroute_Workflow_References_Independent_Router()
    {
        var profiles = Path.Combine(AppContext.BaseDirectory, "profiles");
        var routers = new RouterStore(Path.Combine(AppContext.BaseDirectory, "routers"));
        var plugins = new PluginStore(Path.Combine(AppContext.BaseDirectory, "plugins"));
        var workflow = new ProfileStore(profiles).Load("router-autoroute");
        var router = routers.Load("router-autoroute");
        var step = Assert.Single(workflow.Steps, x =>
            x.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase));

        Assert.Equal("cadence.router", step.Plugin);
        Assert.Equal("router-autoroute", step.Config);
        Assert.Equal("INPUT", step.Bindings["INPUT"]);
        Assert.Equal("OUTPUT", step.Bindings["OUTPUT"]);
        Assert.DoesNotContain(workflow.Steps, x =>
            x.Id.Equals("autoroute", StringComparison.OrdinalIgnoreCase) &&
            x.Kind.Equals("cli", StringComparison.OrdinalIgnoreCase));
        Assert.NotEmpty(router.Stages);
        Assert.True(new ProfileValidator().Validate(
            workflow,
            routerIds: new HashSet<string>(StringComparer.OrdinalIgnoreCase) { router.Id }).IsValid);
        var validation = new WorkflowValidator().Validate(
            workflow,
            plugins,
            routers,
            Path.GetDirectoryName(new ProfileStore(profiles).ResolvePath(workflow.Id))!,
            Path.Combine(Path.GetTempPath(), "board.dsn"),
            Path.Combine(Path.GetTempPath(), "run"),
            "test");
        Assert.Empty(validation.Issues);
    }

    [Fact]
    public void WorkflowLocations_Resolve_Dependencies_And_Require_Absolute_Paths()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-locations-" + Guid.NewGuid().ToString("N"));
        var input = Path.Combine(root, "boards", "a.dsn");
        var workflow = new ProfilePackage
        {
            Id = "locations",
            Name = "locations",
            Locations = new(StringComparer.Ordinal)
            {
                ["OUTPUT"] = "${BOARD_DIR}/../output/${stem(INPUT)}",
                ["BOARD_DIR"] = "${parent(INPUT)}"
            },
            Steps =
            [
                new ProfileStep
                {
                    Id = "check",
                    Name = "check",
                    Kind = "check",
                    NativeArgs = new() { ["check"] = "file", ["path"] = "${input}" }
                }
            ]
        };
        var result = new WorkflowLocationResolver().Resolve(
            workflow, root, input, Path.Combine(root, "run"), "test");

        Assert.Empty(result.Issues);
        Assert.Equal(
            Path.GetFullPath(Path.Combine(root, "output", "a")),
            result.Resolved["OUTPUT"]);
        Assert.Equal(Path.GetFullPath(input), result.Resolved["INPUT"]);

        var overridden = new WorkflowLocationResolver().Resolve(
            workflow,
            root,
            input,
            Path.Combine(root, "run"),
            "test",
            new Dictionary<string, string>(StringComparer.Ordinal)
            {
                ["OUTPUT"] = "${BOARD_DIR}/override"
            });
        Assert.Equal(
            Path.GetFullPath(Path.Combine(root, "boards", "override")),
            overridden.Resolved["OUTPUT"]);
    }

    [Fact]
    public void WorkflowLocations_Report_Undefined_Cycle_And_Relative_Paths()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-location-errors-" + Guid.NewGuid().ToString("N"));
        var workflow = new ProfilePackage
        {
            Id = "bad-locations",
            Name = "bad locations",
            Locations = new(StringComparer.Ordinal)
            {
                ["A"] = "${B}",
                ["B"] = "${A}",
                ["UNDEFINED_USER"] = "${MISSING}",
                ["RELATIVE"] = "./output"
            }
        };
        var result = new WorkflowLocationResolver().Resolve(
            workflow, root, Path.Combine(root, "a.dsn"), Path.Combine(root, "run"), "test");

        Assert.Contains(result.Issues, x => x.Severity == "error" && x.Code == "V001");
        Assert.Contains(result.Issues, x => x.Severity == "warning" && x.Code == "V001");
        Assert.Contains(result.Issues, x => x.Severity == "error" && x.Code == "V004");
    }

    [Fact]
    public void Workflow_And_Router_Hidden_Uids_Survive_Rename()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-hidden-uid-" + Guid.NewGuid().ToString("N"));
        var profiles = Path.Combine(root, "profiles");
        var routers = Path.Combine(root, "routers");
        Directory.CreateDirectory(profiles);
        Directory.CreateDirectory(routers);
        var workflowStore = new ProfileStore(profiles);
        var routerStore = new RouterStore(routers);
        var workflow = new ProfilePackage
        {
            Id = "flow-old",
            Name = "flow",
            Steps =
            [
                new ProfileStep
                {
                    Id = "route",
                    Name = "route",
                    Kind = "plugin",
                    Plugin = "cadence.router",
                    Config = "route-old",
                    ConfigUid = "stable-router-uid"
                }
            ]
        };
        var router = new RouterDefinition
        {
            Uid = "stable-router-uid",
            Id = "route-old",
            Name = "route"
        };
        workflowStore.Save(workflow);
        routerStore.Save(router);

        workflow = workflowStore.Rename(workflow.Uid, "flow-new", "renamed flow");
        router = routerStore.Rename(router.Uid, "route-new", "renamed route");

        Assert.Equal("flow-new", workflowStore.Load(workflow.Uid).Id);
        Assert.Equal("route-new", routerStore.Load(router.Uid).Id);
        Assert.Equal("stable-router-uid", workflowStore.Load(workflow.Uid).Steps[0].ConfigUid);
        Assert.EndsWith(
            Path.Combine("flow-new", "profile.json"),
            workflowStore.ResolvePath("flow-new"));
        Assert.EndsWith(
            Path.Combine("route-new", "router.json"),
            routerStore.ResolvePath("route-new"));
    }

    [Fact]
    public void Legacy_Workflow_And_Router_Files_Get_Persisted_Uids()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-uid-migration-" + Guid.NewGuid().ToString("N"));
        var profileDir = Path.Combine(root, "profiles", "legacy-flow");
        var routerDir = Path.Combine(root, "routers", "legacy-router");
        Directory.CreateDirectory(profileDir);
        Directory.CreateDirectory(routerDir);
        var profilePath = Path.Combine(profileDir, "profile.json");
        var routerPath = Path.Combine(routerDir, "router.json");
        File.WriteAllText(profilePath, """
            {
              "schemaVersion": "1.0",
              "id": "legacy-flow",
              "name": "legacy flow",
              "steps": [
                { "id": "check", "name": "check", "kind": "check" }
              ]
            }
            """);
        File.WriteAllText(routerPath, """
            {
              "schemaVersion": "1.0",
              "id": "legacy-router",
              "name": "legacy router",
              "stages": []
            }
            """);

        var workflow = new ProfileStore(Path.Combine(root, "profiles")).Load("legacy-flow");
        var router = new RouterStore(Path.Combine(root, "routers")).Load("legacy-router");

        Assert.False(string.IsNullOrWhiteSpace(workflow.Uid));
        Assert.False(string.IsNullOrWhiteSpace(router.Uid));
        Assert.Contains(workflow.Uid, File.ReadAllText(profilePath));
        Assert.Contains(router.Uid, File.ReadAllText(routerPath));
    }

    [Fact]
    public void WorkflowValidator_Reports_Port_Type_And_Binding_Warnings()
    {
        var profiles = Path.Combine(AppContext.BaseDirectory, "profiles");
        var routers = new RouterStore(Path.Combine(AppContext.BaseDirectory, "routers"));
        var plugins = new PluginStore(Path.Combine(AppContext.BaseDirectory, "plugins"));
        var workflow = new ProfileStore(profiles).Load("router-autoroute");
        workflow.Steps[0].Bindings.Remove("OUTPUT");
        var validation = new WorkflowValidator().Validate(
            workflow,
            plugins,
            routers,
            Path.GetDirectoryName(new ProfileStore(profiles).ResolvePath(workflow.Id))!,
            Path.Combine(Path.GetTempPath(), "board.brd"),
            Path.Combine(Path.GetTempPath(), "run"),
            "test");

        Assert.Contains(validation.Issues, x => x.Severity == "warning" && x.Code == "F001");
        Assert.Contains(validation.Issues, x => x.Severity == "warning" && x.Code == "P001");
    }

    [Fact]
    public async Task Workflow_Router_Step_Reads_Live_Router_Definition()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-router-ref-" + Guid.NewGuid().ToString("N"));
        var profiles = Path.Combine(root, "profiles");
        var routers = Path.Combine(root, "routers");
        var inputs = Path.Combine(root, "input");
        Directory.CreateDirectory(profiles);
        Directory.CreateDirectory(routers);
        Directory.CreateDirectory(inputs);
        var input = Path.Combine(inputs, "board.dsn");
        File.WriteAllText(input, "dsn");

        var profile = new ProfilePackage
        {
            Id = "board-flow",
            Name = "board flow",
            Defaults = new ProfileDefaults
            {
                InputName = "design.dsn",
                OutputDirectory = Path.Combine(root, "runs")
            },
            Steps =
            [
                new ProfileStep
                {
                    Id = "before-route",
                    Name = "before route",
                    Kind = "check",
                    NativeArgs = new() { ["check"] = "file", ["path"] = "${input}" }
                },
                new ProfileStep
                {
                    Id = "route",
                    Name = "route",
                    Kind = "router",
                    RouterId = "route-params"
                },
                new ProfileStep
                {
                    Id = "after-route",
                    Name = "after route",
                    Kind = "check",
                    NativeArgs = new() { ["check"] = "file", ["path"] = "${input}" }
                }
            ]
        };
        var routerStore = new RouterStore(routers);
        var router = new RouterDefinition
        {
            Id = "route-params",
            Name = "route params",
            ProductChoice = "Allegro PCB Router",
            Stages =
            [
                new RouterStage { Id = "route", Kind = "route", Params = new() { ["passes"] = "25" } },
                new RouterStage { Id = "output", Kind = "output" }
            ]
        };
        new ProfileStore(profiles).Save(profile);
        routerStore.Save(router);

        var runner = new CapturingRouterRunner();
        var native = new NativeBridge(Path.Combine(root, "missing-agent.exe"));
        var stepRunner = new StepRunner(new MaaRuntimeService(), new ProfileCompiler(), native);
        var service = new RunService(
            new ProfileStore(profiles), new ProfileValidator(), stepRunner, runner, routerStore);

        var first = await service.RunAsync(new RunRequest
        {
            ProfileId = profile.Id,
            Inputs = [input]
        });
        router.ProductChoice = "Allegro PCB Router 6U";
        routerStore.Save(router);
        var second = await service.RunAsync(new RunRequest
        {
            ProfileId = profile.Id,
            Inputs = [input]
        });

        Assert.Equal(RunStatus.Succeeded, first.Status);
        Assert.Equal(RunStatus.Succeeded, second.Status);
        Assert.Equal(2, runner.Plans.Count);
        Assert.Equal("Allegro PCB Router", runner.Plans[0].ProductChoice);
        Assert.Equal("Allegro PCB Router 6U", runner.Plans[1].ProductChoice);
        Assert.Equal(
            ["before-route", "route", "after-route"],
            second.Files[0].Steps.Select(x => x.StepId));
    }

    [Fact]
    public async Task Workflow_Plugin_Binding_Passes_Resolved_Input_And_Output()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-plugin-binding-" + Guid.NewGuid().ToString("N"));
        var profiles = Path.Combine(root, "profiles");
        var routers = Path.Combine(root, "routers");
        var inputs = Path.Combine(root, "input");
        Directory.CreateDirectory(profiles);
        Directory.CreateDirectory(routers);
        Directory.CreateDirectory(inputs);
        var input = Path.Combine(inputs, "board.dsn");
        File.WriteAllText(input, "dsn");

        var workflow = new ProfilePackage
        {
            Id = "plugin-flow",
            Name = "plugin flow",
            Defaults = new ProfileDefaults
            {
                InputName = "design.dsn",
                OutputDirectory = Path.Combine(root, "runs")
            },
            Locations = new(StringComparer.Ordinal)
            {
                ["OUTPUT"] = "${RUN_DIR}/router"
            },
            Steps =
            [
                new ProfileStep
                {
                    Id = "route",
                    Name = "route",
                    Kind = "plugin",
                    Plugin = "cadence.router",
                    Config = "route-params",
                    Bindings = new(StringComparer.Ordinal)
                    {
                        ["INPUT"] = "INPUT",
                        ["OUTPUT"] = "OUTPUT"
                    }
                }
            ]
        };
        new ProfileStore(profiles).Save(workflow);
        var routerStore = new RouterStore(routers);
        routerStore.Save(new RouterDefinition
        {
            Id = "route-params",
            Name = "route params",
            Stages =
            [
                new RouterStage { Id = "route", Kind = "route", Params = new() { ["passes"] = "25" } },
                new RouterStage { Id = "output", Kind = "output" }
            ]
        });

        var runner = new CapturingRouterRunner();
        var native = new NativeBridge(Path.Combine(root, "missing-agent.exe"));
        var stepRunner = new StepRunner(new MaaRuntimeService(), new ProfileCompiler(), native);
        var service = new RunService(
            new ProfileStore(profiles),
            new ProfileValidator(),
            stepRunner,
            runner,
            routerStore,
            new PluginStore(Path.Combine(AppContext.BaseDirectory, "plugins")),
            new WorkflowValidator());

        var result = await service.RunAsync(new RunRequest
        {
            ProfileId = workflow.Id,
            Inputs = [input]
        });

        Assert.Equal(RunStatus.Succeeded, result.Status);
        Assert.Equal(Path.GetFullPath(input), runner.Inputs.Single());
        Assert.Equal(
            Path.GetFullPath(Path.Combine(result.Files[0].WorkDirectory, "router")),
            runner.OutputDirectories.Single());
        Assert.Equal(
            Path.GetFullPath(input),
            result.Files[0].ResolvedBindings["route"]["INPUT"]);
        Assert.Equal(
            Path.GetFullPath(Path.Combine(result.Files[0].WorkDirectory, "router")),
            result.Files[0].ResolvedBindings["route"]["OUTPUT"]);

        var wrongType = Path.Combine(inputs, "board.brd");
        File.WriteAllText(wrongType, "brd");
        var error = await Assert.ThrowsAsync<WorkflowValidationException>(() =>
            service.RunAsync(new RunRequest
            {
                ProfileId = workflow.Id,
                Inputs = [wrongType]
            }));
        Assert.Contains(error.Issues, x => x.Severity == "warning" && x.Code == "F001");

        var ignored = await service.RunAsync(new RunRequest
        {
            ProfileId = workflow.Id,
            Inputs = [wrongType],
            IgnoredWarnings = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "F001" }
        });
        Assert.Equal(RunStatus.Succeeded, ignored.Status);
    }

    [Fact]
    public void GuiElementSearch_IsCaseInsensitive_AndComposable()
    {
        NativeUiaElement[] elements =
        [
            new() { Name = "Open", AutomationId = "file.open", ControlType = "Button" },
            new() { Name = "Cancel", AutomationId = "dialog.cancel", ControlType = "Button" },
            new() { Name = "Open", AutomationId = "recent.open", ControlType = "MenuItem" }
        ];
        var matches = GuiAutomationService.FindElements(elements, name: "^open$",
            automationId: "recent", controlType: "menuitem");
        Assert.Single(matches);
        Assert.Equal("recent.open", matches[0].AutomationId);
    }

    [Fact]
    public void MaaVision_ReportsAvailableOcrOnlyWhenAllModelFilesExist()
    {
        var root = Path.Combine(Path.GetTempPath(), "cadence-vision-" + Guid.NewGuid().ToString("N"));
        var model = Path.Combine(root, "model", "ocr");
        Directory.CreateDirectory(model);
        var vision = new MaaVisionService(root);
        Assert.False(vision.IsOcrAvailable);
        File.WriteAllText(Path.Combine(model, "det.onnx"), "d");
        File.WriteAllText(Path.Combine(model, "rec.onnx"), "r");
        Assert.False(vision.IsOcrAvailable);
        File.WriteAllText(Path.Combine(model, "keys.txt"), "k");
        Assert.True(vision.IsOcrAvailable);
    }

    private sealed class CapturingRouterRunner : IRouterRunner
    {
        public List<RouterPlan> Plans { get; } = new();
        public List<string> Inputs { get; } = new();
        public List<string> OutputDirectories { get; } = new();

        public Task<RouterRunResult> RunAsync(
            RouterPlan plan,
            ProfileDefaults defaults,
            string dsnPath,
            string workDirectory,
            CancellationToken ct = default)
        {
            Plans.Add(plan);
            Inputs.Add(Path.GetFullPath(dsnPath));
            OutputDirectories.Add(Path.GetFullPath(workDirectory));
            return Task.FromResult(new RouterRunResult
            {
                Status = "success",
                Completion = 100,
                Unconnected = 0,
                Vias = 0,
                ExitCode = 0
            });
        }
    }
}
