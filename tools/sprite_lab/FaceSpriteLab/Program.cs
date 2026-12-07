using System.Text.Json;
using FaceSpriteLab.Art;

// Face Sprite Studio — a local web lab (like tools/tts_blazor) to iterate on
// the EYES face art: render every mood + a blink live, A/B past looks
// (v1.24 flat disc / v1.25 glossy / v1.26 flat) or invent new ones, compare
// against the docs/face.png reference photo, and export the exact C++ constants
// to port the chosen direction into src/face_sprite.cpp.
// UI = one static page (wwwroot/index.html) calling the JSON APIs below.

var builder = WebApplication.CreateBuilder(args);
builder.WebHost.UseUrls(args.Length > 0 && args[0].StartsWith("http")
    ? args[0]
    : "http://localhost:5180");

var app = builder.Build();

if (!app.Environment.IsDevelopment())
    app.UseExceptionHandler("/Error", createScopeForErrors: true);
app.UseDefaultFiles(); // "/" -> wwwroot/index.html
app.UseStaticFiles();

// ---- request log: every request lands in %LOCALAPPDATA%\FaceSpriteLab\requests.log ----
var logDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "FaceSpriteLab");
Directory.CreateDirectory(logDir);
var reqLogPath = Path.Combine(logDir, "requests.log");
app.Use(async (context, next) =>
{
    await next();
    var len = context.Response.ContentLength ?? 0;
    var line = $"{DateTime.Now:yyyy-MM-dd HH:mm:ss.fff} {context.Request.Method} {context.Request.Path}{context.Request.QueryString} -> {context.Response.StatusCode} {len}B{Environment.NewLine}";
    try { File.AppendAllText(reqLogPath, line); } catch { }
});

var webJson = new JsonSerializerOptions(JsonSerializerDefaults.Web);

static Mood ParseMood(string s) =>
    Enum.TryParse<Mood>(s, true, out var m) ? m : Mood.Calm;

// ---- endpoints ----------------------------------------------------------

app.MapGet("/api/health", () => Results.Ok(new { ok = true, time = DateTime.Now.ToString("O") }));

// The preset artistic directions (name + full art JSON).
app.MapGet("/api/presets", () => Results.Json(
    ArtPose.Presets.Select(p => new { name = p.Name, art = p.Art }), webJson));

// Render a single mood frame -> { w,h, rgba (base64), openPct }.
// For TALK moods an `amp` (0..100 voice amplitude) drives the eyes AND the
// mouth exactly like the firmware (open = 72 + amp*28/100, mouth = 6+amp*30/100).
app.MapPost("/api/render", (RenderRequest req) =>
{
    var mood = ParseMood(req.Mood ?? "Calm");
    int open;
    int? mouthOpen = null;
    if ((mood == Mood.TalkQuiet || mood == Mood.TalkOpen) && req.Amp.HasValue)
    {
        int amp = Math.Clamp(req.Amp.Value, 0, 100);
        open = 72 + amp * 28 / 100;
        mouthOpen = amp;
    }
    else
    {
        open = req.OpenPct ?? req.Art.PoseFor(mood).OpenPct;
    }
    var rgba = FaceRenderer.RenderFrame(req.Art, mood, open, mouthOpen);
    return Results.Json(new
    {
        w = FaceRenderer.W, h = FaceRenderer.H,
        rgba = Convert.ToBase64String(rgba),
        openPct = Math.Clamp(open, 0, 100),
        mood = mood.ToString(),
    }, webJson);
});

// The 6-mood contact sheet -> { w,h, rgba }.
app.MapPost("/api/contact", (ContactRequest req) =>
{
    var rgba = FaceRenderer.RenderContact(req.Art, out int cw, out int ch);
    return Results.Json(new { w = cw, h = ch, rgba = Convert.ToBase64String(rgba) }, webJson);
});

// One blink loop -> { frames:[{openPct, rgba}] }.
app.MapPost("/api/blink", (BlinkRequest req) =>
{
    var (frames, opens) = FaceRenderer.RenderBlink(req.Art, ParseMood(req.Mood ?? "Calm"),
        nFrames: Math.Clamp(req.N ?? 24, 8, 40));
    var list = new object[frames.Length];
    for (int i = 0; i < frames.Length; i++)
        list[i] = new { openPct = opens[i], rgba = Convert.ToBase64String(frames[i]) };
    return Results.Json(new { frames = list }, webJson);
});

// The C++ export (constants to paste into the firmware) + the art JSON.
app.MapPost("/api/export", (ExportRequest req) => Results.Json(new
{
    name = req.Name ?? "custom",
    cpp = Export.BuildCpp(req.Art, req.Name ?? "custom"),
    json = req.Art.ToJson(),
}, webJson));

// == reference photos ==============================================
// The user's proprietary face-reference photos (face.png, face_and_mouth.png,
// “Better_cuter _view_with_expressions.png”, …) — git-ignored, served locally
// only so the lab can A/B real art. Name-only lookup (no path traversal).

static string? FindRepoDocs()
{
    var dir = new DirectoryInfo(AppContext.BaseDirectory);
    while (dir is not null)
    {
        var docs = Path.Combine(dir.FullName, "docs");
        if (Directory.Exists(docs)) return docs;
        dir = dir.Parent;
    }
    return null;
}
var docsDir = FindRepoDocs();

app.MapGet("/api/reference", (string? file) =>
{
    if (docsDir is null) return Results.Json(new { files = Array.Empty<string>() }, webJson);
    var files = Directory.GetFiles(docsDir, "*.png")
        .Select(Path.GetFileName).Where(f => f is not null).Select(f => f!).OrderBy(f => f);
    if (file is null) return Results.Json(new { files }, webJson);

    var path = Path.Combine(docsDir, Path.GetFileName(file)); // name only: no path traversal
    return File.Exists(path)
        ? Results.File(path, "image/png")
        : Results.NotFound(new { error = $"no {file} in docs/ (git-ignored reference)" });
});

// == live push to the board (v1.37.0) ===============================
// Appends `face facepreset set {json}` (+ optionally `face mood <name>`) to the
// repo-root cmd.in that tools/serial_relay.py forwards to the ESP32 (the relay
// stays the ONE serial-port owner, AGENTS.md rule 5). The TFT updates in about a
// second, no rebuild / reflash. RAM-only on the board until `facepreset save`.
var repoRoot = docsDir is null ? null : Directory.GetParent(docsDir)?.FullName;
app.MapPost("/api/push", (PushRequest req) =>
{
    if (repoRoot is null)
        return Results.Json(new { ok = false, error = "repo root not found (no docs/ above the app)" }, webJson);
    var lines = new List<string> { "face facepreset set " + Export.BuildPresetJson(req.Art) };
    if (req.PinMood && req.Mood is not null)
        lines.Add("face mood " + Export.FirmwareMoodName(ParseMood(req.Mood)));
    var cmdPath = Path.Combine(repoRoot, "cmd.in");
    try { File.AppendAllText(cmdPath, string.Join("\n", lines) + "\n"); }
    catch (Exception ex) { return Results.Json(new { ok = false, error = ex.Message }, webJson); }
    // Is a relay alive? It rewrites live.log continuously while connected.
    var log = Path.Combine(repoRoot, "live.log");
    bool relayLikely = File.Exists(log) && (DateTime.Now - File.GetLastWriteTime(log)).TotalMinutes < 10;
    return Results.Json(new { ok = true, cmdPath, lines, relayLikely }, webJson);
});

// Release a pinned mood on the board (`face mood auto`).
app.MapPost("/api/push/auto", () =>
{
    if (repoRoot is null) return Results.Json(new { ok = false, error = "repo root not found" }, webJson);
    File.AppendAllText(Path.Combine(repoRoot, "cmd.in"), "face mood auto\n");
    return Results.Json(new { ok = true }, webJson);
});

app.Run();
