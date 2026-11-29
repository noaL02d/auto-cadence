using System.Globalization;
using System.Text.Json;
using CadenceAuto.Core.Models;
using MaaFramework.Binding;
using MaaFramework.Binding.Buffers;

namespace CadenceAuto.Core.Services;

public sealed class MaaVisionService
{
    private readonly string _resourceRoot;

    public MaaVisionService(string? resourceRoot = null)
    {
        _resourceRoot = resourceRoot
            ?? Environment.GetEnvironmentVariable("CADENCE_VISION_RESOURCES")
            ?? Path.Combine(AppContext.BaseDirectory, "resources", "vision");
        if (!Directory.Exists(_resourceRoot))
            _resourceRoot = Path.Combine(Environment.CurrentDirectory, "resources", "vision");
    }

    public string ResourceRoot => _resourceRoot;

    public bool IsResourceAvailable => Directory.Exists(_resourceRoot);

    public bool IsOcrAvailable
    {
        get
        {
            var root = Path.Combine(_resourceRoot, "model", "ocr");
            return File.Exists(Path.Combine(root, "det.onnx"))
                   && File.Exists(Path.Combine(root, "rec.onnx"))
                   && File.Exists(Path.Combine(root, "keys.txt"));
        }
    }

    public Task<List<GuiTextMatch>> RecognizeWindowTextAsync(long hwnd, int[]? roi = null,
        CancellationToken ct = default)
    {
        return Task.Run(() =>
        {
            using var controller = CreateWindowController(hwnd);
            return RecognizeText(controller, roi, ct);
        }, ct);
    }

    public Task<List<GuiTextMatch>> RecognizeImageTextAsync(string imagePath, int[]? roi = null,
        CancellationToken ct = default)
    {
        return Task.Run(() =>
        {
            if (!File.Exists(imagePath)) throw new FileNotFoundException("Image not found", imagePath);
            using var controller = new MaaDbgController(imagePath, LinkOption.Start, CheckStatusOption.ThrowIfNotSucceeded);
            return RecognizeText(controller, roi, ct);
        }, ct);
    }

    public Task<GuiVisualMatch?> FindWindowImageAsync(long hwnd, string templatePath,
        string mode = "feature", double threshold = 0.75, int[]? roi = null, CancellationToken ct = default)
    {
        return Task.Run(() =>
        {
            if (!File.Exists(templatePath)) throw new FileNotFoundException("Template not found", templatePath);
            using var controller = CreateWindowController(hwnd);
            return FindImage(controller, templatePath, mode, threshold, roi, ct);
        }, ct);
    }

    public Task<GuiVisualMatch?> FindImageAsync(string imagePath, string templatePath,
        string mode = "feature", double threshold = 0.75, int[]? roi = null, CancellationToken ct = default)
    {
        return Task.Run(() =>
        {
            if (!File.Exists(imagePath)) throw new FileNotFoundException("Image not found", imagePath);
            if (!File.Exists(templatePath)) throw new FileNotFoundException("Template not found", templatePath);
            using var controller = new MaaDbgController(imagePath, LinkOption.Start, CheckStatusOption.ThrowIfNotSucceeded);
            return FindImage(controller, templatePath, mode, threshold, roi, ct);
        }, ct);
    }

    public Task ClickWindowAsync(long hwnd, int x, int y, CancellationToken ct = default)
    {
        return Task.Run(() =>
        {
            using var controller = CreateWindowController(hwnd);
            controller.Click(x, y, 0, 0).Wait();
            ct.ThrowIfCancellationRequested();
        }, ct);
    }

    private MaaController CreateWindowController(long hwnd)
    {
        if (hwnd == 0) throw new ArgumentException("A non-zero window handle is required.", nameof(hwnd));
        var controller = new MaaWin32Controller(
            new IntPtr(hwnd),
            Win32ScreencapMethods.Background,
            Win32InputMethod.SendMessage,
            Win32InputMethod.SendMessage,
            LinkOption.Start,
            CheckStatusOption.ThrowIfNotSucceeded);
        controller.SetOption(ControllerOption.ScreenshotUseRawSize, true);
        return controller;
    }

    private List<GuiTextMatch> RecognizeText(MaaController controller, int[]? roi, CancellationToken ct)
    {
        EnsureResource();
        if (!IsOcrAvailable)
            throw new InvalidOperationException(
                $"OCR model is missing under '{Path.Combine(_resourceRoot, "model", "ocr")}'.");
        var roiValue = roi is { Length: 4 } ? roi : new[] { 0, 0, 0, 0 };
        var parameters = JsonSerializer.Serialize(new Dictionary<string, object>
        {
            ["roi"] = roiValue,
            ["order_by"] = "Vertical"
        });
        var result = RunRecognition(controller, "OCR", parameters, null, ct);
        var matches = new List<GuiTextMatch>();
        if (string.IsNullOrWhiteSpace(result.Detail)) return matches;
        using var doc = JsonDocument.Parse(result.Detail);
        var root = doc.RootElement;
        JsonElement items;
        if (!root.TryGetProperty("all", out items) && !root.TryGetProperty("filtered", out items))
        {
            if (root.ValueKind == JsonValueKind.Array) items = root;
            else return matches;
        }
        foreach (var item in items.EnumerateArray())
        {
            var text = GetString(item, "text");
            if (string.IsNullOrWhiteSpace(text)) continue;
            var score = GetDouble(item, "score");
            var box = GetBox(item);
            matches.Add(new GuiTextMatch
            {
                Text = text,
                Score = score,
                X = box[0],
                Y = box[1],
                Width = box[2],
                Height = box[3]
            });
        }
        return matches;
    }

    private GuiVisualMatch? FindImage(MaaController controller, string templatePath, string mode,
        double threshold, int[]? roi, CancellationToken ct)
    {
        EnsureResource();
        var recognition = mode.Equals("template", StringComparison.OrdinalIgnoreCase)
            ? "TemplateMatch"
            : "FeatureMatch";
        var parameters = JsonSerializer.Serialize(new Dictionary<string, object>
        {
            ["template"] = "gui-template.png",
            ["threshold"] = mode.Equals("template", StringComparison.OrdinalIgnoreCase) ? threshold : 4,
            ["roi"] = roi is { Length: 4 } ? roi : new[] { 0, 0, 0, 0 },
            ["order_by"] = "Score"
        });
        var result = RunRecognition(controller, recognition, parameters, templatePath, ct);
        if (!result.Hit || result.HitBox is null) return null;
        return new GuiVisualMatch
        {
            Kind = recognition,
            Score = GetScore(result.Detail),
            X = result.HitBox[0],
            Y = result.HitBox[1],
            Width = result.HitBox[2],
            Height = result.HitBox[3]
        };
    }

    private RecognitionResult RunRecognition(MaaController controller, string recognitionType, string parameters,
        string? templatePath, CancellationToken ct)
    {
        MaaGlobal.Shared.SetOption_StdoutLevel(LoggingLevel.Off);
        using var resource = new MaaResource(CheckStatusOption.ThrowIfNotSucceeded, [_resourceRoot]);
        using var tasker = new MaaTasker(controller, resource, DisposeOptions.None);
        if (!tasker.IsInitialized)
            throw new InvalidOperationException("MaaTasker failed to initialize.");
        if (tasker.Handle == IntPtr.Zero || resource.Handle == IntPtr.Zero || controller.Handle == IntPtr.Zero)
            throw new InvalidOperationException(
                $"MaaFramework handle is invalid (tasker={tasker.Handle}, resource={resource.Handle}, controller={controller.Handle}).");

        if (templatePath is not null)
        {
            using var template = new MaaImageBuffer();
            if (!template.TrySetEncodedData(File.ReadAllBytes(templatePath)))
                throw new InvalidDataException($"Could not decode template: {templatePath}");
            if (!resource.OverrideImage("gui-template.png", template))
                throw new InvalidOperationException("Could not register visual template.");
        }
        using var screenshot = new MaaImageBuffer();
        controller.Screencap().Wait();
        if (!controller.GetCachedImage(screenshot))
            throw new InvalidOperationException("MaaFramework could not obtain a window screenshot.");

        var node = JsonSerializer.Deserialize<Dictionary<string, object>>(parameters)
                   ?? throw new InvalidOperationException("Could not parse Maa recognition parameters.");
        node["recognition"] = recognitionType;
        node["action"] = "DoNothing";
        var pipelineOverride = JsonSerializer.Serialize(new Dictionary<string, object> { ["GuiProbe"] = node });
        var job = tasker.AppendTask("GuiProbe", pipelineOverride);
        var status = job.Wait();
        if (status != MaaJobStatus.Succeeded)
            return new RecognitionResult { Status = status };
        if (!tasker.GetTaskDetail(job.Id, out _, out var nodeIds, out _) || nodeIds.Length == 0)
            return new RecognitionResult { Status = status };
        if (!tasker.GetNodeDetail(nodeIds[^1], out _, out var recognitionId, out _, out _))
            throw new InvalidOperationException("MaaFramework did not return a recognition id.");
        var detail = RecognitionDetail.Query<MaaRectBuffer, MaaImageBuffer, MaaImageListBuffer>(recognitionId, tasker)
                     ?? throw new InvalidOperationException("MaaFramework did not return recognition detail.");
        using (detail)
        return new RecognitionResult
        {
            Node = detail.NodeName,
            Algorithm = detail.Algorithm,
            Hit = detail.Hit,
            HitBox = detail.Hit && detail.HitBox is not null
                ? [detail.HitBox.X, detail.HitBox.Y, detail.HitBox.Width, detail.HitBox.Height]
                : null,
            Detail = detail.Detail,
            Status = status
        };
    }

    private void EnsureResource()
    {
        if (!Directory.Exists(_resourceRoot))
            throw new DirectoryNotFoundException(
                $"Maa vision resource directory not found: {_resourceRoot}. Build the project or set CADENCE_VISION_RESOURCES.");
    }

    private static string GetString(JsonElement element, string name) =>
        element.TryGetProperty(name, out var value) ? value.GetString() ?? "" : "";

    private static double GetDouble(JsonElement element, string name)
    {
        if (!element.TryGetProperty(name, out var value)) return 0;
        if (value.ValueKind == JsonValueKind.Number && value.TryGetDouble(out var number)) return number;
        return value.ValueKind == JsonValueKind.String
               && double.TryParse(value.GetString(), NumberStyles.Float, CultureInfo.InvariantCulture, out number)
            ? number
            : 0;
    }

    private static int[] GetBox(JsonElement item)
    {
        if (!item.TryGetProperty("box", out var box)) return [0, 0, 0, 0];
        if (box.ValueKind == JsonValueKind.Array)
        {
            var values = box.EnumerateArray().Select(value => value.TryGetInt32(out var n) ? n : 0).ToArray();
            if (values.Length >= 4) return [values[0], values[1], values[2], values[3]];
        }
        return [0, 0, 0, 0];
    }

    private static double GetScore(string? detail)
    {
        if (string.IsNullOrWhiteSpace(detail)) return 0;
        try
        {
            using var doc = JsonDocument.Parse(detail);
            var root = doc.RootElement;
            if (root.ValueKind == JsonValueKind.Array && root.GetArrayLength() > 0)
                return GetDouble(root[0], "score");
            if (root.ValueKind == JsonValueKind.Object)
            {
                var score = GetDouble(root, "score");
                if (score > 0) return score;
                foreach (var name in new[] { "filtered", "all", "results" })
                {
                    if (!root.TryGetProperty(name, out var list)
                        || list.ValueKind != JsonValueKind.Array
                        || list.GetArrayLength() == 0) continue;
                    score = GetDouble(list[0], "score");
                    if (score > 0) return score;
                }
            }
            return 0;
        }
        catch (JsonException) { return 0; }
    }

    private sealed class RecognitionResult
    {
        public string? Node { get; init; }
        public string? Algorithm { get; init; }
        public bool Hit { get; init; }
        public int[]? HitBox { get; init; }
        public string? Detail { get; init; }
        public MaaJobStatus Status { get; init; }
    }
}
