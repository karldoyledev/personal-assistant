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
///  (v1.27.0 added HAPPY / SURPRISED / SLEEPY.)
/// </summary>
public enum Mood { Calm, Alert, Think, TalkQuiet, TalkOpen, Sad, Happy, Surprised, Sleepy, Angry }

/// <summary>
///  A single rendered pose — the geometry mirror of FaceSprite::poseFor()
///  in src/face_sprite.cpp.
/// </summary>
public struct Pose
{
    public int OpenPct;   // eyelid openness 0..100 (100 = wide)
    public int Squash;    // vertical squash % (100 round, 70 squint, 128 wide)
    public int PupilPct;  // pupil radius as % of irisR (pose-level)
    public int GazeX, GazeY; // pupil centre offset (px), clamped inside the disc
    public int EyeStyle;  // (v1.27.0) 0 = flat glow disc · 1 = HAPPY "^^" arch
    // (v1.29.0) eyebrows — mirrors FaceSprite::Params brow fields.
    public int BrowLift;   // px the brow sits above the eye top
    public int BrowSlant;  // -100..100, + = inner brow lower (angry)
    public int BrowCurve;  // -100..100, + = arch up at the middle
    public int BrowThick;  // px line thickness
    public bool BrowEnable;// false = no eyebrows
    // (v1.33.0) eyelid direction — 0 = cover from the top (default, sleepy),
    // 1 = cover from the bottom (thinking / looking up).
    public int LidDir;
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
    // (v1.38.0) kawaii layout after docs/face_and_mouth.png on the FULL 320x240
    // screen (src/face_preset.cpp kDefaultSettings irisR / eyeSep / eyeCy).
    public int IrisR        { get; set; } = 24;   // eye half-width px (preset irisR)
    public int EyeSep       { get; set; } = 116;  // distance between the two eye centres (px)
    public int EyeY         { get; set; } = 100;  // eye centre y on the screen (preset eyeCy)
    public int MouthThick   { get; set; } = 8;    // smile / frown stroke width (preset mouthThick)
    public int SquashFactor { get; set; } = 100;  // global roundness multiplier (%)
    public int PupilScale   { get; set; } = 100;  // pupil size multiplier (%)
    public int GlintScale   { get; set; } = 100;  // glint size multiplier (%)

    // --- colours (defaults = measured docs/face.png rim / v1.25 constants) ---
    public ArtColor EyeCentre  { get; set; } = new(132, 214, 255); // gradient centre (v1.25) / fill when FlatFill uses EyeRim
    public ArtColor EyeRim     { get; set; } = new(166, 221, 211); // flat fill colour — v1.38 mint (#A6DDD3)
    public ArtColor PupilCol   { get; set; } = new(8, 20, 62);
    public ArtColor GlintCol   { get; set; } = new(236, 250, 255);
    public ArtColor LidCol     { get; set; } = new(0, 0, 0);   // eyelid over the top
    public ArtColor Background { get; set; } = new(27, 37, 89);    // screen — v1.38 deep navy (#1B2559)
    public ArtColor MouthCol   { get; set; } = new(166, 221, 211); // mouth — same mint as the eyes
    public ArtColor BlushCol   { get; set; } = new(255, 138, 160); // src/main.cpp kBlushCol (v1.27.0)

    // --- texture/expression knobs (v1.27.0) ---
    /// <summary>Flat-edge AA width (normalised) — the \"glow\" of the disc rim (src/face_sprite.cpp `soft`).</summary>
    public double Soft      { get; set; } = 0.10;
    /// <summary>Kawaii blush cheeks on/off (v1.27.0). v1.29.0: off by default.</summary>
    public bool   Blush     { get; set; } = false;
    /// <summary>Blush fill opacity 0..255 (src/main.cpp lv_obj_set_style_bg_opa).</summary>
    public int    BlushOpa  { get; set; } = 0;
    /// <summary>Blush disc diameter in px (src/main.cpp dotCircle d).</summary>
    public int    BlushSize { get; set; } = 20;
    /// <summary>Happy \"^^\" arch peak height, % of ky (src/face_sprite.cpp 0.80).</summary>
    public int    ArchPeak  { get; set; } = 70;
    /// <summary>Happy \"^^\" arch thickness, % of ky (src/face_sprite.cpp 0.55).</summary>
    public int    ArchThick { get; set; } = 42;
    /// <summary>Smile/lips size multiplier, % (scales the CALM/HAPPY smile, SURPRISED \"o\", SLEEPY line, SAD frown).</summary>
    public int    SmileScale { get; set; } = 100;

    // (v1.29.0) eyebrows — mirrors FaceSprite::Params brow fields + Design.
    /// <summary>px the brow sits above the eye top.</summary>
    public int    BrowLift   { get; set; } = 8;
    /// <summary>-100..100, + = inner brow lower (angry), - = inner brow up (sad).</summary>
    public int    BrowSlant  { get; set; } = 0;
    /// <summary>-100..100, + = arch up at the middle (cheerful), - = frown curve.</summary>
    public int    BrowCurve  { get; set; } = 12;
    /// <summary>brow line thickness px.</summary>
    public int    BrowThick  { get; set; } = 6;
    /// <summary>false = no eyebrows at all. v1.30.0: off by default.</summary>
    public bool   BrowEnable { get; set; } = false;

    /// <summary>Deep clone for preset switching / decision-log snapshots.</summary>
    public ArtParams Clone() => (ArtParams)MemberwiseClone();

    /// <summary>Compact JSON for the decision log / export.</summary>
    public string ToJson() => JsonSerializer.Serialize(this, JsonOpt.WebJson);

    public static ArtParams FromJson(string json) =>
        JsonSerializer.Deserialize<ArtParams>(json, JsonOpt.WebJson) ?? new ArtParams();
}
