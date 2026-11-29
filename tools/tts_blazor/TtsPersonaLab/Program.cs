using System.Text.Json;
using TtsPersonaLab;
using TtsPersonaLab.Services;

var builder = WebApplication.CreateBuilder(args);

// Plain web app: the TTS proxy runs server-side so API keys never reach the
// browser. The UI is a static page (wwwroot/index.html) that calls the APIs below.
builder.Services.AddSingleton<TtsKeyStore>();
builder.Services.AddHttpClient();
builder.Services.AddSingleton<TtsProxy>();
builder.Services.AddSingleton<AudioCache>();

var app = builder.Build();

if (!app.Environment.IsDevelopment())
{
    app.UseExceptionHandler("/Error", createScopeForErrors: true);
}
app.UseDefaultFiles(); // "/" -> wwwroot/index.html (plain static page, no Blazor interactivity)
app.UseStaticFiles();  // classic static file serving

// --- request log: every request lands in %LOCALAPPDATA%\TtsPersonaLab\requests.log ---
var reqLogDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "TtsPersonaLab");
Directory.CreateDirectory(reqLogDir);
var reqLogPath = Path.Combine(reqLogDir, "requests.log");
app.Use(async (context, next) =>
{
    await next();
    var len = context.Response.ContentLength ?? 0;
    var line = $"{DateTime.Now:yyyy-MM-dd HH:mm:ss.fff} {context.Request.Method} {context.Request.Path}{context.Request.QueryString} -> {context.Response.StatusCode} {len}B{Environment.NewLine}";
    try { System.IO.File.AppendAllText(reqLogPath, line); } catch { }
});

var webJson = new JsonSerializerOptions(JsonSerializerDefaults.Web);

// ---- headless API (same contract as the old Python tools/tts_server) ----
app.MapGet("/api/status", (TtsProxy proxy) => Results.Json(proxy.GetStatus(), webJson));

app.MapGet("/api/providers", (TtsProxy proxy) => Results.Json(proxy.GetProviderInfo(), webJson));

app.MapGet("/api/openrouter-usage", (TtsProxy proxy) => Results.Json(proxy.GetOpenRouterUsage(), webJson));

app.MapPost("/api/tts", async (TtsRequest req, TtsProxy proxy, HttpResponse resp, AudioCache cache) =>
{
    var result = await proxy.SynthesizeAsync(req);
    if (!result.Ok)
        return Results.Json(new { error = result.Error }, statusCode: 502);

    var id = cache.Add(result.Audio, result.ContentType);
    resp.Headers["X-TTS-Id"] = id;
    resp.Headers["X-TTS-Provider"] = result.Provider;
    resp.Headers["X-TTS-Model"] = result.Model;
    resp.Headers["X-TTS-Voice"] = result.Voice;
    resp.Headers["X-TTS-Format"] = result.Format;
    resp.Headers["X-TTS-Native-Rate"] = (result.NativeRate ?? 0).ToString();
    resp.Headers["X-TTS-Out-Rate"] = (result.OutRate ?? 0).ToString();
    resp.Headers["X-TTS-Ms"] = result.LatencyMs.ToString();
    return Results.File(result.Audio, result.ContentType);
});

app.MapPost("/api/stt", async (SttRequest req, TtsProxy proxy) =>
{
    var result = await proxy.TranscribeAsync(req);
    if (result.Error is not null)
        return Results.Json(new { error = result.Error }, statusCode: 502);
    return Results.Json(new { text = result.Text, provider = result.Provider, model = result.Model, ms = result.LatencyMs, message = result.Message });
});

app.MapGet("/api/llm-models", (TtsProxy proxy) => Results.Json(proxy.GetLlmCatalog()));

app.MapGet("/api/ai-config", (TtsProxy proxy) => Results.Json(new
{
    config = proxy.GetAiChainConfig(),
    liveFreeLlm = proxy.GetFreeLlmRotation(),
}));

app.MapPost("/api/chat", async (ChatRequest req, TtsProxy proxy) =>
{
    var result = await proxy.ChatAsync(req);
    if (result.Error is not null)
        return Results.Json(new { error = result.Error }, statusCode: 502);
    return Results.Json(new { reply = result.Reply, provider = result.Provider, model = result.Model, ms = result.LatencyMs, tokens = result.Tokens, reasoning = result.Reasoning });
});

app.MapGet("/api/audio/{id}", (HttpContext ctx, string id, AudioCache cache) =>
{
    if (!cache.TryGet(id, out var audio))
        return Results.NotFound(new { error = "Audio id not found - the server was restarted since this was synthesized. Click 'Synthesize & play' again." });

    var data = audio!.Data;
    ctx.Response.Headers.AcceptRanges = "bytes";
    var range = ctx.Request.Headers.Range.ToString();
    if (range.StartsWith("bytes=", StringComparison.OrdinalIgnoreCase))
    {
        var parts = range["bytes=".Length..].Split('-', 2);
        if (parts.Length > 0 && long.TryParse(parts[0], out var start) && start >= 0 && start < data.Length)
        {
            long end = data.Length - 1;
            if (parts.Length > 1 && long.TryParse(parts[1], out var want) && want >= start && want < data.Length)
                end = want;
            var slice = data[(int)start..(int)(end + 1)];
            ctx.Response.StatusCode = StatusCodes.Status206PartialContent;
            ctx.Response.Headers.ContentRange = $"bytes {start}-{end}/{data.Length}";
            return Results.File(slice, audio.ContentType);
        }
    }
    return Results.File(data, audio.ContentType);
});

// Browser-side error capture: the page forwards window.error / console.error here,
// and they land in %LOCALAPPDATA%\TtsPersonaLab\browser-errors.log
app.MapPost("/api/browser-log", async (HttpContext ctx) =>
{
    using var reader = new StreamReader(ctx.Request.Body);
    var msg = await reader.ReadToEndAsync();
    if (msg.Length > 4000) msg = msg[..4000];
    var dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "TtsPersonaLab");
    try
    {
        Directory.CreateDirectory(dir);
        var line = $"[{DateTime.Now:yyyy-MM-dd HH:mm:ss}] {msg}{Environment.NewLine}";
        await System.IO.File.AppendAllTextAsync(Path.Combine(dir, "browser-errors.log"), line);
    }
    catch
    {
        // logging must never break the page
    }
    return Results.Ok();
});

app.MapGet("/api/health", () => Results.Ok(new { ok = true, time = DateTime.Now.ToString("O") }));

app.Run();
