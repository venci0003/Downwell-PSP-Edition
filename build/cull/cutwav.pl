# cutwav.pl in.wav out.wav seconds fade_seconds : first N seconds of a 16-bit PCM WAV with a linear fade-out
use strict; use warnings;
my ($in, $out, $sec, $fade) = @ARGV;
open(my $fh, '<:raw', $in) or die; local $/; my $b = <$fh>; close $fh;
my ($ch, $rate, $bits); my $p = 12; my ($dpos, $dlen);
while ($p + 8 <= length $b) { my ($id, $sz) = unpack('a4 V', substr($b, $p, 8));
  if ($id eq 'fmt ') { ($ch, $rate, undef, undef, $bits) = unpack('x2 v V V v v', substr($b, $p + 8, 16)); }
  if ($id eq 'data') { $dpos = $p + 8; $dlen = $sz; last; } $p += 8 + $sz + ($sz & 1); }
die "need 16-bit PCM" unless $bits == 16;
my $frames = int($rate * $sec); $frames = int($dlen / (2 * $ch)) if $frames * 2 * $ch > $dlen;
my @s = unpack('s*', substr($b, $dpos, $frames * 2 * $ch));
my $ff = int($rate * $fade);
for my $f (0 .. $frames - 1) { next if $f < $frames - $ff; my $g = ($frames - 1 - $f) / $ff; for my $c (0 .. $ch - 1) { $s[$f * $ch + $c] = int($s[$f * $ch + $c] * $g); } }
my $data = pack('s*', @s);
open(my $o, '>:raw', $out) or die;
print $o pack('a4 V a4 a4 V v v V V v v a4 V', 'RIFF', 36 + length $data, 'WAVE', 'fmt ', 16, 1, $ch, $rate, $rate * $ch * 2, $ch * 2, 16, 'data', length $data), $data;
close $o; printf "%s: %d frames, %d channels, %d Hz\n", $out, $frames, $ch, $rate;
