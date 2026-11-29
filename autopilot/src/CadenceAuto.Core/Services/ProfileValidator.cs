using System.Text.RegularExpressions;
using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed record ValidationIssue(string Severity, string Code, string Message);

public sealed class ProfileValidationResult
{
    public List<ValidationIssue> Issues { get; } = new();
    public bool IsValid => Issues.All(x => x.Severity != "error");
    public int Errors => Issues.Count(x => x.Severity == "error");
    public int Warnings => Issues.Count(x => x.Severity == "warning");
}

public sealed class ProfileValidator
{
    private static readonly HashSet<string> StepKinds = new(StringComparer.OrdinalIgnoreCase)
    {
        "maa", "cli", "native", "check", "plugin", "router"
    };

    public ProfileValidationResult Validate(
        ProfilePackage profile,
        string? profileDirectory = null,
        IReadOnlySet<string>? routerIds = null)
    {
        var r = new ProfileValidationResult();
        if (string.IsNullOrWhiteSpace(profile.Id)) r.Issues.Add(E("PROFILE_ID", "Profile id is required."));
        if (string.IsNullOrWhiteSpace(profile.Name)) r.Issues.Add(E("PROFILE_NAME", "Profile name is required."));
        if (profile.Steps.Count == 0 && (profile.RouterPlan?.Stages.Count ?? 0) == 0)
            r.Issues.Add(E("PROFILE_STEPS", "Profile must contain at least one step or router stage."));

        var stepIds = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var pipelineIds = new HashSet<string>(profile.Pipeline.Keys, StringComparer.OrdinalIgnoreCase);
        foreach (var step in profile.Steps)
        {
            if (string.IsNullOrWhiteSpace(step.Id)) r.Issues.Add(E("STEP_ID", "A step has an empty id."));
            else if (!stepIds.Add(step.Id)) r.Issues.Add(E("STEP_DUP", $"Duplicate step id: {step.Id}"));
            if (!StepKinds.Contains(step.Kind)) r.Issues.Add(E("STEP_KIND", $"Unsupported step kind '{step.Kind}' in {step.Id}."));
            if (step.Kind.Equals("maa", StringComparison.OrdinalIgnoreCase) &&
                !string.IsNullOrWhiteSpace(step.Entry) &&
                !pipelineIds.Contains(step.Entry))
                r.Issues.Add(E("STEP_ENTRY", $"Step '{step.Id}' references missing pipeline entry '{step.Entry}'."));
            if (step.Kind.Equals("cli", StringComparison.OrdinalIgnoreCase) && string.IsNullOrWhiteSpace(step.Tool))
                r.Issues.Add(E("STEP_TOOL", $"CLI step '{step.Id}' has no tool."));
            if (step.Kind.Equals("plugin", StringComparison.OrdinalIgnoreCase) &&
                string.IsNullOrWhiteSpace(step.Plugin))
                r.Issues.Add(E("STEP_PLUGIN", $"Plugin step '{step.Id}' has no plugin."));
            if (step.Kind.Equals("router", StringComparison.OrdinalIgnoreCase))
            {
                if (string.IsNullOrWhiteSpace(step.RouterId))
                    r.Issues.Add(E("ROUTER_STEP_ID", $"Router step '{step.Id}' has no routerId."));
                else if (routerIds is not null && !routerIds.Contains(step.RouterId))
                    r.Issues.Add(E("ROUTER_REFERENCE", $"Step '{step.Id}' references missing router '{step.RouterId}'."));
            }
        }

        foreach (var rule in profile.ErrorPolicy.Rules)
        {
            if (!ErrorActions.All.Contains(rule.DefaultAction))
                r.Issues.Add(E("ERROR_ACTION", $"Rule '{rule.Id}' has unknown default action '{rule.DefaultAction}'."));
            foreach (var action in rule.AllowedActions)
                if (!ErrorActions.All.Contains(action))
                    r.Issues.Add(E("ERROR_ACTION", $"Rule '{rule.Id}' has unknown allowed action '{action}'."));
            if (!string.IsNullOrWhiteSpace(rule.MessageRegex))
                try { _ = new Regex(rule.MessageRegex); }
                catch (ArgumentException ex) { r.Issues.Add(E("ERROR_REGEX", $"Rule '{rule.Id}' has invalid regex: {ex.Message}")); }
            if (!string.IsNullOrWhiteSpace(rule.RecoveryStep) && !stepIds.Contains(rule.RecoveryStep))
                r.Issues.Add(E("ERROR_RECOVERY", $"Rule '{rule.Id}' references missing recovery step '{rule.RecoveryStep}'."));
        }

        if (profile.RouterPlan is not null)
        {
            r.Issues.Add(W(
                "ROUTER_INLINE_LEGACY",
                "Workflow contains an inline routerPlan. Move it to an independent router and bind it through a plugin step."));
            ValidateStages(profile.RouterPlan.Stages, r);
        }

        if (profileDirectory is not null)
        {
            foreach (var asset in profile.Assets)
            {
                var p = Path.Combine(profileDirectory, asset.Path.Replace('/', Path.DirectorySeparatorChar));
                if (!File.Exists(p))
                    r.Issues.Add(W("ASSET_MISSING", $"Asset '{asset.Id}' not found: {asset.Path}"));
            }
        }

        if (profile.Windows.Count == 0)
            r.Issues.Add(W("WINDOW_PROFILE", "No window profile defined; native input may still work but coverage is incomplete."));
        return r;

        ValidationIssue E(string code, string message) => new("error", code, message);
        ValidationIssue W(string code, string message) => new("warning", code, message);
    }

    public ProfileValidationResult ValidateRouter(RouterDefinition router)
    {
        var r = new ProfileValidationResult();
        if (string.IsNullOrWhiteSpace(router.Id)) r.Issues.Add(new("error", "ROUTER_ID", "Router id is required."));
        if (string.IsNullOrWhiteSpace(router.Name)) r.Issues.Add(new("error", "ROUTER_NAME", "Router name is required."));
        if (router.Stages.Count == 0)
            r.Issues.Add(new("warning", "ROUTER_STAGES", "Router has no stages."));
        else
            ValidateStages(router.Stages, r);
        return r;
    }

    private static void ValidateStages(List<RouterStage> stages, ProfileValidationResult r)
    {
        var allowed = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
        {
            "setup","fanout","seed-vias","wirebond","bus","route","clean",
            "critic","shield","filter","center","spread","testpoints","miter",
            "read","write","report","output","raw"
        };
        var ids = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var stage in stages)
        {
            if (string.IsNullOrWhiteSpace(stage.Id))
                r.Issues.Add(new("error", "ROUTER_STAGE_ID", "A router stage has an empty id."));
            else if (!ids.Add(stage.Id))
                r.Issues.Add(new("error", "ROUTER_STAGE_DUP", $"Duplicate router stage id: {stage.Id}"));
            if (!allowed.Contains(stage.Kind))
                r.Issues.Add(new("error", "ROUTER_STAGE", $"Unknown router stage kind: {stage.Kind}"));
            if (stage.Kind.Equals("raw", StringComparison.OrdinalIgnoreCase) && stage.RawLines.Count == 0)
                r.Issues.Add(new("error", "ROUTER_RAW", $"Router raw stage '{stage.Id}' has no raw lines."));
        }
    }
}

