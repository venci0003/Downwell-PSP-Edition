undef $/;
my $f = "psp/downwell/main.c"; open(my $in, "<", $f) or die; my $s = <$in>; close $in;
$s =~ s/#include <psprtc.h>\n/#include <psprtc.h>\n#include <pspdisplay.h>\n/ or die "inc";
$s =~ s/(    freopen\("dw_err.txt", "w", stderr\);\n)/    int freeze_at = 0;         \/\/ freeze.cfg (test aid): stop stepping the game after this frame so a window screenshot shows exactly that picture\n    { FILE *ff = fopen("freeze.cfg", "r"); if (ff) { if (fscanf(ff, "%d", &freeze_at) != 1) freeze_at = 0; fclose(ff); } }\n$1/ or die "fz1";
$s =~ s/(    for \(int fr = 1;; fr\+\+\) \{\n)/$1        if (freeze_at > 0 && fr > freeze_at) { sceDisplayWaitVblankStart(); continue; }\n/ or die "fz2";
open(my $out, ">", $f) or die; print $out $s; close $out;
