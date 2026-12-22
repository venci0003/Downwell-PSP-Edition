// DumpShaders.csx - read-only: lists every shader in the user's own data.win with its type and GLSL sources.
// Run:  UndertaleModCli load Downwell\data.win -s tools\DumpShaders.csx   (stdin closed). Writes dump\shaders.txt
using System;
using System.IO;
using System.Linq;
using System.Text;

EnsureDataLoaded();
var sb = new StringBuilder();
for (int i = 0; i < Data.Shaders.Count; i++)
{
    var s = Data.Shaders[i];
    sb.AppendLine("=== shader " + i + " : " + s.Name.Content + "  type=" + s.Type);
    sb.AppendLine("--- vertex (GLSL ES)");
    sb.AppendLine(s.GLSL_ES_Vertex?.Content ?? "");
    sb.AppendLine("--- fragment (GLSL ES)");
    sb.AppendLine(s.GLSL_ES_Fragment?.Content ?? "");
    sb.AppendLine();
}
File.WriteAllText(@"d:\Git Repos\Downwell PSP Port\dump\shaders.txt", sb.ToString());
Console.WriteLine("shaders: " + Data.Shaders.Count);
