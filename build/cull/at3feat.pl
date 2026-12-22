# at3feat.pl <file.at3> : per-frame features of the first sound unit of an ATRAC3 RIFF (block 192 = LP4 joint stereo / 384 = LP2):
# unit id, coded QMF bands, gain-control points, tonal component count (the fields that come before the VLC-coded spectrum).
use strict; use warnings;
my $f = shift; open(my $fh, "<:raw", $f) or die; local $/; my $data = <$fh>; close $fh;
my ($p, $blk, $dstart, $dsize) = (12, 0, 0, 0);
while ($p + 8 <= length($data)) { my ($id, $sz) = unpack("a4 V", substr($data, $p, 8));
  if ($id eq 'fmt ') { $blk = unpack("v", substr($data, $p + 8 + 12, 2)); }
  if ($id eq 'data') { $dstart = $p + 8; $dsize = $sz; last; }
  $p += 8 + $sz + ($sz & 1); }
my $nfr = int($dsize / $blk); my (%bands, %gp, %tc); my ($badid, $maxgp) = (0, 0);
for my $fr (0 .. $nfr - 1) {
  my $buf = substr($data, $dstart + $fr * $blk, $blk); my $pos = 0;
  my $get = sub { my $n = shift; my $v = 0; for (1 .. $n) { my $byte = ord(substr($buf, $pos >> 3, 1)); $v = ($v << 1) | (($byte >> (7 - ($pos & 7))) & 1); $pos++ } $v };
  my $id = $get->(6); if ($id != 0x28) { $badid++; next }
  my $nb = $get->(2); $bands{$nb + 1}++;
  my $pts = 0; for my $i (0 .. $nb) { my $n = $get->(3); $pts += $n; for (1 .. $n) { $get->(4); $get->(5) } }
  $gp{$pts}++; $maxgp = $pts if $pts > $maxgp;
  my $tcnt = $get->(5); $tc{$tcnt}++;
}
printf "%s: %d frames of %d bytes; unit-0 id errors %d\n", $f, $nfr, $blk, $badid;
print "  coded QMF bands: ", join(" ", map { "$_=$bands{$_}" } sort { $a <=> $b } keys %bands), "\n";
print "  gain-control points per frame (unit 0): ", join(" ", map { "$_=$gp{$_}" } sort { $a <=> $b } keys %gp), "\n";
print "  tonal components per frame (unit 0): ", join(" ", map { "$_=$tc{$_}" } sort { $a <=> $b } keys %tc), "\n";
