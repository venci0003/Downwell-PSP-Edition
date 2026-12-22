use strict; use warnings;
my @names = qw(PARAM.SFO ICON0.PNG ICON1.PMF PIC0.PNG PIC1.PNG SND0.AT3 DATA.PSP DATA.PSAR);
for my $f (@ARGV) {
  open(my $fh, "<:raw", $f) or next;
  my $hdr; (read($fh, $hdr, 40) // 0) == 40 or next;
  my ($magic, $ver, @off) = unpack("a4 V V8", $hdr);
  next unless $magic eq "\0PBP";
  my $size = -s $f;
  push @off, $size;
  my @len = map { $off[$_+1] - $off[$_] } 0..7;
  printf "%s  (%d bytes)\n  sections:", $f, $size; printf " %s=%d", $names[$_], $len[$_] for 0..7; print "\n";
  if ($len[5] > 0) {
     seek($fh, $off[5], 0); my $buf = ''; read($fh, $buf, $len[5]);
     my ($riff, $rsz, $wave) = unpack("a4 V a4", substr($buf, 0, 12));
     printf "  SND0: %s riffsize=%d %s (file section %d)\n", $riff, $rsz, $wave, length($buf);
     my $p = 12;
     while ($p + 8 <= length($buf)) {
        my ($id, $sz) = unpack("a4 V", substr($buf, $p, 8));
        my $body = substr($buf, $p+8, $sz > 48 ? 48 : $sz);
        printf "    chunk '%s' size %d : %s\n", $id, $sz, join(" ", map { sprintf "%02x", $_ } unpack("C*", $id eq 'data' ? substr($body,0,8) : $body));
        $p += 8 + $sz + ($sz & 1);
     }
  }
}
