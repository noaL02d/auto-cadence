using System.Text.RegularExpressions;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class WorkflowLocationResolution
{
    public Dictionary<string, string> Resolved { get; } = new(StringComparer.Ordinal);
    public List<ValidationIssue> Issues { get; } = new();
    public HashSet<string> ReservedNames { get; } = new(StringComparer.Ordinal)
    {
        "INPUT", "RUN_DIR", "RUN_ID", "WORKFLOW_DIR"
    };
}

public sealed class WorkflowLocationResolver
{
    private static readonly Regex Token = new(@"\$\{([^{}]+)\}", RegexOptions.Compiled);

    public WorkflowLocationResolution Resolve(
        ProfilePackage workflow,
        string workflowDirectory,
        string? inputPath,
        string runDirectory,
        string runId,
        IReadOnlyDictionary<string, string>? overrides = null)
    {
        var result = new WorkflowLocationResolution();
        var locations = new Dictionary<string, string>(workflow.Locations, StringComparer.Ordinal);
        if (overrides is not null)
            foreach (var pair in overrides)
                locations[pair.Key] = pair.Value;
        var system = new Dictionary<string, string?>(StringComparer.Ordinal)
        {
            ["INPUT"] = string.IsNullOrWhiteSpace(inputPath) ? null : Path.GetFullPath(inputPath),
            ["RUN_DIR"] = Path.GetFullPath(runDirectory),
            ["RUN_ID"] = runId,
            ["WORKFLOW_DIR"] = Path.GetFullPath(workflowDirectory)
        };
        var resolving = new List<string>();
        var resolved = new Dictionary<string, string>(StringComparer.Ordinal);

        foreach (var group in locations.Keys
                     .GroupBy(x => x, StringComparer.OrdinalIgnoreCase)
                     .Where(x => x.Count() > 1))
        {
            AddIssue(result,
                "error", "V003",
                $"Duplicate location variable id: {string.Join(", ", group)}.");
        }

        foreach (var name in locations.Keys)
        {
            if (result.ReservedNames.Contains(name))
            {
                AddIssue(result,
                    "error", "V003",
                    $"Location variable '{name}' uses a reserved system name.");
                continue;
            }
            _ = ResolveLocation(name);
        }

        foreach (var pair in resolved.OrderBy(x => x.Key, StringComparer.Ordinal))
            result.Resolved[pair.Key] = pair.Value;
        foreach (var pair in system.Where(x => x.Value is not null))
            result.Resolved[pair.Key] = pair.Value!;
        return result;

        string? ResolveLocation(string name)
        {
            if (resolved.TryGetValue(name, out var existing)) return existing;
            if (system.TryGetValue(name, out var builtin)) return builtin;
            if (!locations.TryGetValue(name, out var expression))
            {
                AddIssue(result, "warning", "V001", $"Undefined location variable: {name}.");
                return null;
            }

            var cycleAt = resolving.FindIndex(x => x.Equals(name, StringComparison.Ordinal));
            if (cycleAt >= 0)
            {
                var cycle = resolving.Skip(cycleAt).Append(name);
                AddIssue(result,
                    "error", "V001",
                    $"Location variable dependency cycle: {string.Join(" -> ", cycle)}.");
                return null;
            }

            resolving.Add(name);
            var state = new EvaluationState();
            string? value = null;
            try
            {
                value = Token.Replace(expression, match =>
                {
                    var token = match.Groups[1].Value.Trim();
                    var replaced = EvaluateToken(token, state);
                    if (replaced is null)
                    {
                        state.Pending = true;
                        return match.Value;
                    }
                    return replaced;
                });
            }
            finally
            {
                resolving.RemoveAt(resolving.Count - 1);
            }

            if (state.Pending) return null;
            if (state.Invalid || value.Contains("${", StringComparison.Ordinal))
                return null;

            if (string.IsNullOrWhiteSpace(value))
            {
                AddIssue(result,
                    "error", "V004",
                    $"Location variable '{name}' resolves to an empty path.");
                return null;
            }

            string normalized;
            try
            {
                normalized = value.Replace('/', Path.DirectorySeparatorChar);
                if (!Path.IsPathFullyQualified(normalized))
                {
                    AddIssue(result,
                        "error", "V004",
                        $"Location variable '{name}' does not resolve to an absolute path: {value}");
                    return null;
                }
                normalized = Path.GetFullPath(normalized);
            }
            catch (Exception ex)
            {
                AddIssue(result,
                    "error", "V004",
                    $"Location variable '{name}' cannot be normalized: {ex.GetBaseException().Message}");
                return null;
            }

            resolved[name] = normalized;
            return normalized;
        }

        string? EvaluateToken(string token, EvaluationState state)
        {
            if (IsIdentifier(token))
                return ResolveLocation(token);

            var open = token.IndexOf('(');
            if (open <= 0 || !token.EndsWith(')'))
            {
                AddIssue(result, "error", "V004", $"Invalid location expression '${{{token}}}'.");
                state.Invalid = true;
                return null;
            }

            var function = token[..open].Trim().ToLowerInvariant();
            var argsText = token[(open + 1)..^1];
            var args = SplitArguments(argsText);
            if (args.Count == 0)
            {
                AddIssue(result, "error", "V004", $"Function '{function}' requires an argument.");
                state.Invalid = true;
                return null;
            }

            var values = new List<string>();
            foreach (var arg in args)
            {
                var evaluated = EvaluateArgument(arg.Trim(), state);
                if (evaluated is null)
                {
                    state.Pending = true;
                    return null;
                }
                values.Add(evaluated);
            }

            try
            {
                return function switch
                {
                    "parent" => ParentPath(values[0], function, state),
                    "filename" => Path.GetFileName(values[0]),
                    "stem" => Path.GetFileNameWithoutExtension(values[0]),
                    "join" or "pathjoin" => Path.Combine(values.ToArray()),
                    _ => InvalidFunction(function, state)
                };
            }
            catch (Exception ex)
            {
                AddIssue(result,
                    "error", "V004",
                    $"Function '{function}' failed: {ex.GetBaseException().Message}");
                state.Invalid = true;
                return null;
            }
        }

        string? ParentPath(string value, string function, EvaluationState state)
        {
            var parent = Path.GetDirectoryName(value);
            if (!string.IsNullOrWhiteSpace(parent)) return parent;
            AddIssue(result,
                "error", "V004",
                $"Function '{function}' cannot find the parent of '{value}'.");
            state.Invalid = true;
            return null;
        }

        string? EvaluateArgument(string argument, EvaluationState state)
        {
            if (argument.Length >= 2 &&
                ((argument[0] == '\'' && argument[^1] == '\'') ||
                 (argument[0] == '"' && argument[^1] == '"')))
                return argument[1..^1];
            if (IsIdentifier(argument))
                return ResolveLocation(argument);
            AddIssue(result,
                "error", "V004",
                $"Invalid function argument '{argument}'.");
            state.Invalid = true;
            return null;
        }

        string? InvalidFunction(string function, EvaluationState state)
        {
            AddIssue(result, "error", "V004", $"Unknown location function: {function}.");
            state.Invalid = true;
            return null;
        }
    }

    private sealed class EvaluationState
    {
        public bool Pending { get; set; }
        public bool Invalid { get; set; }
    }

    private static bool IsIdentifier(string value) =>
        value.Length > 0 &&
        (char.IsLetter(value[0]) || value[0] == '_') &&
        value.Skip(1).All(c => char.IsLetterOrDigit(c) || c == '_');

    private static List<string> SplitArguments(string text)
    {
        var result = new List<string>();
        var current = new System.Text.StringBuilder();
        char quote = '\0';
        foreach (var ch in text)
        {
            if (quote != '\0')
            {
                current.Append(ch);
                if (ch == quote) quote = '\0';
                continue;
            }
            if (ch is '\'' or '"')
            {
                quote = ch;
                current.Append(ch);
            }
            else if (ch == ',')
            {
                result.Add(current.ToString());
                current.Clear();
            }
            else current.Append(ch);
        }
        if (current.Length > 0) result.Add(current.ToString());
        return result;
    }

    private static void AddIssue(
        WorkflowLocationResolution result,
        string severity,
        string code,
        string message)
    {
        if (!result.Issues.Any(x =>
                x.Severity == severity &&
                x.Code == code &&
                x.Message == message))
            result.Issues.Add(new ValidationIssue(severity, code, message));
    }
}
