use strict; use warnings;
for my $f (@ARGV) {
  open(my $fh, "<:raw", $f) or die; my $hdr; read($fh, $hdr, 40);
  my ($magic, $ver, @off) = unpack("a4 V V8", $hdr);
  my $len = $off[1] - $off[0];
  seek($fh, $off[0], 0); my $sfo; read($fh, $sfo, $len); close $fh;
  my ($m, $v, $kt, $dt, $n) = unpack("a4 V V V V", $sfo);
  print "== $f: SFO $len bytes, version ", sprintf("0x%x", $v), ", $n entries\n";
  for my $i (0..$n-1) {
    my ($ko, $fmt, $dl, $dm, $do) = unpack("v v V V V", substr($sfo, 20 + 16*$i, 16));
    my $key = unpack("Z*", substr($sfo, $kt + $ko));
    my $val = substr($sfo, $dt + $do, $dl);
    my $s = $fmt == 0x0404 ? sprintf("%d (0x%x)", unpack("V", $val), unpack("V", $val)) : ($fmt == 0x0004 ? unpack("Z*", $val) : (unpack("Z*", $val)));
    if ($fmt == 0x0004 && $key eq 'PSP_SYSTEM_VER') { $s = unpack("Z*", $val); }
    printf "  %-18s fmt=%04x len=%-3d max=%-3d : %s\n", $key, $fmt, $dl, $dm, $s;
  }
}
