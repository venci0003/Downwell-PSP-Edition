// PackGfx.csx - UndertaleModCli script. Converts the texture pages of the user's own data.win into
// PSP-friendly 8bpp paletted 512x512 pages plus item/sprite tables.
// Run:  UndertaleModCli load <path>\data.win -s tools\PackGfx.csx   (stdin closed)
// Output: pack\  (generated from the user's own game files; not redistributable)
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Security.Cryptography;
using System.Collections.Generic;
using ImageMagick;
using UndertaleModLib.Util;

EnsureDataLoaded();

const int PAGE = 512;      // PSP GU max texture size
const int PAD = 1;         // gutter between packed tiles
const int TILE_MAX = PAGE / 2 - PAD;  // images bigger than this are split into tiles (255 so two tiles+gutter fit a page row)

string outDir = @"d:\Git Repos\Downwell PSP Port\pack";
Directory.CreateDirectory(outDir);
Directory.CreateDirectory(Path.Combine(outDir, "preview"));
var report = new StringBuilder();

// ---- 1. Load embedded texture pages as RGBA ----
var pages = new List<(byte[] px, int w, int h)>();
using (TextureWorker worker = new())
{
    foreach (var et in Data.EmbeddedTextures)
    {
        MagickImage img = worker.GetEmbeddedTexture(et);
        pages.Add((img.ToByteArray(MagickFormat.Rgba), (int)img.Width, (int)img.Height));
    }
}
var pageIndex = new Dictionary<UndertaleEmbeddedTexture, int>();
for (int i = 0; i < Data.EmbeddedTextures.Count; i++) pageIndex[Data.EmbeddedTextures[i]] = i;

// ---- 2. Extract every texture page item, dedupe identical contents ----
int N = Data.TexturePageItems.Count;
var itemContent = new int[N];                       // item -> unique content id
var uniq = new List<(int w, int h, byte[] rgba)>(); // unique contents
var hashToUniq = new Dictionary<string, int>();
using (var sha = SHA1.Create())
{
    for (int i = 0; i < N; i++)
    {
        var it = Data.TexturePageItems[i];
        int w = it.SourceWidth, h = it.SourceHeight;
        var pg = pages[pageIndex[it.TexturePage]];
        byte[] rgba = new byte[w * h * 4];
        for (int y = 0; y < h; y++)
            Buffer.BlockCopy(pg.px, ((it.SourceY + y) * pg.w + it.SourceX) * 4, rgba, y * w * 4, w * 4);
        string key = w + "x" + h + ":" + Convert.ToBase64String(sha.ComputeHash(rgba));
        if (!hashToUniq.TryGetValue(key, out int u)) { u = uniq.Count; uniq.Add((w, h, rgba)); hashToUniq[key] = u; }
        itemContent[i] = u;
    }
}
long totalPx = 0, uniqPx = 0;
for (int i = 0; i < N; i++) totalPx += Data.TexturePageItems[i].SourceWidth * Data.TexturePageItems[i].SourceHeight;
foreach (var u in uniq) uniqPx += u.w * u.h;
report.AppendLine($"items={N} unique contents={uniq.Count}; pixels {totalPx} -> {uniqPx} after dedupe");

// ---- 3. Global 256-entry palette: index 0 = fully transparent, 1..255 = most frequent visible colors ----
var counts = new Dictionary<uint, long>();
foreach (var u in uniq)
    for (int o = 0; o < u.rgba.Length; o += 4)
    {
        if (u.rgba[o + 3] == 0) continue;
        uint c = (uint)(u.rgba[o] << 24 | u.rgba[o + 1] << 16 | u.rgba[o + 2] << 8 | u.rgba[o + 3]);
        counts.TryGetValue(c, out long n); counts[c] = n + 1;
    }
var palColors = new uint[256];
palColors[0] = 0;
int pi = 1;
foreach (var kv in counts.OrderByDescending(kv => kv.Value).Take(255)) palColors[pi++] = kv.Key;
var palMap = new Dictionary<uint, byte>();
for (int i = 1; i < pi; i++) palMap[palColors[i]] = (byte)i;
report.AppendLine($"visible distinct colors={counts.Count}; palette entries used={pi}");

byte Quantize(uint c, ref long inexact)
{
    if (palMap.TryGetValue(c, out byte idx)) return idx;
    inexact++;
    int r = (int)(c >> 24) & 255, g = (int)(c >> 16) & 255, b = (int)(c >> 8) & 255, a = (int)c & 255;
    long best = long.MaxValue; byte bi = 1;
    for (int i = 1; i < pi; i++)
    {
        uint p = palColors[i];
        int dr = r - (int)((p >> 24) & 255), dg = g - (int)((p >> 16) & 255), db = b - (int)((p >> 8) & 255), da = a - (int)(p & 255);
        long d = dr * dr + dg * dg + db * db + 2L * da * da;
        if (d < best) { best = d; bi = (byte)i; }
    }
    palMap[c] = bi; // cache
    return bi;
}

// ---- 4. Quantize contents, cut into tiles, shelf-pack into pages ----
long inexactPx = 0, visiblePx = 0;
var idxData = new List<byte[]>();
foreach (var u in uniq)
{
    byte[] ix = new byte[u.w * u.h];
    for (int p = 0; p < ix.Length; p++)
    {
        int o = p * 4;
        if (u.rgba[o + 3] == 0) { ix[p] = 0; continue; }
        visiblePx++;
        ix[p] = Quantize((uint)(u.rgba[o] << 24 | u.rgba[o + 1] << 16 | u.rgba[o + 2] << 8 | u.rgba[o + 3]), ref inexactPx);
    }
    idxData.Add(ix);
}
report.AppendLine($"visible px={visiblePx}; remapped to nearest palette color={inexactPx} ({100.0 * inexactPx / Math.Max(1, visiblePx):F3}%)");

var tiles = new List<(int content, int sx, int sy, int w, int h)>();
var contentTiles = new List<(int first, int count)>();
for (int c = 0; c < uniq.Count; c++)
{
    int first = tiles.Count;
    for (int ty = 0; ty < uniq[c].h; ty += TILE_MAX)
        for (int tx = 0; tx < uniq[c].w; tx += TILE_MAX)
            tiles.Add((c, tx, ty, Math.Min(TILE_MAX, uniq[c].w - tx), Math.Min(TILE_MAX, uniq[c].h - ty)));
    contentTiles.Add((first, tiles.Count - first));
}
var order = Enumerable.Range(0, tiles.Count).OrderByDescending(t => tiles[t].h).ThenByDescending(t => tiles[t].w).ToList();
var place = new (int page, int x, int y)[tiles.Count];
var pageBufs = new List<byte[]>();
int curPage = -1, shelfY = 0, shelfH = 0, cursorX = 0;
void NewPage() { pageBufs.Add(new byte[PAGE * PAGE]); curPage++; shelfY = 0; shelfH = 0; cursorX = 0; }
NewPage();
foreach (int t in order)
{
    var tl = tiles[t];
    int tw = tl.w + PAD, th = tl.h + PAD;
    if (cursorX + tw > PAGE) { shelfY += shelfH; shelfH = 0; cursorX = 0; }
    if (shelfY + th > PAGE) { NewPage(); }
    if (th > shelfH) shelfH = th;
    place[t] = (curPage, cursorX, shelfY);
    var src = idxData[tl.content];
    for (int y = 0; y < tl.h; y++)
        Buffer.BlockCopy(src, (tl.sy + y) * uniq[tl.content].w + tl.sx, pageBufs[curPage], (shelfY + y) * PAGE + cursorX, tl.w);
    cursorX += tw;
}
long usedPx = 0; foreach (var tl in tiles) usedPx += tl.w * tl.h;
report.AppendLine($"tiles={tiles.Count}; pages={pageBufs.Count} ({pageBufs.Count * PAGE * PAGE / 1024} KB at 8bpp); fill={100.0 * usedPx / (pageBufs.Count * PAGE * PAGE):F1}%");

// ---- 5. Write binary outputs ----
File.WriteAllBytes(Path.Combine(outDir, "gfx_pages.bin"), pageBufs.SelectMany(b => b).ToArray());
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "gfx_palette.bin"))))
    foreach (uint c in palColors) { bw.Write((byte)(c >> 24)); bw.Write((byte)(c >> 16)); bw.Write((byte)(c >> 8)); bw.Write((byte)c); }

// gfx_items.bin: u32 count; per item: u32 tileFirst, u16 tileCount, i16 tx, i16 ty, u16 tw, u16 th, u16 bw, u16 bh, u16 sw, u16 sh
// gfx_tiles.bin: u32 count; per tile: u8 page, u8 pad, u16 u, u16 v, u16 w, u16 h, u16 dx, u16 dy
// Item->tile mapping uses the content's tiles (tiles are shared between deduped items).
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "gfx_items.bin"))))
{
    bw.Write((uint)N);
    for (int i = 0; i < N; i++)
    {
        var it = Data.TexturePageItems[i];
        var ct = contentTiles[itemContent[i]];
        bw.Write((uint)ct.first); bw.Write((ushort)ct.count);
        bw.Write((short)it.TargetX); bw.Write((short)it.TargetY);
        bw.Write((ushort)it.TargetWidth); bw.Write((ushort)it.TargetHeight);
        bw.Write((ushort)it.BoundingWidth); bw.Write((ushort)it.BoundingHeight);
        bw.Write((ushort)it.SourceWidth); bw.Write((ushort)it.SourceHeight);
    }
}
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "gfx_tiles.bin"))))
{
    bw.Write((uint)tiles.Count);
    for (int t = 0; t < tiles.Count; t++)
    {
        bw.Write((byte)place[t].page); bw.Write((byte)0);
        bw.Write((ushort)place[t].x); bw.Write((ushort)place[t].y);
        bw.Write((ushort)tiles[t].w); bw.Write((ushort)tiles[t].h);
        bw.Write((ushort)tiles[t].sx); bw.Write((ushort)tiles[t].sy);
    }
}

// sprites.bin: u32 count; per sprite: u16 nameLen + name, u16 w, h, i16 originX, originY, i16 mL mR mT mB, u8 bboxMode, u8 sepMasks, u16 frames, then u32 item index per frame (0xFFFFFFFF if none)
var itemIndex = new Dictionary<UndertaleTexturePageItem, int>();
for (int i = 0; i < N; i++) itemIndex[Data.TexturePageItems[i]] = i;
using (var bw = new BinaryWriter(File.Create(Path.Combine(outDir, "sprites.bin"))))
{
    bw.Write((uint)Data.Sprites.Count);
    foreach (var s in Data.Sprites)
    {
        byte[] nm = Encoding.UTF8.GetBytes(s.Name.Content);
        bw.Write((ushort)nm.Length); bw.Write(nm);
        bw.Write((ushort)s.Width); bw.Write((ushort)s.Height);
        bw.Write((short)s.OriginX); bw.Write((short)s.OriginY);
        bw.Write((short)s.MarginLeft); bw.Write((short)s.MarginRight); bw.Write((short)s.MarginTop); bw.Write((short)s.MarginBottom);
        bw.Write((byte)s.BBoxMode); bw.Write((byte)s.SepMasks);
        bw.Write((ushort)s.Textures.Count);
        foreach (var te in s.Textures)
            bw.Write(te?.Texture != null ? (uint)itemIndex[te.Texture] : 0xFFFFFFFFu);
    }
}

// ---- 6. Preview PNGs (palette applied, flattened on magenta) ----
for (int p = 0; p < pageBufs.Count; p++)
{
    byte[] rgba = new byte[PAGE * PAGE * 4];
    for (int i = 0; i < PAGE * PAGE; i++)
    {
        uint c = palColors[pageBufs[p][i]];
        int a = (int)(c & 255);
        int r = (int)((c >> 24) & 255), g = (int)((c >> 16) & 255), b = (int)((c >> 8) & 255);
        rgba[i * 4 + 0] = (byte)((r * a + 255 * (255 - a)) / 255);
        rgba[i * 4 + 1] = (byte)((g * a + 0 * (255 - a)) / 255);
        rgba[i * 4 + 2] = (byte)((b * a + 255 * (255 - a)) / 255);
        rgba[i * 4 + 3] = 255;
    }
    var settings = new MagickReadSettings { Width = (uint)PAGE, Height = (uint)PAGE, Format = MagickFormat.Rgba, Depth = 8 };
    using var img = new MagickImage(rgba, settings);
    img.Write(Path.Combine(outDir, "preview", $"page{p:D2}.png"));
}
File.WriteAllText(Path.Combine(outDir, "pack_report.txt"), report.ToString());
