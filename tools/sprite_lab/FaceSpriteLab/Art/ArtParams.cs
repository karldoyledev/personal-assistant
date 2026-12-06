using System.Text.Json;

namespace FaceSpriteLab.Art;

/// <summary>Shared JSON options (camelCase, web-friendly).</summary>
public static class JsonOpt
{
    public static readonly JsonSerializerOptions WebJson = new(JsonSerializerDefaults.Web);
}

/// <summary>An 8-bit RGB colour (0..255 per channel).</summary>
public struct ArtColor
{
    public byte R { get; set; }
    public byte G { get; set; }
    public byte B { get; set; }

    public ArtColor(byte r, byte g, byte b) { R = r; G = g; B = b; }

    public static ArtColor FromHex(string hex)
    {
        hex = hex.TrimStart('#');
        if (hex.Length != 6) return new ArtColor(44, 236, 250);
        return new ArtColor(
            Convert.ToByte(hex[..2], 16),
            Convert.ToByte(hex[2..4], 16),
            Convert.ToByte(hex[4..6], 16));
    }

    public string ToHex() => $"#{R:X2}{G:X2}{B:X2}";
}

/// <summary>
///  The moods the EYES face can be in — mirrors <c>FaceMood</c> in src/face.h,
///  with TALK split into quiet (0 amplitude) / open (100 amplitude).
/// </summary>
public enum Mood { Calm, Alert, Think, TalkQuiet, TalkOpen, Sad }

/// <summary>
///  A single rendered pose — the geometry mirror of FaceSprite::poseFor()
///  in src/face_sprite.cpp.
/// </summary>
public struct Pose
{
    public int OpenPct;   // eyelid openness 0..100 (100 = wide)
    public int Squash;    // vertical squash % (100 round, 70 squint, 125 wide)
    public int PupilPct;  // pupil radius as % of irisR (pose-level)
    public int GazeX, GazeY; // pupil centre offset (px), clamped inside the disc
}

/// <summary>
///  The Sprite-Studio art model. Every knob in the web UI maps 1:1 onto these
///  fields, and the renderer honours them exactly; the C++ export emits the
///  same numbers so a chosen direction ports 1:1 into src/face_sprite.cpp.
/// </summary>
public class ArtParams
{
    // --- style toggles (the artistic directions you can A/B) ---
    public bool FlatFill { get; set; } = true;   // true = v1.26 solid disc; false = v1.25 radial gradient
    public bool Pupil    { get; set; } = false;  // defined dark pupil (v1.25)
    public bool Glint    { get; set; } = false;  // white specular glint (v1.25)
    public bool Eyelid   { get; set; } = true;   // blink/squint lid (always on in firmware)
    public bool MouthBar { get; set; } = true;    // the small LVGL mouth bar below the eyes

    // --- geometry ---
    public int IrisR        { get; set; } = 36;   // eye radius px (src/main.cpp EYE_IRIS_R)
    public int EyeSep       { get; set; } = 120;  // distance between the two eye centres (px)
    public int SquashFactor { get; set; } = 100;  // global roundness multiplier (%)
    public int PupilScale   { get; set; } = 100;  // pupil size multiplier (%)
    public int GlintScale   { get; set; } = 100;  // glint size multiplier (%)

    // --- colours (defaults = measured docs/face.png rim / v1.25 constants) ---
    public ArtColor EyeCentre  { get; set; } = new(132, 214, 255); // gradient centre (v1.25) / fill when FlatFill uses EyeRim
    public ArtColor EyeRim     { get; set; } = new(44, 236, 250);  // v1.26 flat fill colour (~docs/face.png)
    public ArtColor PupilCol   { get; set; } = new(8, 20, 62);
    public ArtColor GlintCol   { get; set; } = new(236, 250, 255);
    public ArtColor LidCol     { get; set; } = new(0, 0, 0);   // eyelid over the top
    public ArtColor Background { get; set; } = new(0, 0, 0);   // screen
    public ArtColor MouthCol   { get; set; } = new(44, 236, 250); // src/main.cpp kMouthCol

    /// <summary>Deep clone for preset switching / decision-log snapshots.</summary>
    public ArtParams Clone() => (ArtParams)MemberwiseClone();

    /// <summary>Compact JSON for the decision log / export.</summary>
    public string ToJson() => JsonSerializer.Serialize(this, JsonOpt.WebJson);

    public static ArtParams FromJson(string json) =>
        JsonSerializer.Deserialize<ArtParams>(json, JsonOpt.WebJson) ?? new ArtParams();
}
