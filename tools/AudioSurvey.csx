// AudioSurvey.csx - read-only: lists every sound in data.win (+ audiogroupN.dat) with format, rate, channels, duration, size.
// Run:  UndertaleModCli load Downwell\data.win -s tools\AudioSurvey.csx   (stdin closed). Writes dump\audio_survey.txt
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Collections.Generic;
using UndertaleModLib;
using UndertaleModLib.Models;

EnsureDataLoaded();
string dir = Path.GetDirectoryName(FilePath);
var groups = new Dictionary<int, UndertaleData>();
UndertaleData GroupData(int g)
{
    if (g == 0) return Data;
    if (groups.TryGetValue(g, out var d)) return d;
    string p = Path.Combine(dir, "audiogroup" + g + ".dat");
    if (!File.Exists(p)) { groups[g] = null; return null; }
    using (var fs = new FileStream(p, FileMode.Open, FileAccess.Read)) d = UndertaleIO.Read(fs, (w, f) => { });
    groups[g] = d; return d;
}
string Describe(byte[] b, out double seconds)
{
    seconds = 0;
    if (b == null || b.Length < 12) return "empty";
    if (b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[3] == 'F')
    {
        int ch = 0, rate = 0, bits = 0, fmt = 0, dataLen = 0;
        int o = 12;
        while (o + 8 <= b.Length)
        {
            string id = Encoding.ASCII.GetString(b, o, 4); int len = BitConverter.ToInt32(b, o + 4);
            if (id == "fmt ") { fmt = BitConverter.ToInt16(b, o + 8); ch = BitConverter.ToInt16(b, o + 10); rate = BitConverter.ToInt32(b, o + 12); bits = BitConverter.ToInt16(b, o + 22); }
            if (id == "data") { dataLen = len; break; }
            o += 8 + len + (len & 1);
        }
        if (ch > 0 && bits > 0 && rate > 0) seconds = (double)dataLen / (ch * (bits / 8) * rate);
        return $"WAV fmt{fmt} {ch}ch {rate}Hz {bits}bit";
    }
    if (b[0] == 'O' && b[1] == 'g' && b[2] == 'g' && b[3] == 'S')
    {
        int segs = b[26]; int h = 27 + segs;
        int ch = b[h + 11], rate = BitConverter.ToInt32(b, h + 12);
        // last page granule position = total samples
        long gran = 0;
        for (int i = b.Length - 14; i >= 0; i--) if (b[i] == 'O' && b[i + 1] == 'g' && b[i + 2] == 'g' && b[i + 3] == 'S') { gran = BitConverter.ToInt64(b, i + 6); break; }
        if (rate > 0) seconds = (double)gran / rate;
        return $"OGG {ch}ch {rate}Hz";
    }
    return "unknown magic " + b[0].ToString("X2") + b[1].ToString("X2") + b[2].ToString("X2") + b[3].ToString("X2");
}
var sb = new StringBuilder();
long totalEmb = 0; double totalSec = 0;
var byFmt = new Dictionary<string, (int n, long bytes, double sec)>();
int idx = 0;
foreach (var s in Data.Sounds)
{
    string where; byte[] bytes = null; string fmtStr = "-"; double sec = 0;
    var gd = GroupData(s.GroupID);
    if (s.AudioFile != null) { bytes = s.AudioFile.Data; where = "embedded"; }
    else if (gd != null && s.AudioID >= 0 && s.AudioID < gd.EmbeddedAudio.Count) { bytes = gd.EmbeddedAudio[s.AudioID].Data; where = "group" + s.GroupID; }
    else where = "external:" + s.File;
    if (bytes != null) fmtStr = Describe(bytes, out sec);
    long len = bytes?.Length ?? 0;
    totalEmb += len; totalSec += sec;
    string key = fmtStr.Split(' ')[0] + " " + (fmtStr.Contains("Hz") ? fmtStr.Substring(fmtStr.IndexOf("ch") - 1) : "");
    byFmt.TryGetValue(key, out var cur); byFmt[key] = (cur.n + 1, cur.bytes + len, cur.sec + sec);
    sb.AppendLine($"{idx,3} {s.Name.Content,-34} flags=0x{(int)s.Flags:X} grp={s.GroupID} aid={s.AudioID,4} vol={s.Volume:F2} pitch={s.Pitch:F2} {where,-10} {len,9} B {sec,7:F2}s  {fmtStr}  file={s.File?.Content}");
    idx++;
}
sb.AppendLine();
sb.AppendLine($"TOTAL {Data.Sounds.Count} sounds, {totalEmb} bytes, {totalSec:F1} s");
foreach (var kv in byFmt.OrderByDescending(k => k.Value.bytes)) sb.AppendLine($"  {kv.Key,-30} n={kv.Value.n,4} bytes={kv.Value.bytes,10} sec={kv.Value.sec,8:F1}");
sb.AppendLine("AudioGroups: " + string.Join(", ", Data.AudioGroups.Select(a => a.Name.Content)));
File.WriteAllText(@"d:\Git Repos\Downwell PSP Port\dump\audio_survey.txt", sb.ToString());
