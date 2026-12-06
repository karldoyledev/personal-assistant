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

    static void DrawEye(byte[] px, ArtParams a, int cx, int cy, Pose pose)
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
        float soft = 0.16f;                       // flat-edge AA width (v1.26)

        float pupilR = irisR * pose.PupilPct / 100f * a.PupilScale / 100f;
        float glintR = irisR * 0.11f * a.GlintScale / 100f;
        int glx = cx - (int)(irisR * 0.34f);
        int gly = cy - (int)(ky    * 0.40f);

        var (rimR, rimG, rimB) = (a.EyeRim.R, a.EyeRim.G, a.EyeRim.B);
        var (cenR, cenG, cenB) = (a.EyeCentre.R, a.EyeCentre.G, a.EyeCentre.B);
        var (pR, pG, pB) = (a.PupilCol.R, a.PupilCol.G, a.PupilCol.B);

        float coveredFrom = (100 - pose.OpenPct) / 100f;
        float lidY = cy - ky + 2f * ky * coveredFrom;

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

                if (py < lidY) continue;                // covered by the eyelid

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
    }

    /// <summary>The two eye centres for the current irisR / eyeSep.</summary>
    static (int L, int R) EyeCentres(ArtParams a)
    {
        int midX = W / 2;
        int sep = Math.Clamp(a.EyeSep, 40, W - 2 * a.IrisR - 8);
        return (midX - sep / 2, midX + sep / 2);
    }

    /// <summary>Draws the small LVGL mouth bar (mirrors faceMoodCommon sizes).</summary>
    static void DrawMouth(byte[] px, ArtParams a, Mood mood, int mouthOpen)
    {
        if (mood == Mood.Sad) return;               // firmware: frown arc instead
        int mw, mh, top;
        switch (mood)
        {
            case Mood.Alert:     mw = 44; mh = 12; top = H / 2 + 36 - 32; break;
            case Mood.Think:     mw = 38; mh = 6;  top = H / 2 + 40 - 32; break;
            case Mood.TalkQuiet: mw = 48; mh = 6 + mouthOpen * 30 / 100; top = H / 2 + 40 - 32; break;
            case Mood.TalkOpen:  mw = 48; mh = 6 + mouthOpen * 30 / 100; top = H / 2 + 40 - 32; break;
            default:             mw = 40; mh = 7;  top = H / 2 + 40 - 32; break; // CALM breathing
        }
        mh = Math.Clamp(mh, 1, H - top - 2);
        int midX = W / 2;
        int x0 = Clamp(midX - mw / 2, 0, W - 1);
        int x1 = Clamp(midX + mw / 2, 0, W - 1);
        int y0 = Clamp(top, 0, H - 1);
        int y1 = Clamp(top + mh, 0, H - 1);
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
    ///  Renders one mood frame (eyes + optional mouth) at the given openness.
    ///  Returns the full RGBA buffer (W×H).
    /// </summary>
    public static byte[] RenderFrame(ArtParams a, Mood mood, int openPct, int? mouthOpen = null)
    {
        var pose = a.PoseFor(mood);
        if (!a.Eyelid) openPct = 100;               // art without a lid never closes
        pose.OpenPct = Math.Clamp(openPct, 0, 100);
        var px = NewCanvas(a.Background);
        var (cxL, cxR) = EyeCentres(a);
        DrawEye(px, a, cxL, H / 2, pose);
        DrawEye(px, a, cxR, H / 2, pose);
        if (a.MouthBar) DrawMouth(px, a, mood, mouthOpen ?? pose.OpenPct);
        return px;
    }

    /// <summary>
    ///  All six moods as one 3×2 contact-sheet RGBA (720×352).
    /// </summary>
    public static byte[] RenderContact(ArtParams a, out int cw, out int ch)
    {
        cw = W * 3; ch = H * 2;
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
