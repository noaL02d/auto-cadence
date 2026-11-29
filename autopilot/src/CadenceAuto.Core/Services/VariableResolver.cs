using System.Text.RegularExpressions;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class VariableContext
{
    public string InputPath { get; init; } = "";
    public string WorkDirectory { get; init; } = "";
    public string OutputDirectory { get; init; } = "";
    public string ProfileDirectory { get; init; } = "";
    public string RunId { get; init; } = "";
    public string FileStem { get; init; } = "";
    public string Extension { get; init; } = "";
}

public sealed class VariableResolver
{
    private static readonly Regex Token = new(@"\$\{([a-zA-Z0-9_]+)\}", RegexOptions.Compiled);

    public string Resolve(string value, VariableContext context)
    {
        return Token.Replace(value, m => m.Groups[1].Value switch
        {
            "input" => context.InputPath,
            "workdir" => context.WorkDirectory,
            "output" => context.OutputDirectory,
            "profile" => context.ProfileDirectory,
            "run_id" => context.RunId,
            "file_stem" => context.FileStem,
            "ext" => context.Extension,
            _ => m.Value
        });
    }

    public List<string> Resolve(IEnumerable<string> values, VariableContext context) =>
        values.Select(x => Resolve(x, context)).ToList();

    public ProfileStep Resolve(ProfileStep step, VariableContext context) => new()
    {
        Id = step.Id,
        Name = Resolve(step.Name, context),
        Kind = step.Kind,
        RouterId = step.RouterId,
        Entry = step.Entry,
        Tool = Resolve(step.Tool, context),
        Args = Resolve(step.Args, context),
        Expect = Resolve(step.Expect, context),
        TimeoutSeconds = step.TimeoutSeconds,
        MaxRetries = step.MaxRetries,
        Enabled = step.Enabled,
        ContinueOnError = step.ContinueOnError,
        NativeArgs = step.NativeArgs.ToDictionary(k => k.Key, v => Resolve(v.Value, context), StringComparer.OrdinalIgnoreCase)
    };
}

