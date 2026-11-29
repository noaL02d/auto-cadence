using System.Text.RegularExpressions;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class ErrorPolicyEngine
{
    public (ErrorRule Rule, List<string> AllowedActions) Decide(ErrorPolicy policy, ErrorEvent error)
    {
        var rule = policy.Rules
            .OrderBy(x => x.Priority)
            .FirstOrDefault(x => Matches(x, error));
        if (rule is null)
        {
            return (new ErrorRule
            {
                Id = "fallback",
                Category = error.Category,
                DefaultAction = ErrorActions.PauseForUser,
                AllowedActions = [ErrorActions.PauseForUser, ErrorActions.SkipFile, ErrorActions.AbortRun]
            },
            [ErrorActions.PauseForUser, ErrorActions.SkipFile, ErrorActions.AbortRun]);
        }

        var allowed = rule.AllowedActions.Count > 0
            ? rule.AllowedActions.ToList()
            : [rule.DefaultAction, ErrorActions.PauseForUser, ErrorActions.SkipFile, ErrorActions.AbortRun];
        if (!allowed.Contains(rule.DefaultAction)) allowed.Insert(0, rule.DefaultAction);
        return (rule, allowed.Distinct(StringComparer.OrdinalIgnoreCase).ToList());
    }

    public ErrorDecision Choose(List<string> allowed, string? requested, string defaultAction) =>
        new()
        {
            Action = !string.IsNullOrWhiteSpace(requested) && allowed.Contains(requested, StringComparer.OrdinalIgnoreCase)
                ? requested
                : defaultAction
        };

    private static bool Matches(ErrorRule rule, ErrorEvent error)
    {
        if (rule.Category != "*" && !string.Equals(rule.Category, error.Category, StringComparison.OrdinalIgnoreCase)) return false;
        if (!string.IsNullOrWhiteSpace(rule.Code) && !string.Equals(rule.Code, error.Code, StringComparison.OrdinalIgnoreCase)) return false;
        if (!string.IsNullOrWhiteSpace(rule.StepRegex) &&
            !Regex.IsMatch(error.Step ?? "", rule.StepRegex, RegexOptions.IgnoreCase)) return false;
        if (!string.IsNullOrWhiteSpace(rule.MessageRegex) &&
            !Regex.IsMatch(error.Message, rule.MessageRegex, RegexOptions.IgnoreCase)) return false;
        return true;
    }
}
