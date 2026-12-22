// PackShaders.csx - UndertaleModCli script: analyses the fragment shaders of the user's own data.win and writes pack\shaders.bin.
// The PSP has no programmable shaders, so the runtime emulates them as colour -> colour functions applied to the 256-entry palette (shade.c).
// That is exact for shaders whose output depends only on the texel colour. This tool recognises three families by their GLSL and extracts their constants:
//   kind 1  classifier : texel -> one of four palette colours L/M/D/S (white/red/black/blue detection); the theme shaders, shaderTemplate, shaderPlayerRed
//   kind 2  silhouette : alpha >= 0.5 -> white (shaderHit)
//   kind 3  stripe     : green >= thr -> opaque colour, kept only on world columns where floor(mod(x, period)) >= step (the player's afterimages)
//   kind 0  anything else is reported and left as a no-op
// Run:  UndertaleModCli load <path>\data.win -s tools\PackShaders.csx   (stdin closed). Writes pack\shaders.bin and pack\shaders_report.txt
// shaders.bin: u32 count, then 32 bytes per shader: u8 kind, u8 flags (bit0: black texels become transparent), u8 period, u8 pad,
//   u16 gthr1000, u16 step1000, u16 col[4][3] (L, M, D, S as numerators over 256; kind 3 keeps its colour in col[0])
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Collections.Generic;
using System.Text.RegularExpressions;

EnsureDataLoaded();
string outDir = @"d:\Git Repos\Downwell PSP Port\pack";
Directory.CreateDirectory(outDir);
var report = new StringBuilder();

string Body(string frag)
{
    int i = frag.IndexOf("void main()");
    if (i < 0) return null;
    string b = frag.Substring(i);
    b = Regex.Replace(b, @"//[^\n]*", "");
    return b;
}
double Num(string s)
{
    s = s.Trim();
    var m = Regex.Match(s, @"^([-\d.]+)\s*/\s*([-\d.]+)$");
    if (m.Success) return double.Parse(m.Groups[1].Value, System.Globalization.CultureInfo.InvariantCulture) / double.Parse(m.Groups[2].Value, System.Globalization.CultureInfo.InvariantCulture);
    return double.Parse(s, System.Globalization.CultureInfo.InvariantCulture);
}
ushort Num256(string s) { return (ushort)Math.Round(Num(s) * 256.0); }

// vec3(a,b,c) -> three numerators over 256; names are resolved against the shader's own "vec3 name = vec3(...)" declarations
ushort[] Vec3(string expr, Dictionary<string, ushort[]> names)
{
    expr = expr.Trim();
    if (names.ContainsKey(expr)) return names[expr];
    var m = Regex.Match(expr, @"^vec3\(\s*([^,]+),\s*([^,]+),\s*([^)]+)\)$");
    if (!m.Success) return null;
    return new ushort[] { Num256(m.Groups[1].Value), Num256(m.Groups[2].Value), Num256(m.Groups[3].Value) };
}
Dictionary<string, ushort[]> Names(string body)
{
    var d = new Dictionary<string, ushort[]>();
    foreach (Match m in Regex.Matches(body, @"vec3\s+(\w+)\s*=\s*(vec3\(\s*[^,]+,\s*[^,]+,\s*[^)]+\))\s*;"))
    {
        var v = Vec3(m.Groups[2].Value, d);
        if (v != null) d[m.Groups[1].Value] = v;
    }
    return d;
}
// body with the parts that differ between classifier shaders removed (unused declarations, the four colour assignments, the optional alpha line)
string ClassifierCore(string body)
{
    string b = body;
    b = Regex.Replace(b, @"^\s*vec2\s+tex(Left|Right)\s*=\s*texCoord;\s*$", "", RegexOptions.Multiline);
    b = Regex.Replace(b, @"^\s*vec4\s+colour(Left|Right)\s*;\s*$", "", RegexOptions.Multiline);
    b = Regex.Replace(b, @"^\s*color[LMDS]\s*=.*;\s*$", "", RegexOptions.Multiline);
    b = Regex.Replace(b, @"^\s*vec3\s+(red|white|black|green|blue)\s*=.*;\s*$", "", RegexOptions.Multiline);
    b = Regex.Replace(b, @"^\s*colour\.a\s*=\s*mix\(colour\.a,0\.0,step\(0\.5,blackOrNot\)\);\s*$", "", RegexOptions.Multiline);
    return Regex.Replace(b, @"\s+", " ").Trim();
}

string templateCore = null;
for (int i = 0; i < Data.Shaders.Count; i++)
    if (Data.Shaders[i].Name.Content == "shaderTemplate") templateCore = ClassifierCore(Body(Data.Shaders[i].GLSL_ES_Fragment.Content));
if (templateCore == null) { Console.WriteLine("shaderTemplate not found: cannot recognise classifier shaders"); return; }

var ms = new MemoryStream(); var bw = new BinaryWriter(ms);
bw.Write((uint)Data.Shaders.Count);
int[] counts = new int[4];
for (int i = 0; i < Data.Shaders.Count; i++)
{
    var s = Data.Shaders[i];
    string name = s.Name.Content;
    string body = Body(s.GLSL_ES_Fragment?.Content ?? "");
    byte kind = 0, flags = 0, period = 0; ushort gthr = 0, stp = 0; var col = new ushort[4][];
    for (int k = 0; k < 4; k++) col[k] = new ushort[3];
    string why = "";
    try
    {
        if (body == null) why = "no main()";
        else if (ClassifierCore(body) == templateCore)
        {
            var names = Names(body);
            var got = new Dictionary<char, ushort[]>();
            foreach (Match m in Regex.Matches(body, @"^\s*color([LMDS])\s*=\s*(.*?);\s*$", RegexOptions.Multiline))
            {
                var v = Vec3(m.Groups[2].Value.Replace("\t", " "), names);
                if (v == null) { why = "cannot parse color" + m.Groups[1].Value + " = " + m.Groups[2].Value; break; }
                got[m.Groups[1].Value[0]] = v;
            }
            if (why == "" && got.Count == 4)
            {
                kind = 1; col[0] = got['L']; col[1] = got['M']; col[2] = got['D']; col[3] = got['S'];
                if (Regex.IsMatch(body, @"colour\.a\s*=\s*mix\(colour\.a,0\.0,step\(0\.5,blackOrNot\)\)")) flags |= 1;
            }
            else if (why == "") why = "classifier without all four colours";
        }
        else if (Regex.IsMatch(body, @"colour\.rgb\s*=\s*mix\(colour\.rgb,white,step\(0\.5,colour\.a\)\)") && Regex.Matches(body, @"step\(").Count == 1)
        {
            kind = 2;
        }
        else
        {
            var mg = Regex.Match(body, @"colour\s*=\s*mix\(transparent,red,step\(([\d.]+),colour\.g\)\)");
            var mx = Regex.Match(body, @"colour\s*=\s*mix\(transparent,colour,step\(([\d.]+),floor\(mod\(v_vPosition\.x,([\d.]+)\)\)\)\)");
            var mr = Regex.Match(body, @"vec4\s+red\s*=\s*vec4\(\s*([^,]+),\s*([^,]+),\s*([^,]+),\s*([^)]+)\)");
            if (mg.Success && mx.Success && mr.Success && !body.Contains("v_vPosition.y") && Regex.Matches(body, @"colour\s*=\s*mix\(").Count == 2)
            {
                kind = 3;
                gthr = (ushort)Math.Round(Num(mg.Groups[1].Value) * 1000); stp = (ushort)Math.Round(Num(mx.Groups[1].Value) * 1000); period = (byte)Math.Round(Num(mx.Groups[2].Value));
                col[0] = new ushort[] { Num256(mr.Groups[1].Value), Num256(mr.Groups[2].Value), Num256(mr.Groups[3].Value) };
            }
            else why = "not one of the recognised shader families";
        }
    }
    catch (Exception e) { kind = 0; why = "parse error: " + e.Message; }
    counts[kind]++;
    bw.Write(kind); bw.Write(flags); bw.Write(period); bw.Write((byte)0); bw.Write(gthr); bw.Write(stp);
    for (int k = 0; k < 4; k++) for (int c = 0; c < 3; c++) bw.Write(col[k][c]);
    string desc = kind == 1 ? string.Format("classifier L={0} M={1} D={2} S={3}{4}", string.Join(",", col[0]), string.Join(",", col[1]), string.Join(",", col[2]), string.Join(",", col[3]), (flags & 1) != 0 ? " black->transparent" : "")
        : kind == 2 ? "white silhouette"
        : kind == 3 ? string.Format("stripes: colour {0} where g>={1}/1000, keep columns floor(mod(x,{2}))>={3}/1000", string.Join(",", col[0]), gthr, period, stp)
        : "unsupported (" + why + ")";
    report.AppendLine(string.Format("{0,3} {1,-22} kind {2}  {3}", i, name, kind, desc));
}
File.WriteAllBytes(Path.Combine(outDir, "shaders.bin"), ms.ToArray());
report.AppendLine(string.Format("\ntotal {0}: unsupported {1}, classifiers {2}, silhouettes {3}, stripes {4}", Data.Shaders.Count, counts[0], counts[1], counts[2], counts[3]));
File.WriteAllText(Path.Combine(outDir, "shaders_report.txt"), report.ToString());
Console.WriteLine(report.ToString());
