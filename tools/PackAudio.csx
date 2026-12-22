// PackAudio.csx - stage 1 of the audio pack: extracts every sound's raw WAV/OGG from the user's own data.win,
// audiogroupN.dat and the loose .ogg files next to it into build\audio_src\NNN.wav|ogg plus build\audio_src\index.txt.
// Stage 2 is tools\audioenc.c (built in WSL), which turns that folder into pack\audio.bin (22 kHz IMA-ADPCM).
// Run:  UndertaleModCli load Downwell\data.win -s tools\PackAudio.csx   (stdin closed)
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Collections.Generic;
using UndertaleModLib;
using UndertaleModLib.Models;

EnsureDataLoaded();
string dir = Path.GetDirectoryName(FilePath);
string outDir = @"d:\Git Repos\Downwell PSP Port\build\audio_src";
Directory.CreateDirectory(outDir);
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
var idx = new StringBuilder();
int i = 0, missing = 0;
foreach (var s in Data.Sounds)
{
    byte[] bytes = null;
    var gd = GroupData(s.GroupID);
    if (s.AudioFile != null) bytes = s.AudioFile.Data;
    else if (gd != null && s.AudioID >= 0 && s.AudioID < gd.EmbeddedAudio.Count) bytes = gd.EmbeddedAudio[s.AudioID].Data;
    else if (s.File != null)
    {
        string p = Path.Combine(dir, s.File.Content);
        if (!File.Exists(p) && !Path.HasExtension(p)) p += ".ogg";
        if (File.Exists(p)) bytes = File.ReadAllBytes(p);
    }
    string ext = "none";
    if (bytes != null && bytes.Length > 4) ext = bytes[0] == 'R' ? "wav" : (bytes[0] == 'O' ? "ogg" : "bin");
    if (bytes == null || bytes.Length < 12) { missing++; ext = "none"; }
    else File.WriteAllBytes(Path.Combine(outDir, i.ToString("D3") + "." + ext), bytes);
    // volume is the sound asset's own gain; pitch 0 means "unset" (= 1)
    idx.AppendLine(string.Join(" ", i, s.Name.Content, ext, s.Volume.ToString("R", System.Globalization.CultureInfo.InvariantCulture), s.Pitch.ToString("R", System.Globalization.CultureInfo.InvariantCulture)));
    i++;
}
File.WriteAllText(Path.Combine(outDir, "index.txt"), idx.ToString());
