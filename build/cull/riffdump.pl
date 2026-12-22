use strict; use warnings;
my $f = shift; open(my $fh, "<:raw", $f) or die; local $/; my $buf = <$fh>; close $fh;
printf "file %d bytes\n", length $buf;
my $p = 12;
while ($p + 8 <= length($buf)) {
  my ($id, $sz) = unpack("a4 V", substr($buf, $p, 8));
  printf "chunk '%s' at %d size %d\n", $id, $p, $sz;
  my $body = substr($buf, $p+8, $sz);
  if ($id eq 'fact') { my @v = unpack("V*", $body); print "   fact: @v\n"; }
  if ($id eq 'fmt ') { my @v = unpack("v v V V v v v v*", $body); print "   fmt: tag=$v[0] ch=$v[1] rate=$v[2] avg=$v[3] block=$v[4] bits=$v[5] cb=$v[6] extra=@v[7..$#v]\n"; }
  if ($id eq 'smpl') {
    my @h = unpack("V9", $body); print "   smpl header: manufacturer=$h[0] product=$h[1] period=$h[2] unity=$h[3] pitchfrac=$h[4] smpte=$h[5] smpteoff=$h[6] nloops=$h[7] samplerdata=$h[8]\n";
    my $n = $h[7]; for my $i (0..$n-1) { my @l = unpack("V6", substr($body, 36 + 24*$i, 24)); print "   loop $i: id=$l[0] type=$l[1] start=$l[2] end=$l[3] fraction=$l[4] playcount=$l[5]\n"; }
  }
  $p += 8 + $sz + ($sz & 1);
}
printf "ends at %d (file %d)\n", $p, length $buf;
