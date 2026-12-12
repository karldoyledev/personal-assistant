namespace FaceSpriteLab.Art;

/// <summary>
///  pose table (mirror of FaceSprite::poseFor() in src/face_sprite.cpp)
///  and the ready-made artistic-direction presets.
/// </summary>
public static class ArtPose
{
    /// <summary>Geometry per mood — mirrors FaceSprite::poseFor() (v1.27.0).</summary>
    public static Pose PoseFor(this ArtParams a, Mood mood)
    {
        var p = new Pose();
        p.OpenPct = 100;
        p.Squash = 100;
        p.PupilPct = 38;
        p.EyeStyle = 0;
        // (v1.29.0) eyebrows — base from the art params, then per-mood override.
        p.BrowLift = a.BrowLift;  p.BrowSlant = a.BrowSlant;  p.BrowCurve = a.BrowCurve;
        p.BrowThick = a.BrowThick; p.BrowEnable = a.BrowEnable;
        int gx = 0, gy = 0;
        switch (mood)
        {
            // (v1.38.0) kawaii proportions: open eyes are TALL ovals (squash ~160)
            case Mood.Calm:                    // tall mint oval, docs/face_and_mouth.png
                p.Squash = 160; p.PupilPct = 38;
                p.BrowLift = 8; p.BrowCurve = 12; break;  // neutral soft arch
            case Mood.Alert:                    // wide + big pupil + centred (listening)
                p.Squash = 168; p.PupilPct = 50; gx = 0; gy = 0;
                p.BrowLift = 6; p.BrowCurve = 18; break;  // attentive raised arches
            case Mood.Think:                    // thinking: look up, tiny bottom sliver removed
                p.OpenPct = 98; p.Squash = 150; p.PupilPct = 30; gx = 2; gy = -3;
                p.BrowLift = 10; p.BrowCurve = 6; p.LidDir = 1; break;  // lowered, concentrating; cover from bottom
            case Mood.TalkQuiet:                // opens with the voice (0 amplitude)
                p.OpenPct = 72; p.Squash = 160; p.PupilPct = 40; gx = 0; gy = 1;
                p.BrowLift = 8; p.BrowCurve = 10; break;
            case Mood.TalkOpen:                 // opens wide with the voice (100 amplitude)
                p.OpenPct = 100; p.Squash = 160; p.PupilPct = 40; gx = 0; gy = 1;
                p.BrowLift = 8; p.BrowCurve = 10; break;
            case Mood.Sad:                      // heavy lids, drooped, pupil down
                p.OpenPct = 60; p.Squash = 130; p.PupilPct = 34; gx = 0; gy = 2;
                p.BrowLift = 12; p.BrowSlant = -25; p.BrowCurve = -8; break;  // inner brow up
            case Mood.Angry:                    // (v1.29.0) angry: brows slant down inward
                p.OpenPct = 100; p.Squash = 140; p.PupilPct = 45; gx = 0; gy = 0;
                p.BrowEnable = true;            // angry is the one mood that needs brows
                p.BrowLift = 4; p.BrowSlant = 20; p.BrowCurve = -6; p.BrowThick = 8; break;  // v1.38 hug the tall eyes
            case Mood.Happy:                    // delighted "^^": closed arch eyes (v1.27.0)
                p.EyeStyle = 1; p.OpenPct = 100; p.Squash = 100; p.PupilPct = 0; gx = 0; gy = 0;
                p.BrowLift = 4; p.BrowCurve = 35; break;  // raised cheerful arches
            case Mood.Surprised:                // "whoa!": extra wide/tall, centred (v1.27.0)
                p.OpenPct = 100; p.Squash = 145; p.PupilPct = 55; gx = 0; gy = 0;
                p.BrowLift = 2; p.BrowCurve = 28; break;  // brows pulled high
            case Mood.Sleepy:                   // napping: heavy drooping lids (v1.27.0)
                p.OpenPct = 22; p.Squash = 150; p.PupilPct = 36; gx = 0; gy = 1;
                p.BrowLift = 14; p.BrowCurve = 0; break;  // heavy, flat, tired
            default: break;
        }
        if (!a.Eyelid) p.OpenPct = 100;        // chosen direction without a lid
        // gaze -> pupil offset (px), clamped inside the disc (firmware mirror)
        int step = a.IrisR / 5;
        int maxOff = (int)(a.IrisR * 0.55);
        p.GazeX = Math.Clamp(gx * step, -maxOff, maxOff);
        p.GazeY = Math.Clamp(gy * step, -maxOff, maxOff);
        return p;
    }

    /// <summary>
    ///  All mood frames in firmware-display order (for the contact sheet).
    /// </summary>
    public static readonly Mood[] Moods =
        { Mood.Calm, Mood.Happy, Mood.Alert, Mood.Surprised, Mood.Think,
          Mood.TalkOpen, Mood.Sleepy, Mood.Sad, Mood.Angry };

    /// <summary>
    ///  Human label per mood (matches the firmware behaviour table).
    /// </summary>
    public static string Label(this Mood m) => m switch
    {
        Mood.Calm      => "IDLE · calm round",
        Mood.Happy     => "IDLE · HAPPY ^^ (just replied)",
        Mood.Alert     => "LISTEN · wide",
        Mood.Surprised => "LISTEN start · SURPRISED",
        Mood.Think     => "THINK · half-lid squint",
        Mood.TalkQuiet => "SPEAK · quiet (amp 0)",
        Mood.TalkOpen  => "SPEAK · open (amp 100)",
        Mood.Sleepy    => "IDLE · SLEEPY (60 s quiet)",
        Mood.Sad       => "ERROR · droop",
        _              => m.ToString(),
    };

    // ------------------------------------------------------------------
    //  ready-made artistic directions / EXPRESSION EXAMPLES to A/B in the lab
    //  "v1.27 Kawaii (current)" = exactly what the firmware does today;
    //  the others are starting points to tune (blush, glow, smiles, ...).
    // ------------------------------------------------------------------
    public static readonly (string Name, ArtParams Art)[] Presets =
    {
        // (v1.38.0) the shipped default = the ArtParams defaults.
        ("v1.38 Kawaii (face_and_mouth)", new ArtParams()),
        ("v1.27 Kawaii (old cyan)", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
            IrisR = 36, EyeSep = 120, EyeY = 120, MouthThick = 3, ArchPeak = 80, ArchThick = 55,
            Soft = 0.24, Blush = false, BlushCol = new ArtColor(255, 138, 160),
            BlushOpa = 0, BlushSize = 20, SmileScale = 100,
            BrowLift = 8, BrowSlant = 0, BrowCurve = 12, BrowThick = 6, BrowEnable = false,
        }),
        ("Kawaii · soft glow", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(52, 238, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
            Soft = 0.42, Blush = true, BlushCol = new ArtColor(255, 138, 160),
            BlushOpa = 130, BlushSize = 22, SmileScale = 105,
        }),
        ("Kawaii · cheeky blush", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
            Soft = 0.26, Blush = true, BlushCol = new ArtColor(255, 128, 150),
            BlushOpa = 175, BlushSize = 26, SmileScale = 122,
        }),
        ("Robot minimal (no blush)", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
            Soft = 0.18, Blush = false, SmileScale = 62,
        }),
        ("v1.26 Flat (superseded)", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
            Soft = 0.16, Blush = false, SmileScale = 100,
        }),
        ("v1.25 Glossy (rejected)", new ArtParams
        {
            FlatFill = false, Pupil = true, Glint = true,
            EyeCentre = new ArtColor(132, 214, 255), EyeRim = new ArtColor(26, 72, 158),
            PupilCol = new ArtColor(8, 20, 62), GlintCol = new ArtColor(236, 250, 255),
            MouthCol = new ArtColor(235, 238, 245),
            Soft = 0.24, Blush = false,
        }),
        ("v1.24 Disc (no anim look)", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false, Eyelid = false,
            EyeRim = new ArtColor(40, 232, 250), MouthCol = new ArtColor(235, 238, 245),
            Soft = 0.16, Blush = false, SmileScale = 62,
        }),
        ("Flat + pupil", new ArtParams
        {
            FlatFill = true, Pupil = true, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), PupilCol = new ArtColor(8, 20, 62),
            Soft = 0.24, Blush = false,
        }),
        ("Glossy, no glint", new ArtParams
        {
            FlatFill = false, Pupil = true, Glint = false,
            EyeCentre = new ArtColor(132, 214, 255), EyeRim = new ArtColor(26, 72, 158),
            PupilCol = new ArtColor(8, 20, 62),
            Soft = 0.24, Blush = false,
        }),
        ("Warm minimal", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = true,
            EyeRim = new ArtColor(255, 190, 120), GlintCol = new ArtColor(255, 255, 255),
            MouthCol = new ArtColor(255, 190, 120),
            Soft = 0.24, Blush = true, BlushCol = new ArtColor(255, 190, 150), BlushOpa = 110,
        }),
        // ------------------------------------------------------------------
        //  NEW KAWAII directions — cuter than v1.27. Flat-disc look KEPT
        //  (no pupil/gradient/glint regressions), just turned up the cute.
        // ------------------------------------------------------------------
        ("Kawaii · ultra cute", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(52, 238, 255), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(52, 238, 255),
            Soft = 0.30, Blush = true, BlushCol = new ArtColor(255, 140, 180),
            BlushOpa = 140, BlushSize = 24, SmileScale = 130,
            ArchPeak = 85, ArchThick = 65,
            IrisR = 40, EyeSep = 122,
        }),
        ("Kawaii · pastel dream", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(170, 238, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(170, 238, 250),
            Soft = 0.35, Blush = true, BlushCol = new ArtColor(255, 175, 200),
            BlushOpa = 100, BlushSize = 22, SmileScale = 110,
            ArchPeak = 75, ArchThick = 50,
            IrisR = 38, EyeSep = 118,
        }),
        ("Kawaii · cheeky blush", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
            Soft = 0.26, Blush = true, BlushCol = new ArtColor(255, 110, 150),
            BlushOpa = 180, BlushSize = 28, SmileScale = 145,
            ArchPeak = 90, ArchThick = 70,
            IrisR = 40, EyeSep = 124,
        }),
        ("Kawaii · sparkle eyes", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = true,
            EyeRim = new ArtColor(44, 236, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
            Soft = 0.22, Blush = true, BlushCol = new ArtColor(255, 140, 170),
            BlushOpa = 120, BlushSize = 20, SmileScale = 115,
            ArchPeak = 80, ArchThick = 55,
            IrisR = 36, EyeSep = 120,
            GlintCol = new ArtColor(255, 255, 255), GlintScale = 60,
        }),
    };
}
