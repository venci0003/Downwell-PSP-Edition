use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,70) if $i<0; die "ambiguous in $f: ".substr($old,0,70) if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/test_linux.c','        if (sgFrame && sgFrame == f + 1)','        if (getenv("DW_CALLACH") && f + 1 == atoi(getenv("DW_CALLACH"))) {      // DW_CALLACH=frame: call the game\'s own steamAchGet(5) through the VM\'s function table, as GML code does
            for (uint32_t fi = 0; fi < G.nfunc; fi++) if (!strcmp(str_at(G.funcName[fi]), "steamAchGet") || !strcmp(str_at(G.funcName[fi]), "gml_Script_steamAchGet")) { Value a5 = v_real(5); Value r = vm_call_func((int)fi, globalInst, NULL, 1, &a5); v_free(r); printf("DW_CALLACH: called function %s (code %d, native %p)\n", str_at(G.funcName[fi]), G.func[fi].code, (void *)G.func[fi].native); break; }
        }
        if (sgFrame && sgFrame == f + 1)');
