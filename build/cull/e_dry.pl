undef $/;
sub edit { my ($f, $code) = @_; open(my $in, "<", $f) or die "$f"; my $s = <$in>; close $in; $code->(\$s); open(my $out, ">", $f) or die; print $out $s; close $out; }
sub sub1 { my ($s, $old, $new, $tag) = @_; my $n = () = $$s =~ /\Q$old\E/g; die "$tag: $n matches" unless $n == 1; $$s =~ s/\Q$old\E/$new/; }

edit("psp/engine/draw.c", sub { my $s = shift;
  sub1($s, "int dw_skip_level = 0;     // profiling aid: 2 = sprite draws return immediately\n",
    "int dw_skip_level = 0;     // profiling aid: 2 = sprite draws return immediately\nint dw_dry = 0;            // 1 while world_frame runs a frame whose picture is never shown (main.c catches up several game steps in one display frame): the Draw events still run, because a few of them change\n                           // game state, but every draw primitive returns at once and no GPU list is opened\n", "dry decl");
  sub1($s, "    if (dw_skip_level >= 2) return;\n    if (ctl_spr == -2)", "    if (dw_skip_level >= 2 || dw_dry) return;\n    if (ctl_spr == -2)", "draw_spr");
  sub1($s, "    if (cnt <= 0 || dw_skip_level >= 2) return 1;", "    if (cnt <= 0 || dw_skip_level >= 2 || dw_dry) return 1;", "span");
  sub1($s, "static void draw_text_at(real x, real y, const char *str, real sep, real maxw) {\n    const FontDef *f = cur_font(); if (!f) return;", "static void draw_text_at(real x, real y, const char *str, real sep, real maxw) {\n    if (dw_dry) return;\n    const FontDef *f = cur_font(); if (!f) return;", "text");
  sub1($s, "NF(draw_sprite_tiled) {\n    UNUSED; int spr = (int)A(0);", "NF(draw_sprite_tiled) {\n    UNUSED; if (dw_dry) return v_undef(); int spr = (int)A(0);", "tiled");
  sub1($s, "NF(draw_rectangle) {\n    UNUSED; real x1", "NF(draw_rectangle) {\n    UNUSED; if (dw_dry) return v_undef(); real x1", "rect");
  sub1($s, "NF(draw_circle) { UNUSED; gfx_circle(", "NF(draw_circle) { UNUSED; if (dw_dry) return v_undef(); gfx_circle(", "circle");
  sub1($s, "NF(draw_line) { UNUSED; gfx_line(", "NF(draw_line) { UNUSED; if (dw_dry) return v_undef(); gfx_line(", "line");
  sub1($s, "NF(draw_line_colour) { UNUSED; gfx_line(", "NF(draw_line_colour) { UNUSED; if (dw_dry) return v_undef(); gfx_line(", "linec");
  sub1($s, "static void draw_surf(int id, real x, real y, real xs, real ys, real rot, uint32_t col, real alpha) {\n    if (dw_dbg & 1) return;", "static void draw_surf(int id, real x, real y, real xs, real ys, real rot, uint32_t col, real alpha) {\n    if ((dw_dbg & 1) || dw_dry) return;", "surf");
  # draw_frame
  sub1($s, "    const RoomDef *rd = &G.room[W.room];\n    draw_cam_update();\n    gfx_frame_begin();\n    shade_frame_begin();\n    D.target = 0; gfx_target(0); default_state();\n    gfx_scissor(0, 0, 0, 0);\n    gfx_clear(0, 1.0);\n",
       "    const RoomDef *rd = &G.room[W.room];\n    const int dry = dw_dry;                                   // a frame that is never shown: the Draw events run, nothing is drawn and no GPU list is opened\n    draw_cam_update();\n    if (!dry) gfx_frame_begin();\n    shade_frame_begin();\n    D.target = 0; gfx_target(0); default_state();\n    if (!dry) { gfx_scissor(0, 0, 0, 0); gfx_clear(0, 1.0); }\n", "df1");
  sub1($s, "    gfx_scissor(px, py, pw, ph);\n    if (shade_rgb(0) != 0) gfx_rect(px, py, px + pw, py + ph, shade_rgb(0), 1.0, 0);",
       "    if (!dry) { gfx_scissor(px, py, pw, ph);\n    if (shade_rgb(0) != 0) gfx_rect(px, py, px + pw, py + ph, shade_rgb(0), 1.0, 0); }", "df2");
  sub1($s, "for (uint32_t k = 0; k < rd->nlayer && nl < 32; k++) if (rd->layer[k].type == 1", "for (uint32_t k = 0; k < rd->nlayer && nl < 32 && !dry; k++) if (rd->layer[k].type == 1", "df3");
  sub1($s, "        if (!tilesDone && i->depth < 100) { draw_tiles(c); tilesDone = 1; }", "        if (!tilesDone && i->depth < 100) { if (!dry) draw_tiles(c); tilesDone = 1; }", "df4");
  sub1($s, "    if (!tilesDone) draw_tiles(c);\n", "    if (!tilesDone && !dry) draw_tiles(c);\n", "df5");
  sub1($s, "    D.inGui = 1; default_state(); D.target = 0; gfx_target(0); gfx_scissor(0, 0, 0, 0);", "    D.inGui = 1; default_state(); D.target = 0; gfx_target(0); if (!dry) gfx_scissor(0, 0, 0, 0);", "df6");
  sub1($s, "    D.target = 0; gfx_target(0); gfx_scissor(0, 0, 0, 0);\n    gfx_frame_end();\n}", "    D.target = 0; gfx_target(0);\n    if (!dry) { gfx_scissor(0, 0, 0, 0); gfx_frame_end(); }\n}", "df7");
});
edit("psp/engine/dw.h", sub { my $s = shift;
  sub1($s, "void world_frame(int draw);\n", "void world_frame(int draw);             // draw: 0 = logic only, 1 = logic and a drawn frame, 2 = logic and the Draw events without drawing anything (dw_dry)\nextern int dw_dry;                     // draw.c: set by world_frame(2) while the Draw events run\n", "dw.h");
});
edit("psp/engine/world.c", sub { my $s = shift;
  sub1($s, "    if (draw) draw_frame();\n", "    if (draw == 2) { dw_dry = 1; draw_frame(); dw_dry = 0; } else if (draw) draw_frame();\n", "world");
});
edit("psp/engine/fast.c", sub { my $s = shift;
  sub1($s, "static int wall_draw0(Inst *i) {\n    dw_draw_self(i);", "static int wall_draw0(Inst *i) {\n    if (dw_dry) { dw_fast_hit[1]++; return 1; }          // nothing but drawing in this event\n    dw_draw_self(i);", "fast");
});
