use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found: ".substr($old,0,60) if $i<0; die "ambiguous: ".substr($old,0,60) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
my $f='tools/makesnd0.c';
patch($f,'// usage: makesnd0 <in.ogg> <out.wav> [seconds=30] [fade seconds=2] [normalise to this fraction of full scale=0.9, 0 = off]',
 '// usage: makesnd0 <in.ogg> <out.wav> [seconds=30] [fade seconds=2] [normalise to this fraction of full scale=0.9, 0 = off] [start at this second=0] [fade-in seconds=0]');
patch($f,'    int want = (int)(secs * rate); if (want > frames) want = frames;',
 '    int skip = argc > 6 ? (int)(atof(argv[6]) * rate) : 0; if (skip < 0 || skip >= frames) skip = 0;        // the track opens with several seconds of silence and a slow fade-in: start later so the menu music is audible at once\n    double fadeIn = argc > 7 ? atof(argv[7]) : 0.0; int fadeInN = (int)(fadeIn * rate);\n    pcm += (size_t)skip * ch; frames -= skip;\n    int want = (int)(secs * rate); if (want > frames) want = frames;');
patch($f,'        double g = gain; if (i >= want - fadeN)','        double g = gain; if (i < fadeInN) g *= (double)i / fadeInN; if (i >= want - fadeN)');
