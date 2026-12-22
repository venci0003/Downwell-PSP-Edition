// PackCode.csx - UndertaleModCli script, stage 2 of the pack builder.
// Exports strings, variable/function tables, bytecode, objects (+events), rooms, masks, fonts, sounds, scripts
// from the user's own data.win into pack\*.bin in simple little-endian binary formats read by the PSP runtime.
// Run:  UndertaleModCli load <path>\data.win -s tools\PackCode.csx   (stdin closed)
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Collections.Generic;

EnsureDataLoaded();
string outDir = @"d:\Git Repos\Downwell PSP Port\pack";
Directory.CreateDirectory(outDir);
var report = new StringBuilder();

Dictionary<T, int> IndexMap<T>(IList<T> list) where T : class
{
    var d = new Dictionary<T, int>(ReferenceEqualityComparer.Instance as IEqualityComparer<T>);
    for (int i = 0; i < list.Count; i++) if (list[i] != null) d[list[i]] = i;
    return d;
}
T Safe<T>(Func<T> f) { try { return f(); } catch { return default(T); } }

var strIdx = IndexMap(Data.Strings);
var varIdx = IndexMap(Data.Variables);
var funcIdx = IndexMap(Data.Functions);
var codeIdx = IndexMap(Data.Code);
var objIdx = IndexMap(Data.GameObjects);
var sprIdx = IndexMap(Data.Sprites);
var bgIdx = IndexMap(Data.Backgrounds);
int SI(UndertaleString s) => s != null && strIdx.TryGetValue(s, out int i) ? i : -1;
int CI(UndertaleCode c) => c != null && codeIdx.TryGetValue(c, out int i) ? i : -1;
int OI(UndertaleGameObject o) => o != null && objIdx.TryGetValue(o, out int i) ? i : -1;
int SPI(UndertaleSprite s) => s != null && sprIdx.TryGetValue(s, out int i) ? i : -1;
int BI(UndertaleBackground b) => b != null && bgIdx.TryGetValue(b, out int i) ? i : -1;

// ---------- strings ----------
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "strings.bin"))))
{
    var enc = new UTF8Encoding(false);
    var blobs = Data.Strings.Select(s => enc.GetBytes(s.Content ?? "")).ToList();
    bw.Write((uint)blobs.Count);
    uint off = 0;
    foreach (var b in blobs) { bw.Write(off); off += (uint)b.Length + 1; }
    bw.Write(off);
    foreach (var b in blobs) { bw.Write(b); bw.Write((byte)0); }
}
// ---------- variables / functions ----------
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "vars.bin"))))
{
    bw.Write((uint)Data.Variables.Count);
    foreach (var v in Data.Variables) { bw.Write(SI(v.Name)); bw.Write((int)v.InstanceType); bw.Write(v.VarID); }
}
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "funcs.bin"))))
{
    bw.Write((uint)Data.Functions.Count);
    foreach (var f in Data.Functions) bw.Write(SI(f.Name));
}

// ---------- code ----------
// Instruction record (16 bytes): u8 op, u8 t1, u8 t2, u8 x | i16 inst, u16 ref | i32 a | i32 b
var hist = new Dictionary<string, int>();
int badJumps = 0, badChildren = 0, totalInstr = 0;
var instrBlobs = new List<byte[]>();
var codeRows = new List<(int name, int root, int start, int first, int count, int args, int locals)>();
var rootFirst = new Dictionary<UndertaleCode, int>();
int running = 0;
// pass 1: roots get contiguous instruction ranges
foreach (var c in Data.Code) if (c.ParentEntry == null) { rootFirst[c] = running; running += c.Instructions.Count; }
var instrOut = new MemoryStream();
var ib = new BinaryWriter(instrOut);
foreach (var c in Data.Code)
{
    if (c.ParentEntry != null) continue;
    // word addresses
    var addr = new uint[c.Instructions.Count + 1];
    for (int i = 0; i < c.Instructions.Count; i++) addr[i] = (i == 0 ? 0 : addr[i - 1]) + (i == 0 ? 0 : c.Instructions[i - 1].CalculateInstructionSize());
    // fix: addr[i] = sum of sizes before i
    uint acc = 0; for (int i = 0; i < c.Instructions.Count; i++) { addr[i] = acc; acc += c.Instructions[i].CalculateInstructionSize(); }
    addr[c.Instructions.Count] = acc;
    var byAddr = new Dictionary<uint, int>();
    for (int i = 0; i <= c.Instructions.Count; i++) byAddr[addr[i]] = i;

    for (int i = 0; i < c.Instructions.Count; i++)
    {
        var ins = c.Instructions[i];
        byte op = (byte)ins.Kind, t1 = (byte)ins.Type1, t2 = (byte)ins.Type2, x = 0;
        short inst = (short)ins.TypeInst; ushort rf = (ushort)ins.ReferenceType;
        int a = 0, b = 0;
        string key = ins.Kind + "." + ins.Type1 + "." + ins.Type2;
        switch (ins.Kind)
        {
            case UndertaleInstruction.Opcode.B:
            case UndertaleInstruction.Opcode.Bt:
            case UndertaleInstruction.Opcode.Bf:
            case UndertaleInstruction.Opcode.PushEnv:
            case UndertaleInstruction.Opcode.PopEnv:
                if (ins.JumpOffsetPopenvExitMagic) { a = -1; b = 1; }
                else
                {
                    uint tgt = (uint)((int)addr[i] + ins.JumpOffset);
                    if (byAddr.TryGetValue(tgt, out int ti)) a = ti; else { a = -1; badJumps++; }
                }
                break;
            case UndertaleInstruction.Opcode.Cmp: x = (byte)ins.ComparisonKind; break;
            case UndertaleInstruction.Opcode.PushI: a = ins.ValueShort; break;
            case UndertaleInstruction.Opcode.Push:
            case UndertaleInstruction.Opcode.PushLoc:
            case UndertaleInstruction.Opcode.PushGlb:
            case UndertaleInstruction.Opcode.PushBltn:
                switch (ins.Type1)
                {
                    case UndertaleInstruction.DataType.Double: { long bits = BitConverter.DoubleToInt64Bits(ins.ValueDouble); a = (int)bits; b = (int)(bits >> 32); break; }
                    case UndertaleInstruction.DataType.Int64: { long v = ins.ValueLong; a = (int)v; b = (int)(v >> 32); break; }
                    case UndertaleInstruction.DataType.Float: a = BitConverter.SingleToInt32Bits((float)ins.ValueDouble); break;
                    case UndertaleInstruction.DataType.Int16: a = ins.ValueShort; break;
                    case UndertaleInstruction.DataType.String: a = SI(Safe(() => ins.ValueString.Resource)); break;
                    case UndertaleInstruction.DataType.Variable: a = varIdx.TryGetValue(ins.ValueVariable, out int vi) ? vi : -1; break;
                    case UndertaleInstruction.DataType.Int32:
                    case UndertaleInstruction.DataType.Boolean:
                    default:
                        {
                            var fn = Safe(() => ins.ValueFunction);
                            if (fn != null && funcIdx.TryGetValue(fn, out int fi)) { a = fi; b = 1; /* b=1: function reference */ }
                            else a = Safe(() => ins.ValueInt);
                            break;
                        }
                }
                break;
            case UndertaleInstruction.Opcode.Pop:
                if (ins.Type1 == UndertaleInstruction.DataType.Int16) { a = ins.ValueShort; b = 1; }
                else a = varIdx.TryGetValue(ins.ValueVariable, out int pvi) ? pvi : -1;
                break;
            case UndertaleInstruction.Opcode.Call:
                a = funcIdx.TryGetValue(ins.ValueFunction, out int cfi) ? cfi : -1; b = ins.ArgumentsCount; break;
            case UndertaleInstruction.Opcode.CallV: b = ins.ArgumentsCount; break;
            case UndertaleInstruction.Opcode.Dup: x = ins.Extra; a = ins.SwapExtra; break;
            case UndertaleInstruction.Opcode.Break: a = ins.ExtendedKind; b = Safe(() => ins.IntArgument); key += ".ext" + ins.ExtendedKind; break;
            default: break;
        }
        if (ins.Kind == UndertaleInstruction.Opcode.Push || ins.Kind == UndertaleInstruction.Opcode.Pop || ins.Kind == UndertaleInstruction.Opcode.PushLoc || ins.Kind == UndertaleInstruction.Opcode.PushGlb || ins.Kind == UndertaleInstruction.Opcode.PushBltn)
            key += "." + ins.TypeInst + "." + ins.ReferenceType;
        hist.TryGetValue(key, out int hc); hist[key] = hc + 1;
        ib.Write(op); ib.Write(t1); ib.Write(t2); ib.Write(x);
        ib.Write(inst); ib.Write(rf); ib.Write(a); ib.Write(b);
        totalInstr++;
    }
    codeRows.Add((SI(c.Name), codeIdx[c], 0, rootFirst[c], c.Instructions.Count, c.ArgumentsCount, (int)c.LocalsCount));
}
// child entries: start instruction = instruction at word address Offset/4 inside the parent's stream
foreach (var c in Data.Code)
{
    if (c.ParentEntry == null) continue;
    var p = c.ParentEntry;
    uint acc = 0; int start = -1; uint want = c.Offset / 4;
    for (int i = 0; i < p.Instructions.Count; i++) { if (acc == want) { start = i; break; } acc += p.Instructions[i].CalculateInstructionSize(); }
    if (start < 0) badChildren++;
    codeRows.Add((SI(c.Name), codeIdx[p], Math.Max(0, start), rootFirst[p], p.Instructions.Count, c.ArgumentsCount, (int)c.LocalsCount));
}
// code.bin: u32 numCodes (in Data.Code order); per: i32 name, i32 root, i32 start, i32 first, i32 count, u16 args, u16 locals
var rowByCode = new (int name, int root, int start, int first, int count, int args, int locals)[Data.Code.Count];
{
    var byName = new Dictionary<int, int>();
    foreach (var r in codeRows) { }
    int ri = 0;
    // codeRows was appended roots-then-children; re-key by code index (root field = parent's code index for children, own index for roots)
    int rootCursor = 0, childCursor = 0;
    var roots = Data.Code.Where(c => c.ParentEntry == null).ToList();
    var kids = Data.Code.Where(c => c.ParentEntry != null).ToList();
    for (int i = 0; i < roots.Count; i++) rowByCode[codeIdx[roots[i]]] = codeRows[i];
    for (int i = 0; i < kids.Count; i++) rowByCode[codeIdx[kids[i]]] = codeRows[roots.Count + i];
}
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "code.bin"))))
{
    bw.Write((uint)rowByCode.Length);
    bw.Write((uint)totalInstr);
    foreach (var r in rowByCode) { bw.Write(r.name); bw.Write(r.root); bw.Write(r.start); bw.Write(r.first); bw.Write(r.count); bw.Write((ushort)r.args); bw.Write((ushort)Math.Min(65535, r.locals)); }
    bw.Write(instrOut.ToArray());
}
report.AppendLine($"code entries={Data.Code.Count} instructions={totalInstr} badJumps={badJumps} badChildStarts={badChildren}");

// ---------- objects ----------
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "objects.bin"))))
{
    bw.Write((uint)Data.GameObjects.Count);
    foreach (var o in Data.GameObjects)
    {
        bw.Write(SI(o.Name)); bw.Write(SPI(o.Sprite)); bw.Write(SPI(o.TextureMaskId)); bw.Write(OI(o.ParentId));
        bw.Write(o.Depth); bw.Write((byte)(o.Visible ? 1 : 0)); bw.Write((byte)(o.Solid ? 1 : 0)); bw.Write((byte)(o.Persistent ? 1 : 0)); bw.Write((byte)0);
        var evs = new List<(int type, int sub, int code)>();
        for (int t = 0; t < o.Events.Count; t++)
            foreach (var ev in o.Events[t])
                foreach (var act in ev.Actions)
                    evs.Add((t, (int)ev.EventSubtype, CI(act.CodeId)));
        bw.Write(evs.Count);
        foreach (var e in evs) { bw.Write((byte)e.type); bw.Write((byte)0); bw.Write((ushort)0); bw.Write(e.sub); bw.Write(e.code); }
    }
}
// ---------- sprites: collision masks ----------
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "masks.bin"))))
{
    bw.Write((uint)Data.Sprites.Count);
    foreach (var s in Data.Sprites)
    {
        bw.Write((ushort)s.CollisionMasks.Count);
        bw.Write((ushort)(s.MarginRight - s.MarginLeft + 1)); bw.Write((ushort)(s.MarginBottom - s.MarginTop + 1));
        foreach (var m in s.CollisionMasks) { var d = m.Data ?? new byte[0]; bw.Write(d.Length); bw.Write(d); }
    }
}
// ---------- sprites: animation playback speed ----------
// u32 count; per sprite: f32 speed, u8 type (0 = frames per second, 1 = frames per game frame), 3 bytes pad
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "sprite_anim.bin"))))
{
    bw.Write((uint)Data.Sprites.Count);
    foreach (var s in Data.Sprites) { bw.Write(s.GMS2PlaybackSpeed); bw.Write((byte)(int)s.GMS2PlaybackSpeedType); bw.Write((byte)0); bw.Write((byte)0); bw.Write((byte)0); }
}
// ---------- fonts ----------
var itemIdx = IndexMap(Data.TexturePageItems);
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "fonts.bin"))))
{
    bw.Write((uint)Data.Fonts.Count);
    foreach (var f in Data.Fonts)
    {
        bw.Write(SI(f.Name)); bw.Write(f.Texture != null && itemIdx.TryGetValue(f.Texture, out int fti) ? fti : -1);
        bw.Write(f.EmSize); bw.Write((int)f.LineHeight); bw.Write(f.ScaleX); bw.Write(f.ScaleY); bw.Write((int)f.Ascender);
        bw.Write((ushort)f.Glyphs.Count); bw.Write((ushort)0);
        foreach (var g in f.Glyphs) { bw.Write((ushort)g.Character); bw.Write((short)g.SourceX); bw.Write((short)g.SourceY); bw.Write((short)g.SourceWidth); bw.Write((short)g.SourceHeight); bw.Write((short)g.Shift); bw.Write((short)g.Offset); }
    }
}
// ---------- sounds ----------
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "sounds.bin"))))
{
    bw.Write((uint)Data.Sounds.Count);
    foreach (var s in Data.Sounds) { bw.Write(SI(s.Name)); bw.Write(SI(s.File)); bw.Write((int)s.Flags); bw.Write(s.Volume); bw.Write(s.Pitch); bw.Write(s.GroupID); bw.Write(s.AudioID); }
}
// ---------- scripts / global init / room order ----------
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "scripts.bin"))))
{
    bw.Write((uint)Data.Scripts.Count);
    foreach (var s in Data.Scripts) { bw.Write(SI(s.Name)); bw.Write(CI(s.Code)); }
    var gi = Data.GlobalInitScripts.Select(g => CI(g.Code)).ToList();
    bw.Write((uint)gi.Count); foreach (var g in gi) bw.Write(g);
    var ro = Data.GeneralInfo.RoomOrder.Select(r => Data.Rooms.IndexOf(r.Resource)).ToList();
    bw.Write((uint)ro.Count); foreach (var r in ro) bw.Write(r);
    bw.Write((int)Data.GeneralInfo.DefaultWindowWidth); bw.Write((int)Data.GeneralInfo.DefaultWindowHeight);
}
// ---------- rooms ----------
// room: i32 name, u32 w, h, speed, i32 persistent, u32 bg color, i32 drawBg, i32 creationCode
//   8 x view: i32 enabled, vx, vy, vw, vh, px, py, pw, ph, bx, by, sx, sy, followObj
//   u32 nInst; each: i32 obj, x, y, id, creation, f32 sx, sy, u32 color, f32 rot, f32 imgspeed, i32 imgindex, i32 precreate, i32 layerDepth
//   u32 nLayers; each: i32 name, u32 id, i32 type, i32 depth, f32 xoff, yoff, hspeed, vspeed, i32 visible, then type-specific
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "rooms.bin"))))
{
    bw.Write((uint)Data.Rooms.Count);
    int layerTypes = 0;
    foreach (var r in Data.Rooms)
    {
        bw.Write(SI(r.Name)); bw.Write(r.Width); bw.Write(r.Height); bw.Write(r.Speed); bw.Write(r.Persistent ? 1 : 0);
        bw.Write(r.BackgroundColor); bw.Write(r.DrawBackgroundColor ? 1 : 0); bw.Write(CI(r.CreationCodeId));
        for (int v = 0; v < 8; v++)
        {
            if (v < r.Views.Count)
            {
                var vw = r.Views[v];
                bw.Write(vw.Enabled ? 1 : 0); bw.Write(vw.ViewX); bw.Write(vw.ViewY); bw.Write(vw.ViewWidth); bw.Write(vw.ViewHeight);
                bw.Write(vw.PortX); bw.Write(vw.PortY); bw.Write(vw.PortWidth); bw.Write(vw.PortHeight);
                bw.Write((int)vw.BorderX); bw.Write((int)vw.BorderY); bw.Write(vw.SpeedX); bw.Write(vw.SpeedY); bw.Write(OI(vw.ObjectId));
            }
            else for (int k = 0; k < 14; k++) bw.Write(0);
        }
        // instance depth comes from the layer that owns the instance
        var depthById = new Dictionary<uint, int>();
        foreach (var l in r.Layers)
            if (l.InstancesData != null)
                foreach (var inst in l.InstancesData.Instances) depthById[inst.InstanceID] = l.LayerDepth;
        bw.Write((uint)r.GameObjects.Count);
        foreach (var g in r.GameObjects)
        {
            bw.Write(OI(g.ObjectDefinition)); bw.Write(g.X); bw.Write(g.Y); bw.Write((int)g.InstanceID); bw.Write(CI(g.CreationCode));
            bw.Write(g.ScaleX); bw.Write(g.ScaleY); bw.Write(g.Color); bw.Write(g.Rotation); bw.Write(g.ImageSpeed); bw.Write(g.ImageIndex);
            bw.Write(CI(g.PreCreateCode)); bw.Write(depthById.TryGetValue(g.InstanceID, out int dd) ? dd : int.MinValue);
        }
        bw.Write((uint)r.Layers.Count);
        foreach (var l in r.Layers)
        {
            bw.Write(SI(l.LayerName)); bw.Write(l.LayerId); bw.Write((int)l.LayerType); bw.Write(l.LayerDepth);
            bw.Write(l.XOffset); bw.Write(l.YOffset); bw.Write(l.HSpeed); bw.Write(l.VSpeed); bw.Write(l.IsVisible ? 1 : 0);
            layerTypes |= 1 << (int)l.LayerType;
            if (l.LayerType == UndertaleRoom.LayerType.Background && l.BackgroundData != null)
            {
                var bd = l.BackgroundData;
                bw.Write(SPI(bd.Sprite)); bw.Write(bd.TiledHorizontally ? 1 : 0); bw.Write(bd.TiledVertically ? 1 : 0); bw.Write(bd.Stretch ? 1 : 0); bw.Write(bd.Color); bw.Write(bd.Foreground ? 1 : 0);
            }
            else if (l.LayerType == UndertaleRoom.LayerType.Tiles && l.TilesData != null)
            {
                var td = l.TilesData;
                bw.Write(BI(td.Background)); bw.Write((int)td.TilesX); bw.Write((int)td.TilesY);
                for (int ty = 0; ty < td.TilesY; ty++) for (int tx = 0; tx < td.TilesX; tx++) bw.Write(td.TileData[ty][tx]);
            }
        }
    }
    report.AppendLine("layer type bitmask used: 0x" + layerTypes.ToString("X"));
}
// ---------- report ----------
report.AppendLine("== instruction forms (count):");
foreach (var kv in hist.OrderByDescending(kv => kv.Value)) report.AppendLine($"{kv.Value,8}  {kv.Key}");
File.WriteAllText(Path.Combine(outDir, "pack_code_report.txt"), report.ToString());
// the game's own text table lives next to data.win; the engine reads it through ini_open("language.ini")
{
    string lang = Path.Combine(Path.GetDirectoryName(FilePath), "language.ini");
    if (File.Exists(lang)) File.Copy(lang, Path.Combine(outDir, "language.ini"), true);
}
