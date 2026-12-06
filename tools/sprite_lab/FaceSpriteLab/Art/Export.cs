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
        return sb.ToString();
    }
}
