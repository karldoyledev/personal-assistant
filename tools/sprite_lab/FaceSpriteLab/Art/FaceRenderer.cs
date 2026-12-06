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
    public const int W = 240;   // FACE_CANVAS_W
    public const int H = 176;   // FACE_CANVAS_H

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
        float lidY = cy - ky + 2f * ky * coveredFrom;
        bool happyArch = pose.EyeStyle == 1;      // v1.27.0 HAPPY "^^"
        bool lidFromBottom = pose.LidDir == 1;    // v1.33.0: cover from bottom (thinking)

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

                int i = row + px0 * 4;
                px[i]     = (byte)Math.Clamp((int)(r  * covIris), 0, 255);
                px[i + 1] = (byte)Math.Clamp((int)(g2 * covIris), 0, 255);
                px[i + 2] = (byte)Math.Clamp((int)(b  * covIris), 0, 255);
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

    /// <summary>The two eye centres for the current irisR / eyeSep.</summary>
    static (int L, int R) EyeCentres(ArtParams a)
    {
        int midX = W / 2;
        int sep = Math.Clamp(a.EyeSep, 40, W - 2 * a.IrisR - 8);
        return (midX - sep / 2, midX + sep / 2);
    }

    /// <summary>Draws the per-mood mouth — mirrors main.cpp faceMoodCommon (v1.27.0):
    /// CALM small smile arc · HAPPY big smile · SURPRISED round "o" · ALERT/THINK/TALK
    /// flat bars · SLEEPY thin line · SAD frown arc. Positions are the firmware's
    /// screen coordinates translated into the 240x176 canvas (screen minus 40,32).</summary>
    static void DrawMouth(byte[] px, ArtParams a, Mood mood, int mouthOpen)
    {
        int midX = W / 2;
        void Bar(int mw, int mh, int top)   // flat rounded bar
        {
            mh = Math.Clamp(mh, 1, H - top - 2);
            int x0 = Clamp(midX - mw / 2, 0, W - 1), x1 = Clamp(midX + mw / 2, 0, W - 1);
            int y0 = Clamp(top, 0, H - 1), y1 = Clamp(top + mh, 0, H - 1);
            for (int y = y0; y <= y1; y++)
            {
                int row = y * W * 4;
                for (int x = x0; x <= x1; x++)
                {
                    int i = row + x * 4;
                    px[i] = a.MouthCol.R; px[i + 1] = a.MouthCol.G;
                    px[i + 2] = a.MouthCol.B; px[i + 3] = 255;
                }
            }
        }
        void Cir(int d, int top)            // filled circle "o" (SURPRISED)
        {
            int r = d / 2;
            int cyy = top + r;
            for (int y = top; y <= top + d; y++)
                for (int x = midX - r; x <= midX + r; x++)
                {
                    float dx = x - midX, dy = y - cyy;
                    if (dx * dx + dy * dy > (r - 0.5f) * (r - 0.5f)) continue;
                    if (x < 0 || x >= W || y < 0 || y >= H) continue;
                    int i = (y * W + x) * 4;
                    px[i] = a.MouthCol.R; px[i + 1] = a.MouthCol.G;
                    px[i + 2] = a.MouthCol.B; px[i + 3] = 255;
                }
        }
        void Arc(int w, int boxH, int top, bool frown, int thick)  // smile/frown curve — true semi-circle, uniform stroke thickness
        {
            float scale = a.SmileScale / 100f;
            int wt = (int)(w * scale);
            int radius = Math.Max(3, wt / 2);          // semi-circle: height == radius == width/2
            int hh = radius;
            int thick2 = Math.Max(1, thick);
            for (int x = midX - radius; x <= midX + radius; x++)
            {
                if (x < 0 || x >= W) continue;
                float t = (float)(x - midX) / (float)radius;   // -1..1
                float drop = MathF.Sqrt(Math.Max(0f, 1f - t * t)) * (float)hh;  // circular arc
                int yc = top + (int)(frown ? -drop : drop);
                for (int k = 0; k < thick2 && yc + k < H; k++)
                {
                    int y = yc + k;
                    if (y < 0 || y >= H) continue;
                    int i = (y * W + x) * 4;
                    px[i] = a.MouthCol.R; px[i + 1] = a.MouthCol.G;
                    px[i + 2] = a.MouthCol.B; px[i + 3] = 255;
                }
            }
        }

        switch (mood)
        {
            // canvas y = (FACE_CY + screenOffset) - 32 = H/2 + screenOffset  (H/2 == FACE_CY-32)
            case Mood.Calm:      Arc(38, 20, H / 2 + 40, frown: false, thick: 3); break; // smaller, cuter semi-circle smile (same y as Think)
            case Mood.Happy:     Arc(54, 28, H / 2 + 22, frown: false, thick: 5); break; // smaller delighted semi-circle smile
            case Mood.Alert:     Bar(44, 12, H / 2 + 36); break;
            case Mood.Surprised: Cir(22, H / 2 + 34); break;
            case Mood.Think:     Bar(38, 6, H / 2 + 40); break;
            case Mood.TalkQuiet:
            case Mood.TalkOpen:  Bar(48, Math.Max(6, 6 + mouthOpen * 30 / 100), H / 2 + 40); break;
            case Mood.Sleepy:    Bar(30, 4, H / 2 + 42); break;
            case Mood.Sad:       Arc(64, 64, H / 2 + 38, frown: true, thick: 7); break;  // SAD frown — same y as Calm smile
            case Mood.Angry:     Arc(64, 64, H / 2 + 38, frown: true, thick: 7); break;  // Angry frown — same y as Calm smile
            default:             Arc(64, 64, H / 2 + 38, frown: true, thick: 7); break;  // fallback frown — same y as Calm smile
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
        int cy = H / 2;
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
        DrawEye(px, a, cxL, H / 2, 0, pose); // left eye
        DrawEye(px, a, cxR, H / 2, 1, pose); // right eye
        DrawBlush(px, a, mood);
        if (a.MouthBar) DrawMouth(px, a, mood, mouthOpen ?? pose.OpenPct);
        return px;
    }

    /// <summary>
    ///  All nine moods as one 3×3 contact-sheet RGBA (720×528).
    /// </summary>
    public static byte[] RenderContact(ArtParams a, out int cw, out int ch)
    {
        cw = W * 3; ch = H * 3;
        var sheet = new byte[cw * ch * 4];
        for (int i = 0; i < ArtPose.Moods.Length; i++)
        {
            var frame = RenderFrame(a, ArtPose.Moods[i], 100);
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
