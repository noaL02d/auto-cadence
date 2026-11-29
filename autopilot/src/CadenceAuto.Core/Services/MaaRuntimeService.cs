using System.Text.Json;
using CadenceAuto.Core.Models;
using MaaFramework.Binding;

namespace CadenceAuto.Core.Services;

public sealed class MaaRuntimeStatus
{
    public bool Available { get; set; }
    public string Version { get; set; } = "";
    public string Error { get; set; } = "";
    public List<string> Windows { get; set; } = new();
}

public sealed class MaaRuntimeService
{
    public MaaRuntimeStatus Probe()
    {
        var status = new MaaRuntimeStatus();
        try
        {
            MaaGlobal.Shared.SetOption_StdoutLevel(LoggingLevel.Off);
            status.Version = NativeBindingContext.LibraryVersion;
            var windows = MaaToolkit.Shared.Desktop.Window.Find();
            status.Windows = windows.Where(x => !string.IsNullOrWhiteSpace(x.Name))
                .Select(x => $"{x.Name} [{x.ClassName}]")
                .Take(200)
                .ToList();
            status.Available = true;
        }
        catch (Exception ex)
        {
            status.Available = false;
            status.Error = ex.GetBaseException().Message;
        }
        return status;
    }

    public Task RunPipelineAsync(
        ProfilePackage profile,
        string resourceDirectory,
        string entry,
        string windowTitleRegex,
        ProfileDefaults defaults,
        CancellationToken ct = default)
    {
        return Task.Run(() =>
        {
            var windows = MaaToolkit.Shared.Desktop.Window.Find();
            var window = windows.FirstOrDefault(w =>
                System.Text.RegularExpressions.Regex.IsMatch(w.Name ?? "", windowTitleRegex,
                    System.Text.RegularExpressions.RegexOptions.IgnoreCase))
                ?? throw new InvalidOperationException($"No Maa window matched '{windowTitleRegex}'.");

            using var controller = window.ToWin32ControllerWith(
                Win32ScreencapMethods.Background,
                parseInputMode(defaults.InputMode),
                parseInputMode(defaults.InputMode),
                link: LinkOption.Start,
                check: CheckStatusOption.ThrowIfNotSucceeded);
            using var resource = new MaaResource(resourceDirectory);
            using var tasker = new MaaTasker
            {
                Controller = controller,
                Resource = resource,
                DisposeOptions = DisposeOptions.None
            };
            if (!tasker.IsInitialized) throw new InvalidOperationException("MaaTasker failed to initialize.");
            using var registration = ct.Register(() => { try { tasker.Stop(); } catch { } });
            tasker.AppendTask(entry).Wait().ThrowIfNot(MaaJobStatus.Succeeded);
        }, ct);
    }

    private static Win32InputMethod parseInputMode(string mode) =>
        mode.Equals("foreground", StringComparison.OrdinalIgnoreCase)
            ? Win32InputMethod.SendMessageWithWindowPos
            : Win32InputMethod.SendMessage;
}
