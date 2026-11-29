namespace TtsPersonaLab;

/// <summary>Synthesize request, camelCase JSON (mirrors the Python server's /api/tts body).</summary>
public record TtsRequest(
    string Provider,
    string Text,
    string? Model,
    string? Voice,
    string? Format,
    int? SampleRate,
    double? Speed,
    bool Resample,
    int ResampleRate = 16000);

/// <summary>Result of a single TTS render.</summary>
public record TtsResult(
    byte[] Audio,
    string ContentType,
    string Provider,
    string Model,
    string Voice,
    string Format,
    int? NativeRate,
    int? OutRate,
    long LatencyMs,
    string? Error)
{
    public bool Ok => Error is null && Audio is { Length: > 0 };
}

public record GroqModelDto(string Id, string Language, string Note);
public record GroqCatalogDto(List<GroqModelDto> Models, List<string> Voices, List<string> Directions)
{
    public static GroqCatalogDto Default { get; } = new(
        [
            new("canopylabs/orpheus-v1-english", "English", "expressive, vocal directions"),
            new("canopylabs/orpheus-arabic-saudi", "Arabic (Saudi)", "authentic Saudi dialect"),
        ],
        ["autumn", "diana", "hannah", "austin", "daniel", "troy"],
        ["cheerful", "whispers", "laughs", "sighs", "angry", "sad", "yells", "excited", "slow", "fast"]);
}

public record GeminiCatalogDto(List<string> Models, List<string> Voices, string FixedRate)
{
    public static GeminiCatalogDto Default { get; } = new(
        ["gemini-3.8-flash-tts", "gemini-3.8-flash-lite-tts", "gemini-3.1-flash-tts-preview",
         "gemini-2.5-flash-preview-tts", "gemini-2.5-pro-preview-tts"],
        ["Kore", "Puck", "Charon", "Fenrir", "Aoede", "Leda", "Orus", "Zephyr"],  // live-verified 2026-11-28
        "24000");
}

/// <summary>One OpenRouter speech model + the parameters it advertises.</summary>
public record OrModelDto(string Id, string Name, List<string>? Voices, List<string>? Formats, double[]? Speed);

public record OrCatalogDto(List<OrModelDto> Models, string? Error);

/// <summary>A provider directory entry — the "what are my options & limits" answer.</summary>
public record ProviderModelDto(string Id, string Note);

/// <summary>OpenRouter key usage: free-model-requests/day + the $ monthly budget (live from /api/v1/key).</summary>
public record OrUsageDto(
    int FreeRequestsUsed,
    int FreeRequestsLimit,
    int FreeRequestsRemaining,
    double BudgetUsd,
    double SpendUsd,
    double RemainingUsd,
    string? ResetsAt);

public record ProviderInfoDto(
    string Id,
    string Name,
    string Summary,
    List<string> Limits,          // free-tier limit chips, e.g. ["10 RPM","100 RPD"]
    string FreeTier,
    string Output,                // audio format + rate note
    bool NeedsKey,
    bool HasKey,
    bool BoardReady,              // native 16 kHz => zero firmware change
    bool NeedsResample,           // board must 24k→16k downsample
    List<ProviderModelDto> Models,
    List<string>? Voices,
    List<string>? Directions,     // expressive vocal markers (groq only)
    string BestFor,
    Dictionary<string, Dictionary<string, int>>? Scores = null,  // step -> criterion -> 0-10 (Data/providers.json)
    OrUsageDto? OrUsage = null);            // live OpenRouter key usage (openrouter only)

/// <summary>One provider's score/rank for a single step (STT / LLM / TTS).</summary>
public record RankedProviderDto(
    string Id,
    string Name,
    Dictionary<string, int>? Scores,  // per-criterion 0-10 for that step
    int Score,                         // weighted 0-100
    int Rank);                         // priority 1..n within the step

/// <summary>Ranking directory: shared weights + full provider info + per-step rankings (STT/LLM/TTS).</summary>
public record ProviderDirectoryDto(
    Dictionary<string, int> Weights,
    List<ProviderInfoDto> Providers,
    Dictionary<string, List<RankedProviderDto>>? Ranking = null);

// ------------------------------------------------------------------ STT
/// <summary>Speech-to-text request (audio sent as base64 in JSON, so no multipart parsing is needed).</summary>
public record SttRequest(
    string Provider,
    string Language,
    string AudioB64,
    string? Model,
    int SampleRate = 16000);

/// <summary>Result of a transcription.</summary>
public record SttResult(
    string Text,
    string Provider,
    string Model,
    long LatencyMs,
    string? Error,
    string? Message = null)   // non-null when the provider succeeded but heard nothing (e.g. "no speech detected")
{
    public bool Ok => Error is null && !string.IsNullOrWhiteSpace(Text);
}

public record StatusDto(
    Dictionary<string, bool> Keys,
    GroqCatalogDto Groq,
    GeminiCatalogDto Gemini,
    OrCatalogDto OpenRouter,
    Dictionary<string, string> Adjust);

// ------------------------------------------------------------------ LLM (chat)
/// <summary>Chat completion request, camelCase JSON.</summary>
public record ChatRequest(
    string Provider,
    string Message,
    string? Model,
    string? System,
    double? Temperature,
    int? MaxTokens);

/// <summary>Result of a chat completion.</summary>
public record ChatResult(
    string Reply,
    string Provider,
    string Model,
    long LatencyMs,
    int? Tokens,
    string? Error,
    string? Reasoning = null)   // non-null when a reasoning model spent its budget and produced no visible content
{
    public bool Ok => Error is null && !string.IsNullOrWhiteSpace(Reply);
}

/// <summary>One chat-model option: static for Groq/Gemini, live-filtered for OpenRouter.</summary>
public record LlmModelDto(
    string Id,
    string Name,
    string? Context,       // "128k", null if unknown
    string? Price,         // "free" | "$0.15/$0.60 per 1M", null if unknown
    bool Free,
    bool IsDefault = false);

/// <summary>Per-provider chat model catalogs + defaults (+ any OpenRouter fetch error).</summary>
public record LlmCatalogDto(
    Dictionary<string, List<LlmModelDto>> Models,
    Dictionary<string, string> Defaults,
    string? Error);

// ------------------------------------------------------------------ AI pipeline rotation / failover config (Data/ai-chain.json)
public record AiBackupDto(string Provider, string Model, string? Note = null);

public record AiStepConfigDto(
    string Strategy,
    List<string>? Chain = null,        // stt/tts failover order, e.g. ["groq","azure","gcp"]
    List<string>? FreeModels = null,   // llm rotation list (OpenRouter :free snapshot; live list overrides)
    AiBackupDto? PaidBackup = null,    // llm paid safety net
    string? Note = null);

public record AiChainConfigDto(AiStepConfigDto? Llm = null, AiStepConfigDto? Stt = null, AiStepConfigDto? Tts = null);
