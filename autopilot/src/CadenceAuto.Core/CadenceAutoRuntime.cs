using CadenceAuto.Core.Services;

namespace CadenceAuto.Core;

public sealed class CadenceAutoRuntime
{
    public CadenceAutoRuntime(
        ProfileStore store,
        RouterStore routers,
        PluginStore plugins,
        ProfileValidator validator,
        WorkflowValidator workflowValidator,
        MaaRuntimeService maa,
        NativeBridge native, StepRunner steps, RunService runs, DoctorService doctor,
        GuiAutomationService? gui = null, IRouterRunner? routerRunner = null)
    {
        Store = store;
        Routers = routers;
        Plugins = plugins;
        Validator = validator;
        WorkflowValidator = workflowValidator;
        Maa = maa;
        Native = native;
        Steps = steps;
        Runs = runs;
        Doctor = doctor;
        Gui = gui ?? new GuiAutomationService(native, new MaaVisionService());
        RouterRunner = routerRunner;
    }

    public ProfileStore Store { get; }
    public RouterStore Routers { get; }
    public PluginStore Plugins { get; }
    public ProfileValidator Validator { get; }
    public WorkflowValidator WorkflowValidator { get; }
    public MaaRuntimeService Maa { get; }
    public NativeBridge Native { get; }
    public StepRunner Steps { get; }
    public RunService Runs { get; }
    public DoctorService Doctor { get; }
    public GuiAutomationService Gui { get; }
    public IRouterRunner? RouterRunner { get; }

    public static CadenceAutoRuntime Create(
        string? profilesRoot = null,
        string? agentPath = null,
        string? routersRoot = null,
        string? pluginsRoot = null)
    {
        var store = new ProfileStore(profilesRoot);
        var resolvedRoutersRoot = routersRoot
            ?? Environment.GetEnvironmentVariable("CADENCE_ROUTERS")
            ?? Path.Combine(Directory.GetParent(store.ProfilesRoot)?.FullName ?? store.ProfilesRoot, "routers");
        var routers = new RouterStore(resolvedRoutersRoot);
        var resolvedPluginsRoot = pluginsRoot
            ?? Environment.GetEnvironmentVariable("CADENCE_PLUGINS")
            ?? Path.Combine(Directory.GetParent(store.ProfilesRoot)?.FullName ?? store.ProfilesRoot, "plugins");
        var plugins = new PluginStore(resolvedPluginsRoot);
        var validator = new ProfileValidator();
        var workflowValidator = new WorkflowValidator();
        var maa = new MaaRuntimeService();
        var native = new NativeBridge(agentPath);
        var compiler = new ProfileCompiler();
        var steps = new StepRunner(maa, compiler, native);
        var router = new RouterRunner(native);
        var runs = new RunService(store, validator, steps, router, routers, plugins, workflowValidator);
        var doctor = new DoctorService(store, routers, plugins, native, maa, validator, workflowValidator);
        var gui = new GuiAutomationService(native, new MaaVisionService());
        return new CadenceAutoRuntime(
            store, routers, plugins, validator, workflowValidator,
            maa, native, steps, runs, doctor, gui, router);
    }
}
