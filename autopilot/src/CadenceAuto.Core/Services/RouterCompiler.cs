using CadenceAuto.Core.Models;

namespace CadenceAuto.Core.Services;

public sealed class RouterCompileResult
{
    public string DoText { get; set; } = "";
    public List<string> Warnings { get; set; } = new();
    public string StatusFile { get; set; } = "router_status.sts";
    public string RouteFile { get; set; } = "final.rte";
}

public sealed class RouterCompiler
{
    private static readonly HashSet<string> KnownStages = new(StringComparer.OrdinalIgnoreCase)
    {
        "setup","fanout","seed-vias","wirebond","bus","route","clean",
        "critic","shield","filter","center","spread","testpoints","miter",
        "read","write","report","output","raw"
    };

    public RouterCompileResult Compile(RouterPlan plan)
    {
        if (plan.Stages.Count == 0)
            throw new InvalidOperationException("Router plan has no stages.");
        var lines = new List<string>
        {
            "bestsave on best.wir",
            "status_file router_status.sts",
            $"unit {plan.Unit}"
        };
        var result = new RouterCompileResult();
        var hasOutput = false;
        foreach (var stage in plan.Stages.Where(x => x.Enabled))
        {
            if (!KnownStages.Contains(stage.Kind))
                throw new InvalidOperationException($"Unknown router stage: {stage.Kind}");
            switch (stage.Kind.ToLowerInvariant())
            {
                case "setup":
                    AddSetup(lines, stage);
                    break;
                case "fanout":
                    lines.Add($"fanout {P(stage, "passes", "5")}");
                    break;
                case "route":
                    if (P(stage, "mode", "iterative").Equals("smart", StringComparison.OrdinalIgnoreCase))
                        lines.Add("smart_route");
                    else
                        lines.Add(string.IsNullOrWhiteSpace(P(stage, "effort", ""))
                            ? $"route {P(stage, "passes", "25")}"
                            : $"route {P(stage, "passes", "25")} {P(stage, "effort", "16")}");
                    break;
                case "clean":
                    lines.Add($"clean {P(stage, "passes", "2")}");
                    break;
                case "bus":
                    lines.Add($"bus {P(stage, "mode", "diagonal")}");
                    break;
                case "read":
                    lines.Add($"read {P(stage, "what", "routes")} {P(stage, "file", "input.rte")}");
                    break;
                case "write":
                    lines.Add($"write {P(stage, "what", "routes")} {P(stage, "file", "output.rte")}");
                    break;
                case "report":
                    lines.Add($"report {P(stage, "what", "status")} {P(stage, "file", "router_status.sts")}");
                    break;
                case "output":
                    result.RouteFile = P(stage, "routes", "final.rte");
                    result.StatusFile = P(stage, "status", "final.sts");
                    lines.Add($"write routes {result.RouteFile}");
                    lines.Add($"report status {result.StatusFile}");
                    hasOutput = true;
                    break;
                case "raw":
                    if (stage.RawLines.Count == 0)
                        throw new InvalidOperationException($"Raw stage '{stage.Id}' has no raw lines.");
                    lines.AddRange(stage.RawLines);
                    result.Warnings.Add($"raw stage {stage.Id} is unverified-syntax");
                    break;
                default:
                    if (stage.RawLines.Count == 0)
                        throw new InvalidOperationException(
                            $"Stage '{stage.Kind}' requires --raw because local typed syntax is not verified.");
                    lines.AddRange(stage.RawLines);
                    result.Warnings.Add($"stage {stage.Kind}/{stage.Id} is unverified-syntax");
                    break;
            }
        }
        if (!hasOutput)
        {
            lines.Add($"write routes {result.RouteFile}");
            lines.Add($"report status {result.StatusFile}");
        }
        result.DoText = string.Join(Environment.NewLine, lines) + Environment.NewLine;
        return result;
    }

    private static void AddSetup(List<string> lines, RouterStage stage)
    {
        if (stage.Params.TryGetValue("clearance", out var clearance))
            lines.Add($"rule pcb (clearance {clearance} (type wire_wire))");
        if (stage.Params.TryGetValue("width", out var width))
            lines.Add($"rule pcb (width {width})");
        if (stage.Params.TryGetValue("grid", out var grid) && grid.Equals("smart", StringComparison.OrdinalIgnoreCase))
            lines.Add("grid smart (via 1) (wire 1)");
    }

    private static string P(RouterStage stage, string key, string fallback) =>
        stage.Params.GetValueOrDefault(key, fallback);

    public static List<RouterCapability> Capabilities() =>
    [
        Cap("setup", ["clearance", "width", "grid", "unit"], "rule pcb (...); grid ...",
            "规则和网格；当前已在本机 SPECCTRA tutorial 语法上验证。"),
        Cap("fanout", ["passes"], "fanout <passes>",
            "SMD/BGA 扇出；不负责完整网络互连。"),
        Cap("bus", ["mode"], "bus diagonal",
            "总线布线；本机随装 alternat.do 使用 diagonal。"),
        Cap("route", ["passes", "effort", "mode"], "route <passes> [effort] | smart_route",
            "自动/智能布线，可限定 pass 预算。"),
        Cap("clean", ["passes"], "clean <passes>",
            "后处理清理，可能减少过孔并移动走线。"),
        Cap("read", ["what", "file"], "read <routes|session> <file>",
            "载入已有布线或会话结果。"),
        Cap("write", ["what", "file"], "write routes <file>",
            "导出当前布线几何。"),
        Cap("report", ["what", "file"], "report status <file>",
            "导出连接率、冲突、过孔和 pass 表。"),
        Cap("output", ["routes", "status"], "write routes ...; report status ...",
            "一步生成最终 .rte 和 .sts。"),
        RawCap("seed-vias", "过孔规划/预植；本机尚未取得逐项参数正文。"),
        RawCap("wirebond", "封装/引线键合布线；需要 APD/SiP 设计上下文。"),
        RawCap("critic", "规则/质量批评检查；先用 --raw 固定实测语法。"),
        RawCap("shield", "屏蔽线/伴随地线处理；先用 --raw。"),
        RawCap("filter", "按网络或区域过滤布线作用域；先用 --raw。"),
        RawCap("center", "走线居中；先用 --raw。"),
        RawCap("spread", "并行线/总线展开；先用 --raw。"),
        RawCap("testpoints", "测试点分配；先用 --raw。"),
        RawCap("miter", "倒角/斜接后处理；先用 --raw。")
    ];

    private static RouterCapability Cap(string kind, List<string> parameters, string syntax, string notes) =>
        new() { Kind = kind, Parameters = parameters, Syntax = syntax, Notes = notes };

    private static RouterCapability RawCap(string kind, string notes) =>
        new()
        {
            Kind = kind,
            Status = "unverified-syntax",
            Parameters = ["raw"],
            Syntax = "raw lines supplied by the workflow",
            Notes = notes
        };
}
