namespace CadenceAuto.Core.Models;

public sealed class RouterDefinition
{
    public string SchemaVersion { get; set; } = "1.0";
    public string Uid { get; set; } = "";
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public string Version { get; set; } = "1.0.0";
    public string Description { get; set; } = "";
    public string Unit { get; set; } = "mil";
    public string ProductChoice { get; set; } = "Allegro PCB Router";
    public List<RouterStage> Stages { get; set; } = new();
    [System.Text.Json.Serialization.JsonExtensionData]
    public Dictionary<string, System.Text.Json.JsonElement> ExtensionData { get; set; } = new();

    public RouterPlan ToPlan() => new()
    {
        Unit = Unit,
        ProductChoice = ProductChoice,
        Stages = Stages.Select(x => new RouterStage
        {
            Id = x.Id,
            Kind = x.Kind,
            Params = new Dictionary<string, string>(x.Params, StringComparer.OrdinalIgnoreCase),
            RawLines = x.RawLines.ToList(),
            Enabled = x.Enabled,
            Notes = x.Notes
        }).ToList()
    };
}

public sealed class RouterPlan
{
    public string Unit { get; set; } = "mil";
    public string ProductChoice { get; set; } = "Allegro PCB Router";
    public List<RouterStage> Stages { get; set; } = new();
}

public sealed class RouterStage
{
    public string Id { get; set; } = "";
    public string Kind { get; set; } = "raw";
    public Dictionary<string, string> Params { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    public List<string> RawLines { get; set; } = new();
    public bool Enabled { get; set; } = true;
    public string Notes { get; set; } = "";
}

public sealed class RouterPass
{
    public string Name { get; set; } = "";
    public int Number { get; set; }
    public int Conflicts { get; set; }
    public int Clear { get; set; }
    public int Fail { get; set; }
    public int Unrouted { get; set; }
    public int Vias { get; set; }
}

public sealed class RouterRunResult
{
    public string RunId { get; set; } = "";
    public string Status { get; set; } = "";
    public string? RequestedProduct { get; set; }
    public string? SelectedProduct { get; set; }
    public bool ProductSelectionVerified { get; set; }
    public int ExitCode { get; set; }
    public double? Completion { get; set; }
    public int? Unconnected { get; set; }
    public int? Vias { get; set; }
    public double? ActualManhattanRatio { get; set; }
    public List<RouterPass> Passes { get; set; } = new();
    public List<string> Warnings { get; set; } = new();
    public List<string> Artifacts { get; set; } = new();
    public string? DoFile { get; set; }
    public string? StatusFile { get; set; }
    public string? RouteFile { get; set; }
    public string? Stdout { get; set; }
    public string? Stderr { get; set; }
    public string? DidFile { get; set; }
}

public sealed class RouterCompareResult
{
    public RouterRunResult A { get; set; } = new();
    public RouterRunResult B { get; set; } = new();
    public double? CompletionDelta { get; set; }
    public int? UnconnectedDelta { get; set; }
    public int? ViasDelta { get; set; }
}

public sealed class RouterCapability
{
    public string Kind { get; set; } = "";
    public string Status { get; set; } = "typed";
    public List<string> Parameters { get; set; } = new();
    public string Syntax { get; set; } = "";
    public string Notes { get; set; } = "";
}
