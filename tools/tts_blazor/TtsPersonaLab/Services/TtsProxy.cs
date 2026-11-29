using System.Diagnostics;
using System.Globalization;
using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace TtsPersonaLab.Services;

/// <summary>
/// C# port of tools/tts_server/tts_server.py: server-side TTS proxy for
/// Groq (OpenAI-compatible), Gemini (native REST), and OpenRouter.
/// All API keys stay on the server; the browser only ever talks to this app.
/// </summary>
public sealed class TtsProxy(TtsKeyStore keys, IHttpClientFactory httpFactory, ILogger<TtsProxy> log)
{
    private const string GroqBase = "https://api.groq.com/openai/v1";
    private const string OpenRouterBase = "https://openrouter.ai/api/v1";
    private const string GeminiBase = "https://generativelanguage.googleapis.com/v1beta";
    private const string GeminiOpenAiBase = "https://generativelanguage.googleapis.com/v1beta/openai/";
    private const string GcpBase = "https://texttospeech.googleapis.com/v1";

    private static readonly JsonSerializerOptions Camel = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };
    private static readonly object OrLock = new();
    private static OrCatalogDto? _orCache;
    private static DateTime _orCacheAt;
    private static OrUsageDto? _orUsage;
    private static DateTime _orUsageAt;
    private static List<LlmModelDto>? _orLlmCache;   // OpenRouter chat-model catalog (free + cheap)
    private static DateTime _orLlmAt;
    private static string? _orLlmError;

    /// <summary>Static note rendered under the controls: what is adjustable per provider.</summary>
    public static string AdjustNote(string provider) => provider switch
    {
        "groq" => "voice, model (EN/AR), sample_rate (16k/24k), response_format (wav/mp3), plus vocal " +
                  "directions embedded in the text: [cheerful] [whispers] [laughs] [sighs] [angry] [sad] " +
                  "[yells] [excited] [slow] [fast].",
        "gemini" => "voice, model. Audio is fixed at 24 kHz mono WAV (no rate/format control). " +
                    "8 voices: Kore, Puck, Charon, Fenrir, Aoede, Leda, Orus, Zephyr.",
        "azure" => "voice (neural names), fixed 16 kHz mono WAV (board-ready). F0 free ~0.5M chars/mo.",
        "gcp" => "voice (Neural2/Standard), fixed 16 kHz mono WAV (board-ready). Free ~1M chars/mo.",
        _ => "model (live catalog), per-model voice list, response format, speed (where supported), " +
             "sample rate (some models ignore it).",
    };

    public StatusDto GetStatus()
    {
        var or = GetOpenRouterCatalog();
        return new StatusDto(
            new Dictionary<string, bool>
            {
                ["groq"] = keys.Has("groq"),
                ["gemini"] = keys.Has("gemini"),
                ["openrouter"] = keys.Has("openrouter"),
                ["azure"] = keys.Has("azure"),
                ["gcp"] = keys.Has("gcp"),
            },
            GroqCatalogDto.Default,
            GeminiCatalogDto.Default,
            or,
            new Dictionary<string, string>
            {
                ["groq"] = AdjustNote("groq"),
                ["gemini"] = AdjustNote("gemini"),
                ["openrouter"] = AdjustNote("openrouter"),
                ["azure"] = AdjustNote("azure"),
                ["gcp"] = AdjustNote("gcp"),
            });
    }

    /// <summary>The provider directory served to the page: full provider info for the cards, plus a
    /// separate per-step ranking (STT / LLM / TTS). Weights + per-step scores live in
    /// <c>Data/providers.json</c> — edit that file and the UI reflects it on reload.</summary>
    public ProviderDirectoryDto GetProviderInfo()
    {
        var dir = LoadProviderDirectory(out _);
        var providers = dir.Providers
            .Select(p => p with
            {
                HasKey = keys.Has(p.Id),
                OrUsage = p.Id == "openrouter" ? GetOpenRouterUsage() : p.OrUsage, // live free-requests + $ budget
            })
            .ToList();

        var ranking = new Dictionary<string, List<RankedProviderDto>>();
        foreach (var step in new[] { "stt", "llm", "tts" })
        {
            var list = dir.Providers
                .Where(p => p.Scores is not null && p.Scores.ContainsKey(step))
                .Select(p => new RankedProviderDto(p.Id, p.Name, p.Scores![step],
                    ComputeScore(p.Scores![step], dir.Weights), 0))
                .OrderByDescending(r => r.Score)
                .ToList();
            for (var i = 0; i < list.Count; i++)
                list[i] = list[i] with { Rank = i + 1 };
            ranking[step] = list;
        }

        return new ProviderDirectoryDto(dir.Weights, providers, ranking);
    }

    private static readonly JsonSerializerOptions MatrixJson = new(JsonSerializerDefaults.Web);

    private ProviderDirectoryDto LoadProviderDirectory(out string? loadError)
    {
        loadError = null;
        var path = Path.Combine(AppContext.BaseDirectory, "Data", "providers.json");
        if (!File.Exists(path))
        {
            loadError = $"providers.json not found at {path}";
            return new ProviderDirectoryDto(new Dictionary<string, int>(), []);
        }
        try
        {
            return JsonSerializer.Deserialize<ProviderDirectoryDto>(File.ReadAllText(path), MatrixJson)
                   ?? new ProviderDirectoryDto(new Dictionary<string, int>(), []);
        }
        catch (Exception ex)
        {
            loadError = $"providers.json unreadable: {ex.Message}";
            return new ProviderDirectoryDto(new Dictionary<string, int>(), []);
        }
    }

    /// <summary>Weighted 0-100 score from per-criterion 0-10 scores and the shared weights (each weight * score / 10).</summary>
    private static int ComputeScore(Dictionary<string, int>? scores, Dictionary<string, int> weights)
    {
        if (scores is null) return 0;
        double sum = 0;
        foreach (var (k, w) in weights)
            if (scores.TryGetValue(k, out var s))
                sum += (double)w * s / 10.0;
        return (int)Math.Round(sum);
    }

    // ------------------------------------------------------------------ synthesize
    // ------------------------------------------------------------------ STT
    /// <summary>Transcribe audio (a 16 kHz mono WAV, base64 in the request). "auto" fails over across the
    /// configured chain (Data/ai-chain.json — default groq → azure → gcp). Otherwise one provider.</summary>
    public async Task<SttResult> TranscribeAsync(SttRequest req)
    {
        if (req.Provider == "auto")
            return await TranscribeAutoAsync(req);
        return await TranscribeSingleAsync(req);
    }

    /// <summary>Failover across the configured STT chain; stops at the first provider that returns a transcript.</summary>
    private async Task<SttResult> TranscribeAutoAsync(SttRequest req)
    {
        var cfg = GetAiChainConfig();
        var chain = cfg.Stt?.Chain is { Count: > 0 } ? cfg.Stt!.Chain! : new List<string> { "groq", "azure", "gcp" };
        SttResult? last = null;
        foreach (var p in chain)
        {
            if (keys[p] is null) continue;             // skip providers without a key
            last = await TranscribeSingleAsync(req with { Provider = p });
            if (last.Error is null) return last;       // transcript, or a 200 "no speech detected" message
        }
        return last ?? new SttResult("", req.Provider, "", 0, "no STT provider available (all chained providers missing a key)");
    }

    /// <summary>Transcribe with a single provider.</summary>
    private async Task<SttResult> TranscribeSingleAsync(SttRequest req)
    {
        var provider = req.Provider;
        if (provider is not ("groq" or "gcp" or "azure"))
            return new SttResult("", provider, "", 0, "provider must be groq|gcp|azure");
        if (string.IsNullOrWhiteSpace(req.AudioB64))
            return new SttResult("", provider, "", 0, "no audio provided");
        byte[] audio;
        try { audio = Convert.FromBase64String(req.AudioB64); }
        catch (Exception) { return new SttResult("", provider, "", 0, "audio base64 is invalid"); }
        var key = keys[provider];
        if (key is null)
            return new SttResult("", provider, "", 0, $"no API key configured for '{provider}'");

        var model = req.Model ?? (provider == "groq" ? "whisper-large-v3-turbo" : "default");
        var sw = Stopwatch.StartNew();
        try
        {
            (var status, var text, var errBody) = provider switch
            {
                "groq" => await GroqSttAsync(audio, req.Language, req.Model, key),
                "azure" => await AzureSttAsync(audio, req.Language, key, keys["azureRegion"] ?? "northeurope"),
                _ => await GcpSttAsync(audio, req.Language, req.SampleRate, key),
            };
            sw.Stop();
            if (status >= 400)
                return new SttResult("", provider, model, sw.ElapsedMilliseconds,
                    UserMessage(status, Encoding.UTF8.GetBytes(errBody), provider));
            // Upstream said "all good" but returned nothing to transcribe (GCP is strict: pure
            // tones/noise → "no speech detected"). That is NOT a proxy failure, so return a 200 with
            // a readable message instead of a confusing 502 + null error.
            if (string.IsNullOrWhiteSpace(text))
                return new SttResult("", provider, model, sw.ElapsedMilliseconds, null,
                    provider is "gcp" or "azure" ? errBody : "no speech detected");
            return new SttResult(text, provider, model, sw.ElapsedMilliseconds, null);
        }
        catch (TaskCanceledException)
        {
            return new SttResult("", provider, model, 0, "upstream timed out (40 s)");
        }
        catch (Exception ex)
        {
            log.LogWarning(ex, "STT {Provider} failed", provider);
            return new SttResult("", provider, model, 0, $"request failed: {ex.Message}");
        }
    }

    /// <summary>ISO-639-1 codes the Groq Whisper endpoint accepts (from its "unsupported language"
    /// 400 error). It does NOT accept BCP-47 locale tags such as "en-US".</summary>
    private static readonly HashSet<string> GroqLanguages = new(StringComparer.OrdinalIgnoreCase)
    {
        "oc","tt","ru","hy","nn","sa","uk","ta","sk","fa","lv","az","lo","fo","ko","ja","nl","da","no","bg",
        "mr","tk","la","am","su","en","ar","fi","th","eu","yi","uz","ps","pl","sr","kk","ht","mt","bo","as",
        "jv","zh","he","mi","ne","sq","gl","lb","mg","pt","hi","hr","lt","bn","tg","tl","ha","vi","br","is",
        "sn","yo","fr","hu","ur","te","sw","pa","so","ka","de","ml","et","mn","km","my","haw","ln","sv","ms",
        "kn","be","sd","tr","mk","bs","ba","ca","si","af","id","el","gu","yue","es","it","cs","ro","cy","sl",
    };

    /// <summary>Normalize a language tag for Groq. The UI sends BCP-47 tags ("en-US", "en-GB", ...)
    /// which GCP needs, so strip the region/script part to the ISO-639-1 base code and verify it is
    /// one Groq actually supports; anything unrecognized falls back to "en".</summary>
    private static string GroqLanguage(string? language)
    {
        var tag = (language ?? "").Trim();
        if (tag.Length == 0) return "en";
        var code = tag;
        var dash = tag.IndexOf('-');
        if (dash > 0) code = tag[..dash];          // "en-US" -> "en"
        return GroqLanguages.Contains(code) ? code.ToLowerInvariant() : "en";
    }

    private async Task<(int Status, string Transcript, string ErrorBody)> GroqSttAsync(
        byte[] audio, string language, string? model, string key)
    {
        using var client = httpFactory.CreateClient();
        client.Timeout = TimeSpan.FromSeconds(40);
        using var reqMsg = new HttpRequestMessage(HttpMethod.Post, GroqBase + "/audio/transcriptions");
        reqMsg.Headers.Authorization = new AuthenticationHeaderValue("Bearer", key);
        using var form = new MultipartFormDataContent();
        var file = new ByteArrayContent(audio);
        file.Headers.ContentType = new MediaTypeHeaderValue("audio/wav");
        form.Add(file, "file", "speech.wav");
        form.Add(new StringContent(model ?? "whisper-large-v3-turbo"), "model");
        form.Add(new StringContent(GroqLanguage(language)), "language");
        reqMsg.Content = form;
        using var resp = await client.SendAsync(reqMsg, HttpCompletionOption.ResponseContentRead);
        var body = await resp.Content.ReadAsStringAsync();
        if ((int)resp.StatusCode >= 400) return ((int)resp.StatusCode, "", body);
        try
        {
            using var doc = JsonDocument.Parse(body);
            if (doc.RootElement.TryGetProperty("text", out var t))
                return (200, t.GetString() ?? "", "");
        }
        catch (Exception) { }
        return (200, body.Trim(), "");
    }

    private async Task<(int Status, string Transcript, string ErrorBody)> GcpSttAsync(
        byte[] audio, string language, int sampleRate, string key)
    {
        // Cloud Speech-to-Text expects raw PCM (no WAV header) for LINEAR16.
        var pcm = StripWavHeader(audio) ?? audio;
        var payload = new
        {
            config = new { encoding = "LINEAR16", sampleRateHertz = sampleRate, languageCode = language },
            audio = new { content = Convert.ToBase64String(pcm) },
        };
        var url = $"https://speech.googleapis.com/v1/speech:recognize?key={Uri.EscapeDataString(key)}";
        var (status, body) = await PostJsonAsync(url, payload, null);
        if (status != 200) return (status, "", Encoding.UTF8.GetString(body));
        try
        {
            using var doc = JsonDocument.Parse(body);
            if (doc.RootElement.TryGetProperty("results", out var results))
                foreach (var res in results.EnumerateArray())
                {
                    if (!res.TryGetProperty("alternatives", out var alts)) continue;
                    foreach (var alt in alts.EnumerateArray())
                    {
                        // GCP sometimes emits alternative objects with no "transcript" at all
                        // (e.g. {} for a clip it processed but found no words in) — skip those
                        // instead of throwing and reporting a misleading "unrecognized" error.
                        if (!alt.TryGetProperty("transcript", out var tr)) continue;
                        var t = tr.GetString();
                        if (!string.IsNullOrEmpty(t)) return (200, t, "");
                    }
                }
            return (200, "", "no speech detected");
        }
        catch (Exception ex)
        {
            log.LogWarning(ex, "unparseable GCP STT response: {Body}",
                Encoding.UTF8.GetString(body).Length > 800 ? Encoding.UTF8.GetString(body)[..800] : Encoding.UTF8.GetString(body));
            return (200, "", "unrecognized GCP response (raw body logged server-side)");
        }
    }

    private async Task<(int Status, string Transcript, string ErrorBody)> AzureSttAsync(
        byte[] audio, string language, string key, string region)
    {
        // Short-audio (≤60 s) REST recognition: POST the WAV bytes straight to the Speech resource.
        // Azure STT uses BCP-47 language tags (e.g. "en-US"), which is exactly what the UI sends.
        var lang = string.IsNullOrWhiteSpace(language) ? "en-US" : language;
        var url = $"https://{region}.stt.speech.microsoft.com/speech/recognition/conversation/cognitiveservices/v1" +
                  $"?language={Uri.EscapeDataString(lang)}&format=simple";
        using var client = httpFactory.CreateClient();
        client.Timeout = TimeSpan.FromSeconds(40);
        using var reqMsg = new HttpRequestMessage(HttpMethod.Post, url);
        reqMsg.Headers.TryAddWithoutValidation("Ocp-Apim-Subscription-Key", key);
        reqMsg.Content = new ByteArrayContent(audio);
        // Note: the codecs parameter value must be quoted — an unquoted "audio/pcm" (contains '/')
        // is rejected by .NET's strict media-type parser (FormatException).
        reqMsg.Content.Headers.ContentType = MediaTypeHeaderValue.Parse("audio/wav; codecs=\"audio/pcm\"; samplerate=16000");
        using var resp = await client.SendAsync(reqMsg, HttpCompletionOption.ResponseContentRead);
        var body = await resp.Content.ReadAsStringAsync();
        if ((int)resp.StatusCode >= 400) return ((int)resp.StatusCode, "", body);
        try
        {
            using var doc = JsonDocument.Parse(body);
            var status = doc.RootElement.TryGetProperty("RecognitionStatus", out var rs) ? rs.GetString() : null;
            if (status == "Success" && doc.RootElement.TryGetProperty("DisplayText", out var dt) &&
                !string.IsNullOrWhiteSpace(dt.GetString()))
                return (200, dt.GetString() ?? "", "");
            // No transcript on a 200 — either no speech at all (NoMatch / silence timeouts) or the
            // recognizer accepted a clip but produced nothing. Either way: nothing to show the user.
            return (200, "", status == "Error" ? "azure RecognitionStatus=Error, no transcript" : "no speech detected");
        }
        catch (Exception)
        {
            return (200, "", "unrecognized Azure response");
        }
    }

    /// <summary>Slice out the raw PCM samples of a WAV (for GCP, which wants LINEAR16 without the header).</summary>
    private static byte[]? StripWavHeader(byte[] data)
    {
        if (WavInfo(data) is not { Pcm: true }) return data;
        var off = 12;
        while (off + 8 <= data.Length)
        {
            var id = Encoding.ASCII.GetString(data, off, 4);
            var size = BitConverter.ToInt32(data, off + 4);
            if (id == "data")
            {
                var start = off + 8;
                var len = (size >= 0 && size <= data.Length - start) ? size : data.Length - start;
                var pcm = new byte[len];
                Array.Copy(data, start, pcm, 0, len);
                return pcm;
            }
            off += 8 + size + (size & 1);
        }
        return data;
    }

    // ------------------------------------------------------------------ LLM (chat)
    /// <summary>System prompt matching the firmware default ("reply in one or two short sentences").</summary>
    public static string DefaultSystem => "You are a friendly assistant on a small embedded device. Reply in one or two short sentences.";

    public static string DefaultChatModel(string provider) => provider switch
    {
        "groq" => "openai/gpt-oss-20b",
        "gemini" => "gemini-3.1-flash-lite",
        _ => "nvidia/nemotron-3-ultra-550b-a55b:free", // live-verified 2026-11-28; :free tiers shift, pick another from the catalog if it 429s
    };

    /// <summary>Static catalog per provider (OpenRouter list is live); defaults are flagged for the UI.</summary>
    public LlmCatalogDto GetLlmCatalog()
    {
        var (or, orErr) = GetOpenRouterLlmModels();
        var defaults = new Dictionary<string, string>
        {
            ["groq"] = DefaultChatModel("groq"),
            ["gemini"] = DefaultChatModel("gemini"),
            ["openrouter"] = DefaultChatModel("openrouter"),
        };
        var models = new Dictionary<string, List<LlmModelDto>>
        {
            ["groq"] =
            [
                new("openai/gpt-oss-20b", "GPT-OSS 20B — fast", "128k", "free", true, true),
                new("openai/gpt-oss-120b", "GPT-OSS 120B — stronger", "128k", "free", true),
            ],
            ["gemini"] =
            [
                new("gemini-3.1-flash-lite", "flash-lite (stable, free)", "1M", "free tier", true, true),
                new("gemini-3.1-flash", "flash", "1M", "free tier", true),
                new("gemini-3.8-flash", "flash — may 503 on overload", "1M", "free tier", true),
                new("gemini-2.5-flash-preview", "2.5 flash preview", "1M", "free tier", true),
                new("gemini-2.5-pro-preview", "2.5 pro preview", "2M", "paid tier", false),
            ],
            ["openrouter"] = or,
        };
        return new LlmCatalogDto(models, defaults, orErr);
    }

    /// <summary>Chat. "auto" rotates OpenRouter's live free models and then falls back to the configured
    /// cheap paid reasoning backup (Data/ai-chain.json). Otherwise a single provider/model call.</summary>
    public async Task<ChatResult> ChatAsync(ChatRequest req)
    {
        if (req.Provider == "auto")
            return await ChatAutoAsync(req);
        return await ChatSingleAsync(req);
    }

    private static int _llmRing;   // rotation cursor for the "auto" LLM strategy

    private async Task<ChatResult> ChatAutoAsync(ChatRequest req)
    {
        var cfg = GetAiChainConfig();
        var free = GetFreeLlmRotation();   // live :free text models (openrouter/* routers excluded)
        if (free.Count == 0 && cfg.Llm?.FreeModels is { Count: > 0 })
            free = cfg.Llm.FreeModels;     // config snapshot when the live catalog is unreachable
        if (free.Count == 0)
            return new ChatResult("", req.Provider, "", 0, null, "no OpenRouter free LLM models available");

        // spread the load: start the ring at a rotating cursor, not always front-to-back
        var start = System.Threading.Interlocked.Increment(ref _llmRing) % free.Count;
        var order = new List<string>();
        for (var i = 0; i < free.Count; i++) order.Add(free[(((start + i) % free.Count) + free.Count) % free.Count]);

        var backup = cfg.Llm?.PaidBackup;
        var lastError = new ChatResult("", req.Provider, "", 0, null, "all free + backup models failed");
        foreach (var model in order)
        {
            var r = await ChatSingleAsync(req with { Provider = "openrouter", Model = model });
            lastError = r;
            if (r.Error is null) return r;    // answered — report the actual model that spoke
        }
        if (backup is not null && !string.IsNullOrEmpty(backup.Model))
        {
            var r = await ChatSingleAsync(req with { Provider = backup.Provider, Model = backup.Model });
            if (r.Error is null) return r;
            lastError = r;
        }
        return lastError;
    }

    /// <summary>Single provider/model chat (the "auto" path fans out to this).</summary>
    private async Task<ChatResult> ChatSingleAsync(ChatRequest req)
    {
        var provider = req.Provider;
        if (provider is not ("groq" or "gemini" or "openrouter"))
            return new ChatResult("", provider, "", 0, null, "provider must be groq|gemini|openrouter");
        if (string.IsNullOrWhiteSpace(req.Message))
            return new ChatResult("", provider, "", 0, null, "message is empty");
        var key = keys[provider];
        if (key is null)
            return new ChatResult("", provider, "", 0, null, $"no API key configured for '{provider}'");

        var model = string.IsNullOrWhiteSpace(req.Model) ? DefaultChatModel(provider) : req.Model;
        var url = provider switch
        {
            "groq" => GroqBase + "/chat/completions",
            "gemini" => GeminiOpenAiBase + "chat/completions",
            _ => OpenRouterBase + "/chat/completions",
        };

        var payload = new Dictionary<string, object?>
        {
            ["model"] = model,
            ["messages"] = new object[]
            {
                new { role = "system", content = string.IsNullOrWhiteSpace(req.System) ? DefaultSystem : req.System },
                new { role = "user", content = req.Message },
            },
        };
        if (req.Temperature is double t) payload["temperature"] = Math.Clamp(t, 0, 2);
        if (req.MaxTokens is int mt and > 0) payload["max_tokens"] = mt;

        // OpenRouter wants the app identity for its leaderboard/allowlist.
        var headers = provider == "openrouter"
            ? new Dictionary<string, string> { ["HTTP-Referer"] = "http://localhost:5178", ["X-Title"] = "TTS Persona Lab" }
            : null;

        var sw = Stopwatch.StartNew();
        try
        {
            var (status, body) = await PostJsonAsync(url, payload, key, headers);
            sw.Stop();
            if (status >= 400)
                return new ChatResult("", provider, model, sw.ElapsedMilliseconds, null,
                    UserMessage(status, body, provider));
            using var doc = JsonDocument.Parse(body);
            if (!doc.RootElement.TryGetProperty("choices", out var choices) || choices.GetArrayLength() == 0)
                return new ChatResult("", provider, model, sw.ElapsedMilliseconds, null, "no choices in LLM response");
            var content = choices[0].TryGetProperty("message", out var msg) && msg.TryGetProperty("content", out var c)
                ? c.GetString() : null;
            // Reasoning models (gpt-oss, nemotron, deepseek…) stream their chain-of-thought in a
            // separate "reasoning" field and can spend the whole max_tokens budget there — content
            // comes back empty with finish_reason "length". Surface that so the lab can explain it.
            var reasoning = msg.ValueKind == JsonValueKind.Object && msg.TryGetProperty("reasoning", out var rz)
                ? rz.GetString() : null;
            int? tokens = null;
            if (doc.RootElement.TryGetProperty("usage", out var usage) &&
                usage.TryGetProperty("total_tokens", out var tt) && tt.ValueKind == JsonValueKind.Number)
                tokens = tt.GetInt32();
            return new ChatResult(content ?? "", provider, model, sw.ElapsedMilliseconds, tokens, null, reasoning);
        }
        catch (TaskCanceledException)
        {
            return new ChatResult("", provider, model, 0, null, "upstream timed out (40 s)");
        }
        catch (Exception ex)
        {
            log.LogWarning(ex, "Chat {Provider} failed", provider);
            return new ChatResult("", provider, model, 0, null, $"request failed: {ex.Message}");
        }
    }

    /// <summary>OpenRouter chat-model catalog: text-capable models, free first then cheapest, capped at 200.</summary>
    private (List<LlmModelDto> Models, string? Error) GetOpenRouterLlmModels()
    {
        lock (OrLock)
        {
            if (_orLlmCache is not null && DateTime.UtcNow - _orLlmAt < TimeSpan.FromHours(1))
                return (_orLlmCache, _orLlmError);
            try
            {
                using var client = httpFactory.CreateClient();
                client.Timeout = TimeSpan.FromSeconds(30);
                using var req = new HttpRequestMessage(HttpMethod.Get, OpenRouterBase + "/models");
                req.Headers.TryAddWithoutValidation("HTTP-Referer", "http://localhost:5178");
                req.Headers.TryAddWithoutValidation("X-Title", "TTS Persona Lab");
                using var resp = client.Send(req, HttpCompletionOption.ResponseContentRead);
                var body = resp.Content.ReadAsStringAsync().GetAwaiter().GetResult();
                if (!resp.IsSuccessStatusCode)
                {
                    _orLlmCache = []; _orLlmAt = DateTime.UtcNow;
                    _orLlmError = $"openrouter /models -> {(int)resp.StatusCode}";
                    return ([], _orLlmError);
                }
                using var doc = JsonDocument.Parse(body);
                var temp = new List<(string Id, string Name, string? Ctx, double Prompt, double Comp, bool Free)>();
                foreach (var m in doc.RootElement.GetProperty("data").EnumerateArray())
                {
                    var id = m.GetProperty("id").GetString();
                    if (string.IsNullOrEmpty(id)) continue;
                    // keep chat-capable (text-in) models only
                    if (m.TryGetProperty("architecture", out var arch) &&
                        arch.TryGetProperty("input_modalities", out var mods) &&
                        mods.ValueKind == JsonValueKind.Array &&
                        !mods.EnumerateArray().Any(x => x.GetString() == "text"))
                        continue;

                    var name = m.TryGetProperty("name", out var nm) ? nm.GetString() ?? id : id;
                    string? ctx = null;
                    if (m.TryGetProperty("context_length", out var cl) && cl.ValueKind == JsonValueKind.Number)
                        ctx = cl.GetInt64().ToString();

                    double prompt = 0, completion = 0, request = 0;
                    if (m.TryGetProperty("pricing", out var pr) && pr.ValueKind == JsonValueKind.Object)
                    {
                        prompt = Usd1m(pr, "prompt");
                        completion = Usd1m(pr, "completion");
                        request = Usd1m(pr, "request");
                    }
                    var isFree = id.EndsWith(":free", StringComparison.Ordinal) || (prompt <= 0 && completion <= 0 && request <= 0);
                    // "free and cheap" only: drop models that cost >= $1 per 1M input+output tokens
                    if (!isFree && prompt + completion >= 1.0) continue;
                    temp.Add((id, name, ctx, prompt, completion, isFree));
                }
                // free first, then cheapest combined price
                temp.Sort((a, b) =>
                {
                    var f = b.Free.CompareTo(a.Free);
                    return f != 0 ? f : (a.Prompt + a.Comp).CompareTo(b.Prompt + b.Comp);
                });
                var def = DefaultChatModel("openrouter");
                var list = temp.Take(200).Select(t => new LlmModelDto(t.Id, t.Name, t.Ctx,
                    t.Free ? "free" : $"${t.Prompt:F2}/${t.Comp:F2} per 1M tok", t.Free, t.Id == def)).ToList();
                _orLlmCache = list;
                _orLlmAt = DateTime.UtcNow;
                _orLlmError = null;
                return (list, null);
            }
            catch (Exception ex)
            {
                _orLlmCache = []; _orLlmAt = DateTime.UtcNow;
                _orLlmError = $"openrouter catalog failed: {ex.Message}";
                return ([], _orLlmError);
            }
        }
    }

    /// <summary>Parse an OpenRouter pricing field (per-token USD string) into dollars per 1M tokens.</summary>
    private static double Usd1m(JsonElement pricing, string field)
    {
        if (pricing.ValueKind != JsonValueKind.Object || !pricing.TryGetProperty(field, out var v) || v.ValueKind != JsonValueKind.String)
            return 0;
        return double.TryParse(v.GetString(), NumberStyles.Any, CultureInfo.InvariantCulture, out var d) ? d * 1_000_000 : 0;
    }

    /// <summary>Built-in chains (used when Data/ai-chain.json is missing or unreadable).</summary>
    private static readonly AiChainConfigDto DefaultAiChain = new(
        new AiStepConfigDto("rotate-openrouter-free-then-paid",
            FreeModels:
            [
                "nvidia/nemotron-3-ultra-550b-a55b:free", "nvidia/nemotron-3-nano-omni-30b-a3b-reasoning:free",
                "google/gemma-4-31b-it:free", "nvidia/nemotron-3.5-lightning:free", "google/gemma-4-26b-a4b-it:free",
                "particle-ai/particle-1:free", "baidu/ernie-5.5-flash-preview:free", "liquid/lfm-3-1.7b:free",
                "recursive/flint-v1.0:free", "nvidia/nemotron-3.5-super-vl:free",
            ],
            PaidBackup: new AiBackupDto("openrouter", "deepseek/deepseek-v4-flash", "cheap reasoning backup · ~$0.27/M · 1M ctx"),
            Note: "live-verified 2026-11-28"),
        new AiStepConfigDto("failover", Chain: ["groq", "azure", "gcp"]),
        new AiStepConfigDto("failover", Chain: ["groq", "azure", "gcp"]));

    /// <summary>The rotation/failover chains from <c>Data/ai-chain.json</c> (fall back to built-in defaults).</summary>
    public AiChainConfigDto GetAiChainConfig()
    {
        var path = Path.Combine(AppContext.BaseDirectory, "Data", "ai-chain.json");
        if (!File.Exists(path)) return DefaultAiChain;
        try
        {
            return JsonSerializer.Deserialize<AiChainConfigDto>(File.ReadAllText(path), MatrixJson) ?? DefaultAiChain;
        }
        catch (Exception)
        {
            return DefaultAiChain;
        }
    }

    /// <summary>OpenRouter price-0 router/aggregator models that aren't real "free tier" chat models —
    /// excluded from the auto LLM rotation (they can route to paid models or aren't chat models).</summary>
    private static readonly HashSet<string> RouterLlmIds = new(StringComparer.OrdinalIgnoreCase)
    {
        "openrouter/auto", "openrouter/auto-code", "openrouter/auto-beta", "openrouter/free",
        "openrouter/bodybuilder", "openrouter/fusion", "openrouter/pareto-code",
        "nvidia/switchyard", "typesafe/jev-router", "~unbiased/pareto-latest",
    };

    /// <summary>Live OpenRouter free text models for the "auto" LLM rotation (real :free models only —
    /// openrouter/* and ~ alias routers and Lyria audio/music models are excluded).</summary>
    public List<string> GetFreeLlmRotation()
    {
        var (models, _) = GetOpenRouterLlmModels();
        return models
            .Where(m => m.Free
                && !RouterLlmIds.Contains(m.Id)
                && !m.Id.StartsWith("openrouter/", StringComparison.OrdinalIgnoreCase)
                && !m.Id.StartsWith("~", StringComparison.Ordinal)
                && !m.Id.Contains("lyria", StringComparison.OrdinalIgnoreCase))
            .Select(m => m.Id)
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .ToList();
    }

    /// <summary>Synthesize. "auto" fails over across the configured TTS chain (Data/ai-chain.json —
    /// default groq → azure → gcp). Otherwise a single provider call.</summary>
    public async Task<TtsResult> SynthesizeAsync(TtsRequest req)
    {
        if (req.Provider == "auto")
            return await SynthesizeAutoAsync(req);
        return await SynthesizeSingleAsync(req);
    }

    /// <summary>Failover across the configured TTS chain; stops at the first provider that renders audio.</summary>
    private async Task<TtsResult> SynthesizeAutoAsync(TtsRequest req)
    {
        var cfg = GetAiChainConfig();
        var chain = cfg.Tts?.Chain is { Count: > 0 } ? cfg.Tts!.Chain! : new List<string> { "groq", "azure", "gcp" };
        TtsResult? last = null;
        foreach (var p in chain)
        {
            if (keys[p] is null) continue;
            last = await SynthesizeSingleAsync(req with { Provider = p });
            if (last.Error is null) return last;       // audio rendered by that provider
        }
        return last ?? Err("no TTS provider available (all chained providers missing a key)");
    }

    /// <summary>Synthesize with a single provider.</summary>
    private async Task<TtsResult> SynthesizeSingleAsync(TtsRequest req)
    {
        var provider = req.Provider;
        if (provider is not ("groq" or "gemini" or "openrouter" or "azure" or "gcp"))
            return Err("provider must be groq|gemini|openrouter|azure|gcp");
        if (string.IsNullOrWhiteSpace(req.Text))
            return Err("text is empty");
        if (req.Text.Length > 4000)
            return Err("text too long (max 4000 chars)");
        var key = keys[provider];
        if (key is null)
            return Err($"no API key configured for '{provider}'");

        var sw = Stopwatch.StartNew();
        try
        {
            var voiceUsed = req.Voice ?? "";
            (int Status, byte[] Body) result;
            if (provider == "groq")
            {
                var g = await GroqAsync(req, key);          // validated + fallback voice
                result = (g.Status, g.Body);
                voiceUsed = g.Voice;
            }
            else
            {
                result = provider switch
                {
                    "gemini" => await GeminiAsync(req, key),
                    "openrouter" => await OpenRouterAsync(req, key),
                    "azure" => await AzureAsync(req, key, keys["azureRegion"] ?? "northeurope"),
                    _ => await GcpAsync(req, key),
                };
            }
            var status = result.Status;
            var body = result.Body;
            sw.Stop();

            if (status >= 400)
                return Err(UserMessage(status, body, provider), sw.ElapsedMilliseconds);

            var format = "wav";
            int? native = null;
            var info = WavInfo(body);
            if (info is not null)
            {
                native = info.Value.Rate;
                format = "wav";
            }
            else if (IsMp3(body))
            {
                format = "mp3";
            }
            else
            {
                format = "bin"; // raw pcm / unknown container — not resamplable here
            }

            var outRate = native;
            if (req.Resample && format == "wav")
            {
                var target = req.ResampleRate > 0 ? req.ResampleRate : 16000;
                var resampled = ResampleWav(body, target);
                if (resampled is not null)
                {
                    body = resampled;
                    outRate = target;
                }
            }

            if (format == "wav")
            {
                // Some providers (Groq) stream a WAV with data/RIFF sizes = 0xFFFFFFFF
                // ("unknown length"). Browsers refuse to play those, so repair the sizes.
                var fixedWav = FixWavSizes(body);
                if (fixedWav is not null) body = fixedWav;
            }

            var contentType = format switch
            {
                "wav" => "audio/wav",
                "mp3" => "audio/mpeg",
                _ => "application/octet-stream",
            };
            return new TtsResult(body, contentType, provider,
                req.Model ?? "", voiceUsed, format, native, outRate,
                sw.ElapsedMilliseconds, null);
        }
        catch (TaskCanceledException)
        {
            return Err("upstream timed out (40 s)");
        }
        catch (Exception ex)
        {
            log.LogWarning(ex, "TTS {Provider} failed", provider);
            return Err($"request failed: {ex.Message}");
        }
    }

    private static TtsResult Err(string message, long ms = 0) =>
        new([], "", "", "", "", "", null, null, ms, message);

    /// <summary>Render a clean, actionable upstream-error message instead of dumping the raw
    /// provider JSON at the user. Gemini's free tier is only 10 TTS requests/day per model, so a
    /// 429 there means "exhausted for now" — we surface that plainly with the reset hint and a
    /// pointer to Groq (the board's free primary path) rather than the verbose Google blob.</summary>
    private static string UserMessage(int status, byte[] body, string provider)
    {
        var raw = UpstreamMessage(body);
        if (status == 429 && provider == "gemini")
        {
            var retry = RetryDelay(raw);
            var reset = retry is not null
                ? $"Gemini resets in about {retry.Value.TotalHours:F1} h."
                : "The limit resets ~daily.";
            return $"Gemini free tier has hit its TTS quota (10 requests/day). " +
                   "Use provider 'groq' instead — free and much higher limits. " +
                   $"{reset} See https://aistudio.google.com/docs/rate-limits for details.";
        }
        return $"upstream HTTP {status}: {raw}";
    }

    /// <summary>Parse Google's "Please retry in 17h17m30.24893685s." quota hint into a TimeSpan.</summary>
    private static TimeSpan? RetryDelay(string message)
    {
        var m = Regex.Match(message, @"retry in (?:(\d+)h)?(?:(\d+)m)?([\d.]+)s");
        if (!m.Success) return null;
        var h = m.Groups[1].Success ? double.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture) : 0;
        var min = m.Groups[2].Success ? double.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture) : 0;
        var s = m.Groups[3].Success ? double.Parse(m.Groups[3].Value, CultureInfo.InvariantCulture) : 0;
        if (h + min + s == 0) return null;
        return TimeSpan.FromHours(h) + TimeSpan.FromMinutes(min) + TimeSpan.FromSeconds(s);
    }

    private static string UpstreamMessage(byte[] body)
    {
        try
        {
            using var doc = JsonDocument.Parse(body);
            if (doc.RootElement.TryGetProperty("error", out var err))
            {
                if (err.ValueKind == JsonValueKind.Object && err.TryGetProperty("message", out var m))
                    return m.GetString() ?? err.GetRawText();
                return err.GetString() ?? err.GetRawText();
            }
        }
        catch (Exception)
        {
            // fall through to raw body
        }
        var raw = Encoding.UTF8.GetString(body).Trim();
        return raw.Length > 800 ? raw[..800] : raw;
    }

    // ------------------------------------------------------------------ providers
    /// <summary>Voices Groq's canopylabs/orpheus-v1-english accepts right now (from its own
    /// "voice must be one of" 400, verified 2026-11-28). The list has changed before — the
    /// fallbacks in <see cref="GroqAsync"/> keep the lab working when it changes again.</summary>
    private static readonly HashSet<string> GroqVoices = new(StringComparer.OrdinalIgnoreCase)
    {
        "autumn", "diana", "hannah", "austin", "daniel", "troy",
    };

    private async Task<(int Status, byte[] Body, string Voice)> GroqAsync(TtsRequest req, string key)
    {
        var requested = string.IsNullOrWhiteSpace(req.Voice) ? "troy" : req.Voice;
        var voice = GroqVoices.Contains(requested) ? requested : "troy";   // never send a stale voice
        var payload = new Dictionary<string, object?>
        {
            ["model"] = req.Model ?? "canopylabs/orpheus-v1-english",
            ["input"] = req.Text,
            ["voice"] = voice,
            ["response_format"] = string.IsNullOrEmpty(req.Format) ? "wav" : req.Format,
        };
        if (req.SampleRate is int sr) payload["sample_rate"] = sr;
        var url = GroqBase + "/audio/speech";
        var (status, body) = await PostJsonAsync(url, payload, key);
        // Belt & braces: if the upstream still rejects the voice (list changed out from under us),
        // retry once with the default instead of surfacing a hard error. The response reports the
        // actual voice used via X-TTS-Voice.
        if (status == 400 && Encoding.UTF8.GetString(body).Contains("voice must be one of", StringComparison.OrdinalIgnoreCase))
        {
            payload["voice"] = "troy";
            (status, body) = await PostJsonAsync(url, payload, key);
            voice = "troy";
        }
        return (status, body, voice);
    }

    private async Task<(int Status, byte[] Body)> GeminiAsync(TtsRequest req, string key)
    {
        var model = req.Model ?? "gemini-3.8-flash-tts";
        var payload = new
        {
            contents = new[] { new { parts = new[] { new { text = req.Text } } } },
            generationConfig = new
            {
                responseModalities = new[] { "AUDIO" },
                speechConfig = new
                {
                    voiceConfig = new { prebuiltVoiceConfig = new { voiceName = req.Voice ?? "Kore" } },
                },
            },
        };
        var url = $"{GeminiBase}/models/{model}:generateContent?key={Uri.EscapeDataString(key)}";
        var (status, body) = await PostJsonAsync(url, payload, null);
        if (status != 200) return (status, body);

        using var doc = JsonDocument.Parse(body);
        if (doc.RootElement.TryGetProperty("candidates", out var cands) &&
            cands.GetArrayLength() > 0)
        {
            foreach (var part in cands[0].GetProperty("content").GetProperty("parts").EnumerateArray())
            {
                if (part.TryGetProperty("inlineData", out var inline) &&
                    inline.TryGetProperty("data", out var data))
                {
                    return (200, Convert.FromBase64String(data.GetString() ?? ""));
                }
            }
        }
        return (500, Encoding.UTF8.GetBytes("{\"error\":\"Gemini returned no audio part\"}"));
    }

    private async Task<(int Status, byte[] Body)> OpenRouterAsync(TtsRequest req, string key)
    {
        GetOpenRouterCatalog(); // ensure the cached catalog is warm so per-model voices/formats are honoured
        var model = req.Model ?? "google/gemini-3.8-flash-tts";
        var fmt = PickFormat(model, req.Format);
        var voice = PickVoice(model, req.Voice);

        var payload = new Dictionary<string, object?>
        {
            ["model"] = model,
            ["input"] = req.Text,
            ["voice"] = voice,
        };
        if (!string.IsNullOrEmpty(fmt)) payload["response_format"] = fmt;
        // sample_rate only matters/applies to WAV; mp3/pcm models ignore or reject it
        if (fmt == "wav" && req.SampleRate is int sr) payload["sample_rate"] = sr;
        if (req.Speed is double sp) payload["speed"] = sp;
        return await PostJsonAsync(OpenRouterBase + "/audio/speech", payload, key);
    }

    /// <summary>Pick a response_format the model actually supports; falls back to wav → mp3 → pcm.</summary>
    private static string? PickFormat(string model, string? requested)
    {
        var supported = _orCache?.Models?.FirstOrDefault(x => x.Id == model)?.Formats;
        if (supported is { Count: > 0 })
        {
            var want = requested ?? (supported.Contains("wav") ? "wav" : supported[0]);
            if (supported.Contains(want)) return want;
            if (supported.Contains("mp3")) return "mp3";
            if (supported.Contains("pcm")) return "pcm";
            return supported[0];
        }
        return string.IsNullOrEmpty(requested) ? "wav" : requested;
    }

    /// <summary>Pick a voice the model actually offers; falls back to its first voice (avoids "Unknown voice" 400s).</summary>
    private static string? PickVoice(string model, string? requested)
    {
        var voices = _orCache?.Models?.FirstOrDefault(x => x.Id == model)?.Voices;
        if (voices is { Count: > 0 })
        {
            if (requested is not null && voices.Contains(requested)) return requested;
            return voices[0];
        }
        return requested ?? "Kore";
    }

    private async Task<(int Status, byte[] Body)> AzureAsync(TtsRequest req, string key, string region)
    {
        var url = $"https://{region}.tts.speech.microsoft.com/cognitiveservices/v1";
        var voice = req.Voice ?? "en-US-EmmaNeural";
        // Request 16 kHz mono PCM natively — board-ready, no resample needed.
        var ssml = $"<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='en-US'>" +
                   $"<voice name='{Xml(voice)}'>{Xml(req.Text)}</voice></speak>";

        using var client = httpFactory.CreateClient();
        client.Timeout = TimeSpan.FromSeconds(40);
        using var reqMsg = new HttpRequestMessage(HttpMethod.Post, url);
        reqMsg.Version = HttpVersion.Version11;
        reqMsg.VersionPolicy = HttpVersionPolicy.RequestVersionOrLower;
        reqMsg.Headers.UserAgent.ParseAdd("tts-persona-lab/1.0 (local dev console)");
        reqMsg.Headers.TryAddWithoutValidation("Ocp-Apim-Subscription-Key", key);
        reqMsg.Headers.TryAddWithoutValidation("X-Microsoft-OutputFormat", "riff-16khz-16bit-mono-pcm");
        reqMsg.Content = new StringContent(ssml, Encoding.UTF8, "application/ssml+xml");
        using var resp = await client.SendAsync(reqMsg, HttpCompletionOption.ResponseContentRead);
        var body = await resp.Content.ReadAsByteArrayAsync();
        return ((int)resp.StatusCode, body);
    }

    /// <summary>XML-escape text for the Azure SSML body.</summary>
    private static string Xml(string s) =>
        s.Replace("&", "&amp;").Replace("<", "&lt;").Replace(">", "&gt;");

    private async Task<(int Status, byte[] Body)> GcpAsync(TtsRequest req, string key)
    {
        var voice = req.Voice ?? "en-US-Neural2-F";
        // languageCode is the 5-char locale prefix of the voice (e.g. "en-US" from "en-US-...")
        var lang = voice.Length >= 5 ? voice[..5] : "en-US";
        var payload = new
        {
            input = new { text = req.Text },
            voice = new { languageCode = lang, name = voice },
            // LINEAR16 @ 16 kHz => mono WAV, board-ready without resampling
            audioConfig = new { audioEncoding = "LINEAR16", sampleRateHertz = 16000 },
        };
        var url = $"{GcpBase}/text:synthesize?key={Uri.EscapeDataString(key)}";
        var (status, body) = await PostJsonAsync(url, payload, null);
        if (status != 200) return (status, body);
        try
        {
            using var doc = JsonDocument.Parse(body);
            if (doc.RootElement.TryGetProperty("audioContent", out var ac))
                return (200, Convert.FromBase64String(ac.GetString() ?? ""));
        }
        catch (Exception)
        {
            // fall through to "no audio" error
        }
        return (500, Encoding.UTF8.GetBytes("{\"error\":\"GCP returned no audio\"}"));
    }

    private async Task<(int Status, byte[] Body)> PostJsonAsync(string url, object payload, string? bearer, Dictionary<string, string>? headers = null)
    {
        using var client = httpFactory.CreateClient();
        client.Timeout = TimeSpan.FromSeconds(40);
        using var reqMsg = new HttpRequestMessage(HttpMethod.Post, url);
        reqMsg.Headers.UserAgent.ParseAdd("tts-persona-lab/1.0 (local dev console)");
        reqMsg.Headers.Accept.ParseAdd("application/json");
        if (!string.IsNullOrEmpty(bearer))
            reqMsg.Headers.Authorization = new AuthenticationHeaderValue("Bearer", bearer);
        if (headers is not null)
            foreach (var (k, v) in headers)
                reqMsg.Headers.TryAddWithoutValidation(k, v);
        reqMsg.Content = new StringContent(JsonSerializer.Serialize(payload, Camel), Encoding.UTF8, "application/json");

        using var resp = await client.SendAsync(reqMsg, HttpCompletionOption.ResponseContentRead);
        var body = await resp.Content.ReadAsByteArrayAsync();
        return ((int)resp.StatusCode, body);
    }

    // ------------------------------------------------------------------ OpenRouter catalog
    public OrCatalogDto GetOpenRouterCatalog()
    {
        lock (OrLock)
        {
            if (_orCache is not null && DateTime.UtcNow - _orCacheAt < TimeSpan.FromHours(1))
                return _orCache;
            try
            {
                using var client = httpFactory.CreateClient();
                client.Timeout = TimeSpan.FromSeconds(20);
                var text = client.GetStringAsync(OpenRouterBase + "/audio/speech/models").GetAwaiter().GetResult();
                using var doc = JsonDocument.Parse(text);
                var list = new List<OrModelDto>();
                foreach (var m in doc.RootElement.GetProperty("data").EnumerateArray())
                {
                    var id = m.GetProperty("id").GetString() ?? "";
                    var name = m.TryGetProperty("name", out var n) ? n.GetString() ?? id : id;
                    List<string>? voices = null, formats = null;
                    double[]? speed = null;
                    if (m.TryGetProperty("output_modalities", out var oms))
                    {
                        foreach (var om in oms.EnumerateArray())
                        {
                            if (om.GetProperty("type").GetString() != "speech") continue;
                            if (om.TryGetProperty("supported_parameters", out var prm))
                            {
                                if (prm.TryGetProperty("voice", out var v) && v.TryGetProperty("values", out var vv))
                                    voices = vv.EnumerateArray().Select(x => x.GetString() ?? "")
                                        .Where(x => x.Length > 0).ToList();
                                if (prm.TryGetProperty("response_format", out var f) && f.TryGetProperty("values", out var fv))
                                    formats = fv.EnumerateArray().Select(x => x.GetString() ?? "")
                                        .Where(x => x.Length > 0).ToList();
                                if (prm.TryGetProperty("speed", out var s))
                                {
                                    var lo = s.TryGetProperty("min", out var mn) && mn.TryGetInt32(out var imn) ? imn : 0;
                                    var hi = s.TryGetProperty("max", out var mx) && mx.TryGetInt32(out var imx) ? imx : 0;
                                    if (hi > lo) speed = [lo, hi];
                                }
                            }
                            break;
                        }
                    }
                    list.Add(new OrModelDto(id, name,
                        voices is { Count: > 0 } ? voices : null,
                        formats is { Count: > 0 } ? formats : null,
                        speed));
                }
                _orCache = new OrCatalogDto(list, null);
                _orCacheAt = DateTime.UtcNow;
                return _orCache;
            }
            catch (Exception ex)
            {
                _orCache = new OrCatalogDto([], $"OpenRouter catalog fetch failed: {ex.Message}");
                _orCacheAt = DateTime.UtcNow;
                return _orCache;
            }
        }
    }

    // ------------------------------------------------------------------ OpenRouter usage
    /// <summary>Live key usage from OpenRouter's /api/v1/key: free-model-requests/day + the $ budget.
    /// Cached ~1 min so it isn't hammered. Null when there's no key or the call fails.</summary>
    public OrUsageDto? GetOpenRouterUsage()
    {
        var key = keys["openrouter"];
        if (key is null) return null;
        lock (OrLock)
        {
            if (_orUsage is not null && DateTime.UtcNow - _orUsageAt < TimeSpan.FromMinutes(1))
                return _orUsage;
            try
            {
                using var client = httpFactory.CreateClient();
                client.Timeout = TimeSpan.FromSeconds(10);
                using var req = new HttpRequestMessage(HttpMethod.Get, OpenRouterBase + "/key");
                req.Headers.Authorization = new AuthenticationHeaderValue("Bearer", key);
                using var resp = client.Send(req, HttpCompletionOption.ResponseContentRead);
                var body = resp.Content.ReadAsStringAsync().GetAwaiter().GetResult();
                using var doc = JsonDocument.Parse(body);
                var d = doc.RootElement.GetProperty("data");
                int fUsed = 0, fLimit = 0, fRemain = 0;
                if (d.TryGetProperty("free_model_daily_requests", out var f))
                {
                    fUsed = f.TryGetProperty("used", out var u) ? u.GetInt32() : 0;
                    fLimit = f.TryGetProperty("limit", out var l) ? l.GetInt32() : 0;
                    fRemain = f.TryGetProperty("remaining", out var r) ? r.GetInt32() : 0;
                }
                double bLim = 0, bSpend = 0, bRemain = 0;
                string? resets = null;
                if (d.TryGetProperty("budgets", out var b) && b.GetArrayLength() > 0 && b[0].ValueKind == JsonValueKind.Object)
                {
                    bLim = GetD(b[0], "limit_usd");
                    bSpend = GetD(b[0], "spend_usd");
                    bRemain = GetD(b[0], "remaining_usd");
                    resets = b[0].TryGetProperty("resets_at", out var rr) ? rr.GetString() : null;
                }
                _orUsage = new OrUsageDto(fUsed, fLimit, fRemain, bLim, bSpend, bRemain, resets);
                _orUsageAt = DateTime.UtcNow;
                return _orUsage;
            }
            catch
            {
                _orUsage = null;
                _orUsageAt = DateTime.UtcNow;
                return null;
            }
        }
    }

    private static double GetD(JsonElement e, string name)
    {
        if (e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.Number) return v.GetDouble();
        return 0;
    }

    // ------------------------------------------------------------------ WAV helpers
    /// <summary>Detect an MP3 by its ID3 tag or a frame-sync byte pair.</summary>
    public static bool IsMp3(byte[] data)
    {
        if (data.Length >= 3 && data[0] == (byte)'I' && data[1] == (byte)'D' && data[2] == (byte)'3') return true;
        if (data.Length >= 2 && data[0] == 0xFF && (data[1] & 0xE0) == 0xE0) return true;
        return false;
    }

    /// <summary>Rewrite the RIFF + data chunk sizes to the real lengths. Providers such as
    /// Groq stream WAVs with sizes set to 0xFFFFFFFF, which browsers refuse to play.</summary>
    public static byte[]? FixWavSizes(byte[] data)
    {
        if (WavInfo(data) is null) return null;
        var off = 12;
        int dataStart = -1;
        while (off + 8 <= data.Length)
        {
            var id = Encoding.ASCII.GetString(data, off, 4);
            var size = BitConverter.ToInt32(data, off + 4);
            if (id == "data") { dataStart = off; break; }
            off += 8 + size + (size & 1);
        }
        if (dataStart < 0) return null;
        var actualData = data.Length - (dataStart + 8);
        var copy = (byte[])data.Clone();
        BitConverter.GetBytes(actualData).CopyTo(copy, dataStart + 4);  // data chunk size
        BitConverter.GetBytes(copy.Length - 8).CopyTo(copy, 4);         // RIFF chunk size
        return copy;
    }

    /// <summary>Parse a RIFF/WAVE header; returns null when it isn't a WAV file.</summary>
    public static (int Channels, int Rate, bool Pcm)? WavInfo(byte[] data)
    {
        if (data.Length < 44 || data[0] != (byte)'R' || data[1] != (byte)'I' ||
            data[8] != (byte)'W' || data[9] != (byte)'A' || data[10] != (byte)'V' || data[11] != (byte)'E')
            return null;
        var off = 12;
        while (off + 8 <= data.Length)
        {
            var id = Encoding.ASCII.GetString(data, off, 4);
            var size = BitConverter.ToUInt32(data, off + 4);
            if (id == "fmt ")
                return (BitConverter.ToUInt16(data, off + 10), BitConverter.ToInt32(data, off + 12),
                    BitConverter.ToUInt16(data, off + 8) == 1);
            off += 8 + (int)size + ((int)size & 1);
        }
        return null;
    }

    /// <summary>Resample a mono 16-bit PCM WAV to dstRate (linear interpolation); null if unsupported.</summary>
    public static byte[]? ResampleWav(byte[] data, int dstRate)
    {
        var info = WavInfo(data);
        if (info is not { Pcm: true, Channels: 1 } i) return null;
        if (i.Rate == dstRate) return data;

        var off = 12;
        int fmtOff = -1, dataStart = -1, dataLen = -1;
        while (off + 8 <= data.Length)
        {
            var id = Encoding.ASCII.GetString(data, off, 4);
            var size = BitConverter.ToInt32(data, off + 4);
            if (id == "fmt ") fmtOff = off;
            if (id == "data")
            {
                // Groq (and other streamers) write 0xFFFFFFFF ("unknown length")
                // in the data chunk header. Trusting it corrupts everything below
                // (as a C# int it is -1), so compute the real size from the buffer.
                dataStart = off + 8;
                dataLen = (size >= 0 && size <= data.Length - dataStart) ? size : data.Length - dataStart;
                break;
            }
            off += 8 + size + (size & 1);
        }
        if (fmtOff < 0 || dataStart < 0) return null;

        var n = dataLen / 2;
        var outN = (int)((long)n * dstRate / i.Rate);
        var outSamples = new byte[outN * 2];
        for (var k = 0; k < outN; k++)
        {
            var pos = (double)k * i.Rate / dstRate;
            var i0 = (int)pos;
            var i1 = Math.Min(i0 + 1, n - 1);
            var frac = pos - i0;
            var s0 = BitConverter.ToInt16(data, dataStart + i0 * 2);
            var s1 = BitConverter.ToInt16(data, dataStart + i1 * 2);
            var v = (int)(s0 + (s1 - s0) * frac);
            v = Math.Clamp(v, short.MinValue, short.MaxValue);
            BitConverter.GetBytes((short)v).CopyTo(outSamples, k * 2);
        }

        var wav = new byte[dataStart + outSamples.Length + data.Length - (dataStart + dataLen)];
        Array.Copy(data, 0, wav, 0, dataStart);
        outSamples.CopyTo(wav, dataStart);
        Array.Copy(data, dataStart + dataLen, wav, dataStart + outSamples.Length,
            data.Length - (dataStart + dataLen));

        BitConverter.GetBytes(outSamples.Length).CopyTo(wav, off + 4);            // data chunk size
        BitConverter.GetBytes(wav.Length - 8).CopyTo(wav, 4);                      // RIFF size
        // WAVEFORMATEX layout inside the "fmt " chunk (0 = chunk id start):
        //   +8 wFormatTag(2)  +10 nChannels(2)  +12 nSamplesPerSec(4)
        //   +16 nAvgBytesPerSec(4)  +20 nBlockAlign(2)  +22 wBitsPerSample(2)
        BitConverter.GetBytes(dstRate).CopyTo(wav, fmtOff + 12);                  // fmt nSamplesPerSec
        BitConverter.GetBytes(dstRate * i.Channels * 2).CopyTo(wav, fmtOff + 16);  // avg bytes/sec
        return wav;
    }
}
