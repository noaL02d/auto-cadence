namespace CadenceAuto.Core.Models;

public sealed class NativeWindowInfo
{
    public long Handle { get; set; }
    public int ProcessId { get; set; }
    public string ProcessName { get; set; } = "";
    public string Title { get; set; } = "";
    public string ClassName { get; set; } = "";
    public int X { get; set; }
    public int Y { get; set; }
    public int Width { get; set; }
    public int Height { get; set; }
    public int ClientX { get; set; }
    public int ClientY { get; set; }
    public int ClientWidth { get; set; }
    public int ClientHeight { get; set; }
    public uint Dpi { get; set; }
    public bool Visible { get; set; }
    public bool Foreground { get; set; }
}

public sealed class NativeUiaElement
{
    public int Index { get; set; }
    public int Depth { get; set; }
    public string Name { get; set; } = "";
    public string AutomationId { get; set; } = "";
    public string ControlType { get; set; } = "";
    public string ClassName { get; set; } = "";
    public string Path { get; set; } = "";
    public string Value { get; set; } = "";
    public string HelpText { get; set; } = "";
    public bool Enabled { get; set; }
    public bool Offscreen { get; set; }
    public bool KeyboardFocusable { get; set; }
    public bool Focused { get; set; }
    public bool Selected { get; set; }
    public bool Invokable { get; set; }
    public bool Editable { get; set; }
    public int X { get; set; }
    public int Y { get; set; }
    public int Width { get; set; }
    public int Height { get; set; }
}

public sealed class GuiTextMatch
{
    public string Text { get; set; } = "";
    public double Score { get; set; }
    public long SourceHandle { get; set; }
    public int SourceX { get; set; }
    public int SourceY { get; set; }
    public int X { get; set; }
    public int Y { get; set; }
    public int Width { get; set; }
    public int Height { get; set; }
    public double NormalizedX => Width <= 0 ? 0 : (X + Width / 2d);
    public double NormalizedY => Height <= 0 ? 0 : (Y + Height / 2d);
}

public sealed class GuiVisualMatch
{
    public string Kind { get; set; } = "";
    public double Score { get; set; }
    public int X { get; set; }
    public int Y { get; set; }
    public int Width { get; set; }
    public int Height { get; set; }
}

public sealed class GuiInspection
{
    public NativeWindowInfo Window { get; set; } = new();
    public string? Screenshot { get; set; }
    public string? TreeNodeFile { get; set; }
    public List<NativeUiaElement> Elements { get; set; } = new();
    public List<GuiTextMatch> Ocr { get; set; } = new();
    public List<string> Warnings { get; set; } = new();
}
