namespace FaceSpriteLab.Art;

/// <summary>
///  RGBA renderer — a faithful, generalized port of drawEye() in
///  src/face_sprite.cpp (v1.25 glossy path + v1.26 flat path) onto a
///  240×176 RGBA canvas (the firmware's FACE_CANVAS). The math mirrors the
///  C++ exactly (same bounding box, AA band, eyelid, squash) so a look
///  chosen here ports 1:1 to the board.
/// </summary>
public static class FaceRenderer
{
    // (v1.38.0) the firmware canvas is the FULL screen now (canvas px == screen px).
    public const int W = 320;   // FACE_CANVAS_W
    public const int H = 240;   // FACE_CANVAS_H
    public const int FaceCx = 160, FaceCy = 120;   // src/main.cpp FACE_CX / FACE_CY

    static int Clamp(int v, int lo, int hi) => v < lo ? lo : (v > hi ? hi : v);

    static void Blend(ref float r, ref float g, ref float b, ArtColor c, float cov)
    {
        if (cov > 0)
        {
            if (cov > 1) cov = 1;
            r = r * (1 - cov) + c.R * cov;
            g = g * (1 - cov) + c.G * cov;
            b = b * (1 - cov) + c.B * cov;
        }
    }

    /// <summary>
    ///  Mirrors rgb565()'s 5/6/5 rounding for the EXPORT constants only; the
    ///  preview displays straight RGBA (visually identical at 16-bit depth).
    /// </summary>
    public static (int R, int G, int B) ToRgb565(ArtColor c) =>
        ((c.R >> 3) << 3, (c.G >> 2) << 2, (c.B >> 3) << 3);

    static void DrawEye(byte[] px, ArtParams a, int cx, int cy, int eyeIndex, Pose pose)
    {
        int irisR = a.IrisR;
        int squash = (int)(pose.Squash * a.SquashFactor / 100.0);
        int ky = (irisR * squash) / 100;
        if (ky < 3) ky = 3;

        int x0 = Clamp(cx - irisR - 1, 0, W - 1);
        int x1 = Clamp(cx + irisR + 1, 0, W - 1);
        int y0 = Clamp(cy - ky  - 1, 0, H - 1);
        int y1 = Clamp(cy + ky  + 1, 0, H - 1);

        float invX = 1f / irisR;
        float invY = 1f / ky;
        float soft = (float)a.Soft;               // flat-edge AA width (v1.27.0: 0.24)

        float pupilR = irisR * pose.PupilPct / 100f * a.PupilScale / 100f;
        float glintR = irisR * 0.11f * a.GlintScale / 100f;
        int glx = cx - (int)(irisR * 0.34f);
        int gly = cy - (int)(ky    * 0.40f);

        var (rimR, rimG, rimB) = (a.EyeRim.R, a.EyeRim.G, a.EyeRim.B);
        var (cenR, cenG, cenB) = (a.EyeCentre.R, a.EyeCentre.G, a.EyeCentre.B);
        var (pR, pG, pB) = (a.PupilCol.R, a.PupilCol.G, a.PupilCol.B);

        float coveredFrom = (100 - pose.OpenPct) / 100f;
        bool happyArch = pose.EyeStyle == 1;      // v1.27.0 HAPPY "^^"
        bool lidFromBottom = pose.LidDir == 1;    // v1.33.0: cover from bottom (thinking)
        // (v1.38.0 fix) a bottom lid rises from the bottom edge (mirror of drawEye).
        float lidY = lidFromBottom ? cy + ky - 2f * ky * coveredFrom
                                   : cy - ky + 2f * ky * coveredFrom;

        for (int py = y0; py <= y1; py++)
        {
            float ny = (py - cy) * invY;
            int row = py * W * 4;
            for (int px0 = x0; px0 <= x1; px0++)
            {
                float nx = (px0 - cx) * invX;
                float e = nx * nx + ny * ny;

                float covIris = 1f - (e - 1f) / soft;   // AA at the disc edge
                if (covIris <= 0.001f) continue;
                if (covIris > 1f) covIris = 1f;

                if (happyArch)
                {
                    // (v1.27.0) HAPPY "^^": a thick upward-curving arch at the
                    // top of the socket (mirror of face_sprite.cpp drawEye).
                    float fx = (px0 - cx) * invX;       // -1..1 across the eye
                    if (fx < -1f || fx > 1f) continue;
                    float f = fx * fx;
                    float top = cy - (a.ArchPeak / 100f) * ky * (1f - f);
                    float bot = top + (a.ArchThick / 100f) * ky;
                    if (py < top || py > bot) continue;
                    int ia = row + px0 * 4;
                    px[ia] = rimR; px[ia + 1] = rimG; px[ia + 2] = rimB; px[ia + 3] = 255;
                    continue;
                }

                if (lidFromBottom ? py > lidY : py < lidY) continue;  // covered by the eyelid

                float r, g2, b;
                if (a.FlatFill)
                {
                    // v1.26 flat glow disc — one colour, only the rim fades.
                    r = rimR; g2 = rimG; b = rimB;
                }
                else
                {
                    // v1.25 radial gradient: deep rim -> bright centre.
                    float t = e < 1f ? e : 1f;
                    float f = 1f - t;
                    r = rimR + (cenR - rimR) * f;
                    g2 = rimG + (cenG - rimG) * f;
                    b = rimB + (cenB - rimB) * f;
                }

                if (a.Pupil)
                {
                    float pdx = px0 - (cx + pose.GazeX);
                    float pdy = py - (cy + pose.GazeY);
                    float puCov = (pupilR - MathF.Sqrt(pdx * pdx + pdy * pdy)) / 1.5f;
                    if (puCov > 0) Blend(ref r, ref g2, ref b, a.PupilCol, puCov);
                }

                if (a.Glint)
                {
                    float gdx = px0 - glx, gdy = py - gly;
                    float glCov = (glintR - MathF.Sqrt(gdx * gdx + gdy * gdy)) / 1.2f;
                    if (glCov > 0) Blend(ref r, ref g2, ref b, a.GlintCol, glCov);
                }

                // (v1.38.0) the soft rim fades INTO the background (navy), not black.
                var bgc = a.Background;
                int i = row + px0 * 4;
                px[i]     = (byte)Math.Clamp((int)(bgc.R + (r  - bgc.R) * covIris), 0, 255);
                px[i + 1] = (byte)Math.Clamp((int)(bgc.G + (g2 - bgc.G) * covIris), 0, 255);
                px[i + 2] = (byte)Math.Clamp((int)(bgc.B + (b  - bgc.B) * covIris), 0, 255);
                px[i + 3] = 255;
            }
        }

        // (v1.29.0) eyebrows — a curved line painted above each eye. eyeIndex
        // mirrors the slant so both eyes' inner brows move together (angry =
        // inner brow lower).
        if (pose.BrowEnable && pose.BrowThick > 0)
        {
            int baseY = (int)(cy - ky - pose.BrowLift);
            float half = pose.BrowThick / 2.0f;
            int sgn = (eyeIndex == 0) ? 1 : -1; // left: inner at +x, right: inner at -x
            int bx0 = Clamp(cx - irisR - 1, 0, W - 1);
            int bx1 = Clamp(cx + irisR + 1, 0, W - 1);
            for (int px0 = bx0; px0 <= bx1; px0++)
            {
                float t = (px0 - cx) / (float)irisR; // -1..1 outer->inner (left)
                float slantOff = pose.BrowSlant * sgn * t * ky / 100.0f;
                float curveOff = -pose.BrowCurve * (1f - t * t) * ky / 100.0f;
                float by = baseY + slantOff + curveOff;
                int by0 = (int)(by - half) - 1, by1 = (int)(by + half) + 1;
                if (by0 < 0) by0 = 0;
                if (by1 >= H) by1 = H - 1;
                for (int py = by0; py <= by1; py++)
                {
                    int j = py * W * 4 + px0 * 4;
                    px[j] = rimR; px[j + 1] = rimG; px[j + 2] = rimB; px[j + 3] = 255;
                }
            }
        }
    }

    /// <summary>The two eye centres for the current irisR / eyeSep
    /// (src/main.cpp faceEyesUpdate: FACE_CX -/+ eyeSep/2).</summary>
    static (int L, int R) EyeCentres(ArtParams a)
    {
        int sep = Math.Clamp(a.EyeSep, 40, W - 2 * a.IrisR - 8);
        return (FaceCx - sep / 2, FaceCx + sep / 2);
    }

    /// <summary>
    ///  (v1.38.0) Mirror of src/face.cpp faceMouthArc(): chord + depth +
    ///  top edge -> the circle an lv_arc draws (stroke centre radius, centre,
    ///  start/end angles clockwise from 3 o'clock). Same integer rounding.
    /// </summary>
    public static (int Ccx, int Ccy, int Radius, int A0, int A1) MouthArc(
        int cx, int topY, int chord, int depth, int thick, bool frown)
    {
        if (chord < 4) chord = 4;
        if (depth < 2) depth = 2;
        if (depth > chord / 2) depth = chord / 2;
        double half = chord / 2.0;
        double R = (half * half + (double)depth * depth) / (2.0 * depth);
        double sn = Math.Min(1.0, half / R);
        int theta = (int)Math.Round(Math.Asin(sn) * 180.0 / Math.PI, MidpointRounding.AwayFromZero);
        int radius = (int)Math.Round(R, MidpointRounding.AwayFromZero);
        int ccy = frown ? topY + radius : topY + depth - radius;
        return frown ? (cx, ccy, radius, 270 - theta, 270 + theta)
                     : (cx, ccy, radius, 90 - theta, 90 + theta);
    }

    // Per-mood mouth table — mirrors src/face_preset.cpp kDefaultSettings
    // (v1.38.0). Stroke moods: (chord, depth, top-offset-from-FACE_CY);
    // pill moods: (w, h, y-offset) drawn as a full-radius pill.
    // (v1.39.0) compact centred face: smaller mouths just under the eyes.
    static readonly (int W, int H, int Y) CalmM = (60, 14, 32), HappyM = (66, 22, 30), SadM = (50, 12, 38);
    static readonly (int W, int H, int Y) SurpM = (20, 20, 36), AlertM = (28, 9, 40), ThinkM = (26, 8, 42),
                                          SleepyM = (22, 6, 42);
    const int TalkW = 34, TalkHBase = 9, TalkY = 36, TalkHAmp = 26;

    static void Plot(byte[] px, int x, int y, ArtColor c, float cov)
    {
        if (x < 0 || x >= W || y < 0 || y >= H || cov <= 0) return;
        if (cov > 1) cov = 1;
        int i = (y * W + x) * 4;
        px[i]     = (byte)(px[i]     + (c.R - px[i])     * cov);
        px[i + 1] = (byte)(px[i + 1] + (c.G - px[i + 1]) * cov);
        px[i + 2] = (byte)(px[i + 2] + (c.B - px[i + 2]) * cov);
        px[i + 3] = 255;
    }

    /// <summary>Draws the per-mood mouth — mirrors main.cpp faceMoodCommon (v1.38.0):
    /// CALM / HAPPY = one thick round-capped "U" stroke · SAD / ANGRY = the same
    /// stroke flipped · SURPRISED round "o" · ALERT / THINK / TALK / SLEEPY = pills.</summary>
    static void DrawMouth(byte[] px, ArtParams a, Mood mood, int mouthOpen)
    {
        var col = a.MouthCol;
        float scale = a.SmileScale / 100f;

        void Pill(int mw, int mh, int top)   // rounded rect, radius = min(w,h)/2 (LV_RADIUS_CIRCLE)
        {
            float r = Math.Min(mw, mh) / 2f;
            float x0 = FaceCx - mw / 2, y0 = top;
            float x1 = x0 + mw, y1 = y0 + mh;
            for (int y = (int)y0 - 1; y <= (int)y1 + 1; y++)
                for (int x = (int)x0 - 1; x <= (int)x1 + 1; x++)
                {
                    float qx = Math.Clamp(x + 0.5f, x0 + r, x1 - r);
                    float qy = Math.Clamp(y + 0.5f, y0 + r, y1 - r);
                    float d = MathF.Sqrt((x + 0.5f - qx) * (x + 0.5f - qx) + (y + 0.5f - qy) * (y + 0.5f - qy));
                    Plot(px, x, y, col, r - d + 0.5f);
                }
        }

        void Stroke(int chord, int depth, int top, bool frown)  // round-capped arc stroke
        {
            chord = (int)(chord * scale);
            var (ccx, ccy, rad, a0, a1) = MouthArc(FaceCx, top, chord, depth, a.MouthThick, frown);
            float half = Math.Max(1, a.MouthThick) / 2f;
            double r0 = a0 * Math.PI / 180, r1 = a1 * Math.PI / 180;
            var e0 = (ccx + rad * Math.Cos(r0), ccy + rad * Math.Sin(r0));
            var e1 = (ccx + rad * Math.Cos(r1), ccy + rad * Math.Sin(r1));
            int bx0 = (int)(Math.Min(e0.Item1, e1.Item1) - half - 2), bx1 = (int)(Math.Max(e0.Item1, e1.Item1) + half + 2);
            int by0 = frown ? (int)(ccy - rad - half - 2) : (int)(Math.Min(e0.Item2, e1.Item2) - half - 2);
            int by1 = frown ? (int)(Math.Max(e0.Item2, e1.Item2) + half + 2) : (int)(ccy + rad + half + 2);
            for (int y = by0; y <= by1; y++)
                for (int x = bx0; x <= bx1; x++)
                {
                    double dx = x + 0.5 - ccx, dy = y + 0.5 - ccy;
                    double ang = Math.Atan2(dy, dx) * 180 / Math.PI; if (ang < 0) ang += 360;
                    double dist;
                    if (ang >= a0 && ang <= a1) dist = Math.Abs(Math.Sqrt(dx * dx + dy * dy) - rad);
                    else
                    {
                        double d0 = Math.Sqrt((x + 0.5 - e0.Item1) * (x + 0.5 - e0.Item1) + (y + 0.5 - e0.Item2) * (y + 0.5 - e0.Item2));
                        double d1 = Math.Sqrt((x + 0.5 - e1.Item1) * (x + 0.5 - e1.Item1) + (y + 0.5 - e1.Item2) * (y + 0.5 - e1.Item2));
                        dist = Math.Min(d0, d1);           // round caps
                    }
                    Plot(px, x, y, col, (float)(half - dist + 0.5));
                }
        }

        switch (mood)
        {
            case Mood.Calm:      Stroke(CalmM.W, CalmM.H, FaceCy + CalmM.Y, false); break;
            case Mood.Happy:     Stroke(HappyM.W, HappyM.H, FaceCy + HappyM.Y, false); break;
            case Mood.Alert:     Pill(AlertM.W, AlertM.H, FaceCy + AlertM.Y); break;
            case Mood.Surprised: Pill((int)(SurpM.W * scale), (int)(SurpM.H * scale), FaceCy + SurpM.Y); break;
            case Mood.Think:     Pill(ThinkM.W, ThinkM.H, FaceCy + ThinkM.Y); break;
            case Mood.TalkQuiet:
            case Mood.TalkOpen:  Pill(TalkW, TalkHBase + mouthOpen * TalkHAmp / 100, FaceCy + TalkY); break;
            case Mood.Sleepy:    Pill(SleepyM.W, SleepyM.H, FaceCy + SleepyM.Y); break;
            case Mood.Angry:     Stroke(SadM.W * 3 / 4, SadM.H, FaceCy + SadM.Y, true); break;
            default:             Stroke(SadM.W, SadM.H, FaceCy + SadM.Y, true); break;   // SAD
        }
    }

    /// <summary>
    ///  (v1.27.0) Kawaii blush cheeks — two soft pink discs below-outer of the
    ///  eyes, drawn for the contented moods (CALM/HAPPY/SURPRISED/ALERT) exactly
    ///  like main.cpp. Position mirrors the firmware: x = eyeCentre ± 0.61·irisR,
    ///  y = cy + 1.17·irisR (the main.cpp FACE_CY+42 = 162 screen -> 130 canvas);
    ///  opacity = a.BlushOpa/255.
    /// </summary>
    static void DrawBlush(byte[] px, ArtParams a, Mood mood)
    {
        bool show = a.Blush && (mood is Mood.Calm or Mood.Happy or Mood.Surprised or Mood.Alert);
        if (!show) return;
        var (cxL, cxR) = EyeCentres(a);
        int cy = a.EyeY;
        int off = (int)(a.IrisR * 0.61f);
        int by  = cy + (int)(a.IrisR * 1.17f);
        int rad = Math.Max(2, a.BlushSize / 2);
        float opa = Math.Clamp(a.BlushOpa, 0, 255) / 255f;
        foreach (int bcx in new[] { cxL - off, cxR + off })
        {
            for (int y = by - rad; y <= by + rad; y++)
                for (int x = bcx - rad; x <= bcx + rad; x++)
                {
                    if (x < 0 || x >= W || y < 0 || y >= H) continue;
                    float dx = x - bcx, dy = y - by;
                    if (dx * dx + dy * dy > rad * rad) continue;
                    int i = (y * W + x) * 4;
                    px[i]     = (byte)(px[i]     * (1 - opa) + a.BlushCol.R * opa);
                    px[i + 1] = (byte)(px[i + 1] * (1 - opa) + a.BlushCol.G * opa);
                    px[i + 2] = (byte)(px[i + 2] * (1 - opa) + a.BlushCol.B * opa);
                }
        }
    }

    static byte[] NewCanvas(ArtColor bg)
    {
        var px = new byte[W * H * 4];
        for (int i = 0; i < W * H; i++)
        {
            px[i * 4] = bg.R; px[i * 4 + 1] = bg.G;
            px[i * 4 + 2] = bg.B; px[i * 4 + 3] = 255;
        }
        return px;
    }

    /// <summary>
    ///  Renders one mood frame (eyes + blush + mouth) at the given openness.
    ///  Returns the full RGBA buffer (W×H).
    /// </summary>
    public static byte[] RenderFrame(ArtParams a, Mood mood, int openPct, int? mouthOpen = null)
    {
        var pose = a.PoseFor(mood);
        if (!a.Eyelid) openPct = 100;               // art without a lid never closes
        pose.OpenPct = Math.Clamp(openPct, 0, 100);
        var px = NewCanvas(a.Background);
        var (cxL, cxR) = EyeCentres(a);
        DrawEye(px, a, cxL, a.EyeY, 0, pose); // left eye
        DrawEye(px, a, cxR, a.EyeY, 1, pose); // right eye
        DrawBlush(px, a, mood);
        if (a.MouthBar) DrawMouth(px, a, mood, mouthOpen ?? pose.OpenPct);
        return px;
    }

    /// <summary>
    ///  All nine moods as one 3×3 contact-sheet RGBA (960×720).
    /// </summary>
    public static byte[] RenderContact(ArtParams a, out int cw, out int ch)
    {
        cw = W * 3; ch = H * 3;
        var sheet = new byte[cw * ch * 4];
        for (int i = 0; i < ArtPose.Moods.Length; i++)
        {
            // each mood at its OWN lid (sleepy / sad / talk) — was forced to 100
            var frame = RenderFrame(a, ArtPose.Moods[i], a.PoseFor(ArtPose.Moods[i]).OpenPct);
            int col = i % 3, row = i / 3;
            for (int y = 0; y < H; y++)
                Buffer.BlockCopy(frame, y * W * 4,
                    sheet, ((row * H + y) * cw + col * W) * 4, W * 4);
        }
        return sheet;
    }

    /// <summary>
    ///  One blink loop (period = <paramref name="periodMs"/> ms) as discrete
    ///  frames + their open %. The lid closes and re-opens smoothly around
    ///  mid-cycle (smoothstep), which is the firmware's ~180 ms blink.
    /// </summary>
    public static (byte[][] Frames, int[] OpenPcts) RenderBlink(ArtParams a, Mood mood,
        int nFrames = 24, int periodMs = 1000)
    {
        const int blinkHalf = 90;                   // half-width of the blink ms
        var frames = new byte[nFrames][];
        var opens = new int[nFrames];
        int baseOpen = a.PoseFor(mood).OpenPct;
        int centre = periodMs / 2;
        for (int i = 0; i < nFrames; i++)
        {
            float t = (i + 0.5f) * periodMs / nFrames;
            float d = MathF.Abs(t - centre);
            float open = baseOpen;
            if (a.Eyelid && d <= blinkHalf)         // no lid -> the eyes never close
            {
                float s = d / blinkHalf;            // 0 at centre -> 1 at edge
                float sm = s * s * (3 - 2 * s);     // smoothstep
                open = baseOpen * sm;
            }
            opens[i] = Math.Clamp((int)MathF.Round(open), 0, 100);
            frames[i] = RenderFrame(a, mood, opens[i]);
        }
        return (frames, opens);
    }
}
