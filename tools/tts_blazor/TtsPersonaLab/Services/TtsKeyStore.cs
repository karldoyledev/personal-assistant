using System.Text.Json;

namespace TtsPersonaLab.Services;

/// <summary>
/// Loads API keys server-side (never to the browser), in this order:
///  1. environment variables  GROQ_API_KEY / GEMINI_API_KEY / OPENROUTER_API_KEY
///  2. keys.json next to the app:  {"groq": "...", "gemini": "...", "openrouter": "..."}
///  3. parsed from SECRETS.md found by walking up from the content root
///     (supports <project>/SECRETS.md and tools/tts_blazor/TtsPersonaLab/...)
/// </summary>
public sealed class TtsKeyStore(IWebHostEnvironment env)
{
    private static readonly JsonSerializerOptions SafeJson = new() { PropertyNameCaseInsensitive = true };

    public IReadOnlyDictionary<string, string> Keys { get; } = Load(env);

    public bool Has(string provider) => Keys.ContainsKey(provider);

    public string? this[string provider] => Keys.GetValueOrDefault(provider);

    private static Dictionary<string, string> Load(IWebHostEnvironment env)
    {
        var keys = new Dictionary<string, string>(StringComparer.Ordinal);

        void Add(string name, string? value)
        {
            if (!string.IsNullOrWhiteSpace(value)) keys[name] = value.Trim();
        }

        // 1) env vars
        Add("groq", System.Environment.GetEnvironmentVariable("GROQ_API_KEY"));
        Add("gemini", System.Environment.GetEnvironmentVariable("GEMINI_API_KEY"));
        Add("openrouter", System.Environment.GetEnvironmentVariable("OPENROUTER_API_KEY"));
        Add("azure", System.Environment.GetEnvironmentVariable("AZURE_SPEECH_KEY"));
        Add("azureRegion", System.Environment.GetEnvironmentVariable("AZURE_REGION"));
        Add("gcp", System.Environment.GetEnvironmentVariable("GCP_TTS_KEY"));

        // 2) keys.json next to the app
        var kj = Path.Combine(env.ContentRootPath, "keys.json");
        if (File.Exists(kj))
        {
            try
            {
                var fileKeys = JsonSerializer.Deserialize<Dictionary<string, string>>(File.ReadAllText(kj), SafeJson);
                if (fileKeys is not null)
                    foreach (var kv in fileKeys) Add(kv.Key, kv.Value);
            }
            catch (Exception)
            {
                Console.Error.WriteLine("[keys] keys.json unreadable (ignoring it)");
            }
        }

        // 3) SECRETS.md anywhere up the directory tree from the content root
        var dir = new DirectoryInfo(env.ContentRootPath);
        for (var i = 0; i < 6 && dir is not null; i++, dir = dir.Parent)
        {
            var sp = Path.Combine(dir.FullName, "SECRETS.md");
            if (!File.Exists(sp)) continue;
            var text = File.ReadAllText(sp);
            foreach (var (provider, pattern) in new[]
                     {
                         ("groq", @"gsk_[A-Za-z0-9_-]+"),
                         ("gemini", @"(AQ\.[A-Za-z0-9_.-]+|AIza[A-Za-z0-9_-]+)"),
                         ("openrouter", @"sk-or-v1-[A-Za-z0-9-]+"),
                     })
            {
                if (keys.ContainsKey(provider)) continue;
                var m = System.Text.RegularExpressions.Regex.Match(text, pattern);
                if (m.Success) keys[provider] = m.Value;
            }

            // Azure Speech (label-anchored so the long OpenRouter/Gemini tokens are never mistaken for it)
            if (!keys.ContainsKey("azure"))
            {
                var ak = System.Text.RegularExpressions.Regex.Match(text, @"Azure Speech key:\s*`?([A-Za-z0-9]{40,})");
                if (ak.Success) keys["azure"] = ak.Groups[1].Value;
            }
            if (!keys.ContainsKey("azureRegion"))
            {
                var rgn = System.Text.RegularExpressions.Regex.Match(text, @"Azure region:\s*`?([a-z0-9-]+)");
                if (rgn.Success) keys["azureRegion"] = rgn.Groups[1].Value;
            }
            // Google Cloud TTS (label-anchored: its AIza… prefix also looks like a Gemini key)
            if (!keys.ContainsKey("gcp"))
            {
                var gk = System.Text.RegularExpressions.Regex.Match(text, @"Google Cloud TTS key:\s*`?([A-Za-z0-9_-]{30,})");
                if (gk.Success) keys["gcp"] = gk.Groups[1].Value;
            }
            break;
        }

        return keys;
    }
}
