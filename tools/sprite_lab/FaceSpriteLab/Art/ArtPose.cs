namespace FaceSpriteLab.Art;

/// <summary>
///  pose table (mirror of FaceSprite::poseFor() in src/face_sprite.cpp)
///  and the ready-made artistic-direction presets.
/// </summary>
public static class ArtPose
{
    /// <summary>Geometry per mood — mirrors FaceSprite::poseFor().</summary>
    public static Pose PoseFor(this ArtParams a, Mood mood)
    {
        var p = new Pose();
        p.OpenPct = 100;
        p.Squash = 100;
        p.PupilPct = 38;
        int gx = 0, gy = 0;
        switch (mood)
        {
            case Mood.Alert:                    // wide + big pupil + centred (listening)
                p.Squash = 125; p.PupilPct = 50; gx = 0; gy = 0; break;
            case Mood.Think:                    // half-lid squint, small pupil, up-right
                p.OpenPct = 62; p.Squash = 70; p.PupilPct = 30; gx = 2; gy = -2; break;
            case Mood.TalkQuiet:                // opens with the voice (0 amplitude)
                p.OpenPct = 72; p.Squash = 104; p.PupilPct = 40; gx = 0; gy = 1; break;
            case Mood.TalkOpen:                 // opens wide with the voice (100 amplitude)
                p.OpenPct = 100; p.Squash = 104; p.PupilPct = 40; gx = 0; gy = 1; break;
            case Mood.Sad:                      // heavy lids, drooped, pupil down
                p.OpenPct = 55; p.Squash = 70; p.PupilPct = 34; gx = 0; gy = 2; break;
            default: break;                     // CALM: round + pleasant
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
        { Mood.Calm, Mood.Alert, Mood.Think, Mood.TalkQuiet, Mood.TalkOpen, Mood.Sad };

    /// <summary>
    ///  Human label per mood (matches the firmware behaviour table).
    /// </summary>
    public static string Label(this Mood m) => m switch
    {
        Mood.Calm      => "IDLE · calm round",
        Mood.Alert     => "LISTEN · wide",
        Mood.Think     => "THINK · half-lid squint",
        Mood.TalkQuiet => "SPEAK · quiet (amp 0)",
        Mood.TalkOpen  => "SPEAK · open (amp 100)",
        Mood.Sad       => "ERROR · droop",
        _              => m.ToString(),
    };

    // ------------------------------------------------------------------
    //  ready-made artistic directions to A/B in the lab
    // ------------------------------------------------------------------
    public static readonly (string Name, ArtParams Art)[] Presets =
    {
        ("v1.26 Flat (current)", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), Background = new ArtColor(0, 0, 0),
            MouthCol = new ArtColor(44, 236, 250),
        }),
        ("v1.25 Glossy (rejected)", new ArtParams
        {
            FlatFill = false, Pupil = true, Glint = true,
            EyeCentre = new ArtColor(132, 214, 255), EyeRim = new ArtColor(26, 72, 158),
            PupilCol = new ArtColor(8, 20, 62), GlintCol = new ArtColor(236, 250, 255),
            MouthCol = new ArtColor(235, 238, 245),
        }),
        ("v1.24 Disc (no anim look)", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = false, Eyelid = false,
            EyeRim = new ArtColor(40, 232, 250), MouthCol = new ArtColor(235, 238, 245),
        }),
        ("Flat + pupil", new ArtParams
        {
            FlatFill = true, Pupil = true, Glint = false,
            EyeRim = new ArtColor(44, 236, 250), PupilCol = new ArtColor(8, 20, 62),
        }),
        ("Glossy, no glint", new ArtParams
        {
            FlatFill = false, Pupil = true, Glint = false,
            EyeCentre = new ArtColor(132, 214, 255), EyeRim = new ArtColor(26, 72, 158),
            PupilCol = new ArtColor(8, 20, 62),
        }),
        ("Warm minimal", new ArtParams
        {
            FlatFill = true, Pupil = false, Glint = true,
            EyeRim = new ArtColor(255, 190, 120), GlintCol = new ArtColor(255, 255, 255),
            MouthCol = new ArtColor(255, 190, 120),
        }),
    };
}
