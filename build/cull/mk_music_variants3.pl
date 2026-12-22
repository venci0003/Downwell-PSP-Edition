#!/usr/bin/perl
# usage: mk_music_variants3.pl <template SM64 .AT3> <audio source .AT3 (atracdenc data)> <out> <frames> <mode sm64|ours>
# Takes the first <frames> frames (192 bytes each) of the source's data chunk, puts them into the template's container and sets the numbers
# either with SM64's relationships (fact1=(F-7)*1024, loop 2048..(F-17)*1024-1, fact2=F*1024+1823) or ours (fact1=F*1024, loop end=fact1-2049, fact2=F*1024-8).
use strict; use warnings;
my ($tpl, $src, $out, $F, $mode) = @ARGV;
sub slurp { my $f = shift; open my $h, '<:raw', $f or die "$f: $!"; local $/; my $b = <$h>; close $h; $b }
my $t = slurp($tpl); my $s = slurp($src);
# find chunks
sub chunks { my $b = shift; my %c; my $p = 12; while ($p + 8 <= length $b) { my ($id, $sz) = unpack('a4 V', substr($b, $p, 8)); push @{$c{$id}}, [$p, $sz]; $p += 8 + $sz + ($sz & 1); } \%c }
my $tc = chunks($t); my $sc = chunks($s);
my ($dp, $dsz) = @{$sc->{data}[0]};
my $frames_avail = $dsz / 192; die "source has only $frames_avail frames" if $F > $frames_avail;
my $data = substr($s, $dp + 8, $F * 192);
my ($f1, $le, $f2);
if ($mode eq 'sm64') { $f1 = ($F - 7) * 1024; $le = ($F - 17) * 1024 - 1; $f2 = $F * 1024 + 1823; }
else                 { $f1 = $F * 1024;       $le = $f1 - 2049;           $f2 = $F * 1024 - 8; }
my $hdr = substr($t, 0, $tc->{data}[0][0]);                       # RIFF header, fmt, fact, smpl, up to the data chunk header
my $o = $hdr . pack('a4 V', 'data', length $data) . $data . pack('a4 V V', 'fact', 4, $f2);
# patch the template's numbers
my ($fp) = @{$tc->{fact}[0]}; substr($o, $fp + 8, 8) = pack('V V', $f1, 2048);
my ($sp) = @{$tc->{smpl}[0]}; substr($o, $sp + 8 + 36 + 8, 8) = pack('V V', 2048, $le);   # loop 0: start, end (after id, type)
substr($o, 4, 4) = pack('V', length($o) - 8);
open my $w, '>:raw', $out or die; print $w $o; close $w;
printf "%s: %d frames, %d bytes, fact1 %d, loop 2048..%d, fact2 %d\n", $out, $F, length $o, $f1, $le, $f2;
