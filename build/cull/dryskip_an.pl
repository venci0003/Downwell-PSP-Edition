use strict;
# For each Draw event: can it be skipped on dry frames? i.e. no variable it (and the scripts it calls) writes is read by anything that still runs.
my (%R,%W,%C,@names,%par);
open(my $h,'<','build/cull/varuse.txt') or die;
my %first;
while(<$h>){ chomp;
  if(/^VO (\S+)\t(\S+)$/){ $par{$1}=$2 eq '-'?undef:$2; next }
  next unless /^VU (\S+)\tR(.*)\tW(.*)\tC(.*)\tS(.*)$/; my($n,$r,$w,$c,$sq)=($1,$2,$3,$4,$5); unless($n=~/^gml_GlobalScript_/){ for my $t(split " ",$sq){ my($k,$v)=split /:/,$t,2; $first{$n}{$v}//=$k; } } next if $n=~/^gml_GlobalScript_/; push @names,$n;
  $R{$n}=[split ' ',$r]; $W{$n}=[split ' ',$w]; $C{$n}=[split ' ',$c]; }
close $h;
my %isEntry=map{$_=>1}@names;
my %kids; for my $o(keys %par){ $kids{$par{$o}}{$o}=1 if defined $par{$o}; }
sub related { my $o=shift; my %s=($o=>1); my $p=$par{$o}; while(defined $p){ $s{$p}=1; $p=$par{$p}; } my @st=($o); while(@st){ my $x=shift @st; for my $k(keys %{$kids{$x}||{}}){ next if $s{$k}++; push @st,$k; } } return %s; }
sub closure { my @st=@_; my %seen; while(@st){ my $n=shift @st; next if $seen{$n}++; for my $c(@{$C{$n}||[]}){ push @st,$c if $isEntry{$c}; } } return %seen; }
sub evobj { my $n=shift; return $1 if $n=~/^gml_Object_(.+?)_(?:Create|Destroy|Alarm|Step|Other|Collision|KeyPress|KeyRelease|Draw|PreCreate|CleanUp|Mouse|Gesture)_\d+$/; return undef }
# for every entry: set of objects whose NON-Draw events reach it
my %reach; for my $n(@names){ my $o=evobj($n); next unless defined $o; next if $n=~/_Draw_\d+$/; my %c=closure($n); $reach{$_}{$o}=1 for keys %c; }
my %anyDrawCaller; # scripts reachable from Draw events only
my $okcalls=qr/^(draw_|string|round|floor|ceil|abs|sign|min|max|sprite_get|font_|gml_Script___view_get|gml_Script_draw|camera_|view_|surface_(exists|get)|display_|window_|power|sqr|lengthdir|point_|degtorad|radtodeg|clamp|real|chr|ord|array|is_|method|gpu_|gml_Script_draw_set_blend_mode|shader_|merge_colour|make_colour|make_color|merge_color|irandom|random|sin|cos|tan|sqrt|get_timer|date_|instance_exists|instance_number|object_|place_|collision_|position_meeting|lerp|ds_|variable_|room_|layer_|tilemap|tile_|sound|audio_is|keyboard_|gamepad_|os_|steam_|mouse_|scr[A-Z]\w*$)/;
my @out;
for my $e(grep{/_Draw_\d+$/}@names){
  my $o=evobj($e); my %rel=related($o); my %cl=closure($e);
  my (%wr); for my $n(keys %cl){ for my $v(@{$W{$n}}){ my($nm,$sc)=split /@/,$v; next if $sc<-1 && $sc!=-5; next if $sc>=0 && $sc<100000 && $n!~/x/ && 0; $wr{$nm}{$sc}=1; } }
  my %esc;
  for my $n(@names){
    next if $cl{$n} && !($reach{$n});            # draw-phase only code
    next if $n eq $e;
    my $ro=evobj($n);
    for my $v(@{$R{$n}}){ my($nm,$sc)=split /@/,$v; next unless $wr{$nm}; next if (($first{$n}{$v}//"r") eq "w");
      my $isDrawEv = $n=~/_Draw_\d+$/;
      if($sc==-5){ if($wr{$nm}{-5}){ $esc{"$nm\@-5 <- $n"}=1 } }
      elsif($sc==-1){ next unless $wr{$nm}{-1};
         if(defined $ro){ next unless $rel{$ro}; $esc{"$nm <- $n"}=1 }
         else { my @ob=keys %{$reach{$n}||{}}; my $hit=grep{$rel{$_}}@ob; $esc{"$nm <- script $n"}=1 if $hit || !@ob; }
      }
      elsif($sc>=0 || $sc==-2){ $esc{"$nm\@$sc (explicit) <- $n"}=1 }
    }
  }
  my %calls; for my $n(keys %cl){ for my $c(@{$C{$n}}){ $calls{$c}=1 unless $c=~$okcalls || $isEntry{$c}; } }
  push @out, [$e, scalar(keys %esc), [sort keys %esc], [sort keys %calls], [sort keys %cl]];
}
for my $r(sort{$a->[1]<=>$b->[1] || $a->[0] cmp $b->[0]}@out){
  my($e,$n,$esc,$calls,$cl)=@$r;
  my @e=@$esc; my $shown=join(' | ', @e[0..($#e>5?5:$#e)]);
  printf "%-52s esc=%-3d calls?=%s %s\n", $e,$n,join(',',@$calls), $shown;
}
