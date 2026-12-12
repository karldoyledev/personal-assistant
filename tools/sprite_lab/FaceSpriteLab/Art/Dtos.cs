namespace FaceSpriteLab.Art;

// API body DTOs — JSON binding uses System.Text.Json web (camelCase) defaults.
public record RenderRequest(ArtParams Art, string Mood, int? OpenPct, int? Amp);
public record ContactRequest(ArtParams Art);
public record BlinkRequest(ArtParams Art, string Mood, int? N);
public record ExportRequest(ArtParams Art, string Name);
public record PushRequest(ArtParams Art, string? Mood, bool PinMood);
