use strict;
# usage: varuse_an.pl <root entry name regex> ; reads build/cull/varuse.txt
my %R; my %W; my %C; my @names;
open(my $h,'<','build/cull/varuse.txt') or die;
while(<$h>){ chomp; next unless /^VU (\S+)\tR(.*)\tW(.*)\tC(.*)$/; my($n,$r,$w,$c)=($1,$2,$3,$4); push @names,$n;
  $R{$n}=[split ' ',$r]; $W{$n}=[split ' ',$w]; $C{$n}=[split ' ',$c]; }
close $h;
@names = grep { !/^gml_GlobalScript_/ } @names;
my %isEntry=map{$_=>1}@names;
sub closure { my @st=@_; my %seen; while(@st){ my $n=shift @st; next if $seen{$n}++; for my $c(@{$C{$n}||[]}){ push @st,$c if $isEntry{$c}; } } return %seen; }
my $re=$ARGV[0] // 'objControlerN_Draw_0$';
my @roots=grep{/$re/}@names;
my %drawRoot=map{$_=>1} grep{/_Draw_\d+$/}@names;
# non-draw closure: every entry that is not a Draw event, and what they call
my @nd=grep{!/_Draw_\d+$/ && !/^gml_Script_/}@names;     # object events (non-draw)
my %ndc=closure(@nd);
# also scripts never called from anything (e.g. called via method values) count as possibly callable from anywhere: treat all non-closure scripts called through 'method' conservatively later
my %rc=closure(@roots);
print "roots: @roots\nclosure (", scalar(keys %rc), "): ", join(' ', sort keys %rc), "\n";
my %shared=map{$_=>1} grep{$ndc{$_}} keys %rc;
print "scripts also reachable from non-Draw events: ", join(' ', sort keys %shared), "\n";
# variables written by the closure
my %wr; for my $n(keys %rc){ for my $v(@{$W{$n}}){ $wr{$v}{$n}=1; } }
# readers outside the closure (or in shared scripts)
my %readers;
for my $n(@names){ next unless $ndc{$n}; next if $rc{$n} && !$shared{$n}; for my $v(@{$R{$n}}){ my($nm)=split /@/,$v; $readers{$nm}{$n}=1 if 1; } }
for my $v(sort keys %wr){ my($nm,$sc)=split /@/,$v; my @rd=sort keys %{$readers{$nm}||{}}; printf "%-28s written by %-3d entries; read OUTSIDE by %d: %s\n",$v,scalar(keys %{$wr{$v}}),scalar(@rd),join(',',@rd[0..($#rd>7?7:$#rd)]); }
