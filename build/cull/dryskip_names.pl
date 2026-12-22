use strict;
# usage: dryskip_names.pl <ev:code|fn:script> ...   prints the variable names written by those entries and everything they call (for DW_HASHSKIP)
my (%W,%C,@names,%isEntry);
open(my $h,'<','build/cull/varuse.txt') or die;
while(<$h>){ chomp; next unless /^VU (\S+)\tR(.*)\tW(.*)\tC(.*)\tS/; my($n,$w,$c)=($1,$3,$4); next if $n=~/^gml_GlobalScript_/; $isEntry{$n}=1; $W{$n}=[split ' ',$w]; $C{$n}=[split ' ',$c]; }
close $h;
my @st=map{ /^ev:(.*)$/ ? $1 : /^fn:(.*)$/ ? "gml_Script_$1" : $_ } @ARGV; my %seen;
while(@st){ my $n=shift @st; next if $seen{$n}++; next unless $isEntry{$n}; push @st, grep{$isEntry{$_}} @{$C{$n}}; }
my %nm; for my $n(keys %seen){ for my $v(@{$W{$n}||[]}){ my($x,$sc)=split /@/,$v; next if $sc<-1 && $sc!=-5; next if $sc>=0; $nm{$x}=1; } }
print join(',', sort keys %nm), "\n";
