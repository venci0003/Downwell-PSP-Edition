use strict;
sub patch { my ($f,$old,$new)=@_; local $/; open(my $h,'<:raw',$f) or die; my $s=<$h>; close $h; my $i=index($s,$old); die "not found in $f: ".substr($old,0,60) if $i<0; die "ambiguous in $f" if index($s,$old,$i+1)>=0; substr($s,$i,length($old))=$new; open($h,'>:raw',$f) or die; print $h $s; close $h; }
patch('psp/engine/audio.c','        stream_fill(v);
        for (int i = 0; i < n; i++) {
            while (v->phase >= 1.0f) {
                v->phase -= 1.0f;
                v->s0[0] = v->s1[0]; v->s0[1] = v->s1[1];
                if (v->ended) { voice_free(v); break; }
                int r = next_frame(v, v->s1);
                if (r == 0) { v->ended = 1; }
                else if (r < 0) { v->phase = 1.0f; break; }        // underrun: hold the last sample
            }
            if (!v->active) break;
            float g = g0 + (g1 - g0) * (float)i / (float)n;
            float t = v->phase > 1.0f ? 1.0f : v->phase;
            acc[i * 2] += (v->s0[0] + (v->s1[0] - v->s0[0]) * t) * g;
            acc[i * 2 + 1] += (v->s0[1] + (v->s1[1] - v->s0[1]) * t) * g;
            v->phase += step;
        }',
'        stream_fill(v);
        // Per output sample this loop is the whole cost of the mixer (about a tenth of the CPU on a busy screen), so: no division (the gain ramp is one multiply and one add), a source frame is only fetched when the
        // phase has crossed one, and a mono sound (the two channels are always equal) is interpolated once and added to both sides.
        const float gd = (g1 - g0) * inv_n; const int mono = e->ch != 2;
        float ph = v->phase, s0l = v->s0[0], s0r = v->s0[1], s1l = v->s1[0], s1r = v->s1[1];
        for (int i = 0; i < n; i++) {
            if (ph >= 1.0f) {
                v->phase = ph; v->s1[0] = s1l; v->s1[1] = s1r;      // next_frame works on the voice
                while (v->phase >= 1.0f) {
                    v->phase -= 1.0f;
                    v->s0[0] = v->s1[0]; v->s0[1] = v->s1[1];
                    if (v->ended) { voice_free(v); break; }
                    int r = next_frame(v, v->s1);
                    if (r == 0) { v->ended = 1; }
                    else if (r < 0) { v->phase = 1.0f; break; }        // underrun: hold the last sample
                }
                if (!v->active) break;
                ph = v->phase; s0l = v->s0[0]; s0r = v->s0[1]; s1l = v->s1[0]; s1r = v->s1[1];
            }
            const float g = g0 + gd * (float)i;
            const float t = ph > 1.0f ? 1.0f : ph;
            if (mono) { const float s = (s0l + (s1l - s0l) * t) * g; acc[i * 2] += s; acc[i * 2 + 1] += s; }
            else { acc[i * 2] += (s0l + (s1l - s0l) * t) * g; acc[i * 2 + 1] += (s0r + (s1r - s0r) * t) * g; }
            ph += step;
        }
        if (v->active) { v->phase = ph; }');
patch('psp/engine/audio.c','    float block_ms = n * 1000.0f / OUT_RATE;
    float ag0[1024];','    float block_ms = n * 1000.0f / OUT_RATE, inv_n = 1.0f / (float)n;
    float ag0[1024];');
