use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/world.c','    if (dw_trophy_on && dw_trophy_hook_code(code)) dw_trophy_after_event(i, code);','    if (code == dw_trophy_rec_code) dw_trophy_after_event(i, code);');
patch('psp/engine/world.c','int dw_trophy_hook_code(int code); void dw_trophy_after_event(Inst *i, int code); void dw_trophy_room_start(void);','extern int dw_trophy_rec_code; void dw_trophy_after_event(Inst *i, int code); void dw_trophy_room_start(void);      // trophy.c (rec_code: the RecordMenu Create entry once trophy.c has looked everything up, else -1)');
patch('psp/engine/trophy.c','    cRecCode = find_code("gml_Object_RecordMenu_Create_0");','    cRecCode = find_code("gml_Object_RecordMenu_Create_0");');
patch('psp/engine/trophy.c','    if (kUnl < 0 || kNot < 0 || kSave < 0 || oTrophy < 0 || cDrawScript < 0) kUnl = -1;      // not this game\'s pack: nothing to do','    if (kUnl < 0 || kNot < 0 || kSave < 0 || oTrophy < 0 || cDrawScript < 0) kUnl = -1;      // not this game\'s pack: nothing to do
    else if (dw_trophy_on) dw_trophy_rec_code = cRecCode;');
patch('psp/engine/trophy.c','static int started = 0;','static int started = 0;
extern int dw_trophy_on; int dw_trophy_rec_code = -1;');
patch('psp/engine/trophy.c','int dw_trophy_hook_code(int code) { lookup(); return kUnl >= 0 && code == cRecCode; }
','');
