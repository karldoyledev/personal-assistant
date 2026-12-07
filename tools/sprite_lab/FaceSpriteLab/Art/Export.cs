using System.Text;

namespace FaceSpriteLab.Art;

/// <summary>
///  Turns the current art into a paste-ready C++ block for the firmware
///  (src/face_sprite.cpp drawEye constants + src/main.cpp kMouthCol etc.),
///  so a direction chosen in the lab ports 1:1 to the board.
/// </summary>
public static class Export
{
    public static string BuildCpp(ArtParams a, string name)
    {
        var sb = new StringBuilder();
        sb.AppendLine("// =====================================================================");
        sb.AppendLine($"//  FaceSprite art - \"{name}\"  (from tools/sprite_lab, {DateTime.Now:yyyy-MM-dd HH:mm})");
        sb.AppendLine("//  Paste the relevant lines into src/face_sprite.cpp (drawEye) and");
        sb.AppendLine("//  src/main.cpp (kMouthCol / EYE_IRIS_R / eye centres) to port this look.");
        sb.AppendLine("// =====================================================================");

        if (!a.FlatFill)
        {
            sb.AppendLine("// -- drawEye(): radial-gradient iris (v1.25 style) --");
            sb.AppendLine($"const int dr = {a.EyeRim.R},   dg = {a.EyeRim.G},   db = {a.EyeRim.B};   // rim (edge)");
            sb.AppendLine($"const int br = {a.EyeCentre.R}, bg = {a.EyeCentre.G}, bb = {a.EyeCentre.B};   // centre");
        }
        else
        {
            sb.AppendLine("// -- drawEye(): FLAT glow disc (v1.26 flat path) --");
            sb.AppendLine($"const int er = {a.EyeRim.R}, eg = {a.EyeRim.G}, eb = {a.EyeRim.B};   // flat fill (~docs/face.png)");
        }

        if (a.Pupil)
        {
            sb.AppendLine("// -- pupil (defined dark pupil; radius = pose.pupilPct% of irisR) --");
            sb.AppendLine($"const int prr = {a.PupilCol.R}, prg = {a.PupilCol.G}, prb = {a.PupilCol.B};");
            sb.AppendLine($"// pupil size scale: pose.pupilPct * {a.PupilScale}/100");
        }

        if (a.Glint)
        {
            sb.AppendLine("// -- glint (white specular, at cx-0.34R, cy-0.40ky) --");
            sb.AppendLine($"const int grr = {a.GlintCol.R}, grg = {a.GlintCol.G}, grb = {a.GlintCol.B};");
            sb.AppendLine($"// glint radius = irisR * 0.11f * {a.GlintScale}/100");
        }

        if (!a.Eyelid)
            sb.AppendLine("// eyelid: disabled in this art (always wide open)");

        // (v1.27.0) texture / expression knobs that map onto the firmware.
        sb.AppendLine("// -- rim glow (src/face_sprite.cpp drawEye: float soft = ...) --");
        sb.AppendLine($"const float soft = {a.Soft.ToString("0.00", System.Globalization.CultureInfo.InvariantCulture)}f;  // AA rim width");
        sb.AppendLine("// -- HAPPY \"^^\" arch (src/face_sprite.cpp drawEye happyArch) --");
        sb.AppendLine($"const float archPeak  = {a.ArchPeak}f/100f;   // peak height as fraction of ky");
        sb.AppendLine($"const float archThick = {a.ArchThick}f/100f;  // arch thickness as fraction of ky");
        sb.AppendLine("// -- eyebrows (src/face_sprite.cpp drawEye, poseFor + Design) --");
        sb.AppendLine($"const int browLift   = {a.BrowLift};   // px the brow sits above the eye top");
        sb.AppendLine($"const int browSlant  = {a.BrowSlant};  // -100..100, + = inner brow lower (angry)");
        sb.AppendLine($"const int browCurve  = {a.BrowCurve};  // -100..100, + = arch up at the middle");
        sb.AppendLine($"const int browThick  = {a.BrowThick};  // px line thickness");
        sb.AppendLine($"const bool browEnable = {(a.BrowEnable ? "true" : "false")}; // false = no eyebrows");
        if (a.Blush)
        {
            sb.AppendLine("// -- kawaii blush cheeks (src/main.cpp: kBlushCol + dotCircle opa/size) --");
            sb.AppendLine($"static const lv_color_t kBlushCol = lv_color_make({a.BlushCol.R}, {a.BlushCol.G}, {a.BlushCol.B});");
            sb.AppendLine($"// lv_obj_set_style_bg_opa(faceBlush[i], {a.BlushOpa}, 0);  dotCircle(..., {a.BlushSize}, kBlushCol)");
        }
        else
        {
            sb.AppendLine("// blush: disabled in this art");
        }
        sb.AppendLine($"// smile/lips scale = {a.SmileScale}/100 (src/main.cpp faceMoodCommon arc/bar sizes)");

        sb.AppendLine("// -- geometry (src/main.cpp) --");
        sb.AppendLine($"#define EYE_IRIS_R    {a.IrisR}");
        sb.AppendLine($"// eye separation = {a.EyeSep}px -> faceEyesUpdate cxL/cxR = FACE_CANVAS_W/2 +/- {a.EyeSep / 2}");
        sb.AppendLine($"// roundness: every mood squash * {a.SquashFactor}/100");
        sb.AppendLine($"// background = ({a.Background.R},{a.Background.G},{a.Background.B})");
        if (a.MouthBar)
        {
            sb.AppendLine("// -- mouth bar (src/main.cpp kMouthCol) --");
            sb.AppendLine($"static const lv_color_t kMouthCol = lv_color_make({a.MouthCol.R}, {a.MouthCol.G}, {a.MouthCol.B});");
        }

        // -- paste-ready patch for the baked-in flashed default ----------------
        // Copy these lines into src/face_preset.cpp kDefaultSettings so the
        // look you chose in the studio becomes the default that gets flashed.
        sb.AppendLine("// -- src/face_preset.cpp kDefaultSettings patch (v1.29.0 studio) --");
        sb.AppendLine($"  {a.EyeRim.R}, {a.EyeRim.G}, {a.EyeRim.B},   // eyeR, eyeG, eyeB");
        sb.AppendLine($"  {a.Soft.ToString("0.00", System.Globalization.CultureInfo.InvariantCulture)}f,          // softRim");
        sb.AppendLine($"  0,              // eyeStyle");
        sb.AppendLine($"  {a.ArchPeak}f/100f,          // archPeak");
        sb.AppendLine($"  {a.ArchThick}f/100f,         // archThick");
        sb.AppendLine($"  {a.IrisR},             // irisR");
        sb.AppendLine($"  {a.BrowLift}, {a.BrowSlant}, {a.BrowCurve}, {a.BrowThick}, {(a.BrowEnable ? 1 : 0)}, // browLift, slant, curve, thick, enable");
        sb.AppendLine($"  {a.MouthCol.R}, {a.MouthCol.G}, {a.MouthCol.B},   // mouthR, mouthG, mouthB");
        sb.AppendLine($"  {a.BlushCol.R}, {a.BlushCol.G}, {a.BlushCol.B},   // blushR, blushG, blushB");
        sb.AppendLine($"  {(a.Blush ? a.BlushOpa : 0)},            // blushOpa  (0 = no blush in default kawaii)");
        sb.AppendLine($"  {a.BlushSize},             // blushSize");
        sb.AppendLine($"  -10, 42,                 // blushDx, blushDy");
        sb.AppendLine($"  46, 24, 36,          // calm   (arc w,h,y)  semi-circle smile");
        sb.AppendLine($"  70, 35, 20,          // happy  (arc w,h,y)  semi-circle smile");
        return sb.ToString();
    }

    /// <summary>
    ///  (v1.37.0) The PARTIAL face-preset JSON the firmware merges live with
    ///  <c>face facepreset set {json}</c> (src/face_preset.cpp keys). Only the
    ///  knobs the studio owns are sent; everything else on the board (mood
    ///  timings, per-mood mouth geometry) keeps its current value. One line,
    ///  invariant culture, well under the 2 KB serial RX buffer.
    /// </summary>
    public static string BuildPresetJson(ArtParams a)
    {
        var ci = System.Globalization.CultureInfo.InvariantCulture;
        string F(double v) => v.ToString("0.###", ci);
        var sb = new StringBuilder("{");
        sb.Append($"\"eye\":[{a.EyeRim.R},{a.EyeRim.G},{a.EyeRim.B}]");
        sb.Append($",\"softRim\":{F(a.Soft)}");
        sb.Append($",\"archPeak\":{F(a.ArchPeak / 100.0)}");
        sb.Append($",\"archThick\":{F(a.ArchThick / 100.0)}");
        sb.Append($",\"irisR\":{a.IrisR}");
        sb.Append($",\"brow\":[{a.BrowLift},{a.BrowSlant},{a.BrowCurve},{a.BrowThick},{(a.BrowEnable ? 1 : 0)}]");
        sb.Append($",\"mouth\":[{a.MouthCol.R},{a.MouthCol.G},{a.MouthCol.B}]");
        sb.Append($",\"blush\":[{a.BlushCol.R},{a.BlushCol.G},{a.BlushCol.B},{(a.Blush ? a.BlushOpa : 0)},{a.BlushSize}]");
        // (v1.38.0) background + layout [eyeSep, eyeCy, mouthThick]
        sb.Append($",\"bg\":[{a.Background.R},{a.Background.G},{a.Background.B}]");
        sb.Append($",\"layout\":[{a.EyeSep},{a.EyeY},{a.MouthThick}]");
        sb.Append('}');
        return sb.ToString();
    }

    /// <summary>Studio mood -> firmware <c>face mood</c> name (src/face.cpp kMoodNames).</summary>
    public static string FirmwareMoodName(Mood m) => m switch
    {
        Mood.TalkQuiet or Mood.TalkOpen => "talk",
        _ => m.ToString().ToLowerInvariant(),
    };
}
