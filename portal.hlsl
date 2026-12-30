// Transparent premultiplied overlay above the live DWM preview.
cbuffer Scene : register(b0) {
    float2 center, radii;
    float seconds, reveal, pulse, travel;
    float strength; float2 ball; float ballSize;
    float2 tail; float impact; float coverage;
    float2 aim; float aimRadius; float pad;
}
Texture2D rim : register(t0);
Texture2D pool : register(t1);

SamplerState linearBorder : register(s0);

float4 vs(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1);
}
float2 twist(float2 p, float angle) {
    float c = cos(angle), s = sin(angle);
    return float2(p.x*c - p.y*s, p.x*s + p.y*c);
}
float4 over(float4 front, float4 back) {
    return front + back * (1 - front.a);
}
float4 tint(float3 color, float a) { return float4(color*a, a); }

float smoothLine(float d, float width) {return 1-smoothstep(width-.7,width+.7,abs(d));}

float4 energyBall(float2 xy) {
    float2 v=(xy-ball)/ballSize;
    float r=length(v);
    float2 axis=tail/ballSize;
    float f=saturate(dot(v,axis)/max(.01,dot(axis,axis)));
    float crossDist=length(v-axis*f);
    float trail=exp(-crossDist*1.8/(1.15-f))*pow(1-f,1.3);
    float4 layer=tint(float3(.17,1,.04),saturate(trail*1.85+.55*exp(-1.45*r)));
    float3 lime=float3(.46,1,.01);
    layer=over(tint(lime,exp(-.63*r*r)),layer);
    layer=over(tint(float3(.92,1,.57),smoothstep(.15,.97,trail)),layer);
    float ang=atan2(v.y,v.x+.00001);
    float edge=r+.055*sin(5*ang-22*seconds)+.025*cos(9*ang+seconds*20);
    float3 core=lerp(float3(.96,1,.69),float3(.16,.92,.005),smoothstep(.2,1,edge));
    core+=.28*sin(5*ang+10*r-15*seconds)*float3(.8,.18,.24)*r;
    core+=.32*(1-smoothstep(.02,.1,abs(edge-.77)));
    core+=.7*(1-smoothstep(.07,.21,length(v-float2(-.25,-.34))));
    layer=over(tint(saturate(core),1-smoothstep(.94,1.03,edge)),layer);
    float spark=smoothLine(crossDist-.85-.28*sin(f*13+seconds*13),.12);
    return over(tint(float3(.8,1,.45),.6*spark*(1-f)*smoothstep(.12,.25,f)),layer);
}

// A ray down a tube crosses successive curved bands. Inverse radius is depth:
// edges pass the viewer first while the distant opening stays in sight.
float4 passage(float2 dir,float r,float a,float t,float outer,float inner) {
    float z=1/max(.19,r);
    float phase=2.4*t*t+1.8*t;
    float theta=a+.55*z+1.7*t;
    float wave=sin(theta*6+z*4.5+phase*2)*.34+.16*cos(11*theta-z*5);
    float depth=(z+phase)*4.55+wave;
    float ribs=pow(saturate(.5+.5*sin(depth)),5);
    float2 sampleDir=twist(dir,1.15*z+phase*.73+wave*.24);
    float2 uv=.5+sampleDir*(.288+.111*sin(depth*.75)+.048*wave);
    float3 paint=pool.SampleLevel(linearBorder,uv,0).rgb;
    float3 color=lerp(float3(.002,.06,.042),paint,.30+.44*ribs);
    color+=float3(.19,.55,.055)*ribs;
    // White-green flecks lengthen as the viewer accelerates.
    float sector=(a+3.14159265)*27.05634;
    float seed=frac(sin(floor(sector)*94.371)*4397.284);
    float streak=(1-smoothstep(.025,.16,abs(frac(sector)-.5)))*
                 smoothstep(.75,.98,sin(z*3.7+phase*8+seed*91));
    color+=float3(.7,.98,.34)*streak*(.45+seed*.6);
    float lip=exp(-abs(r-inner)*6.2);
    color+=lip*float3(.23,.54,.09);
    float mask=smoothstep(inner-.09,inner+.035,r)*(1-smoothstep(.97,1.025,r/outer));
    return tint(saturate(color),mask);
}

float4 ps(float4 pos : SV_Position) : SV_Target {
    if(aimRadius>0) {
        float2 v=pos.xy-aim;
        float r=length(v);
        if(r>aimRadius+9)return 0;
        float d=r-aimRadius;
        float gaps=smoothstep(1.2,3,min(abs(v.x),abs(v.y)));
        float4 reticle=tint(float3(.03,.13,.015),.66*smoothLine(d,2.6)*gaps);
        return over(tint(float3(.68,1,.1),smoothLine(d,1.2)*gaps),reticle);
    }
    if(ballSize>0) {
        if(length(pos.xy-ball)>length(tail)+ballSize*5)return 0;
        return energyBall(pos.xy);
    }
    if(strength<=0)return 0;
    float2 p = (pos.xy-center)/max(radii,float2(1,1));
    float r = length(p);
    if(r>1.15 && travel==0 && impact==0) return 0;
    float t = seconds;
    float a = atan2(p.y, p.x + 0.00001);
    float curl = .011*sin(7*a-t*2.4) + .008*sin(13*a+2*t) + .003*sin(28*a-t*4);
    float d = r - 1 + curl;
    float2 dir = p / max(r,.00001);
    float4 layer = 0;
    if (travel>0) {
        float u=smoothstep(.02,.54,travel);
        float outer=lerp(1,coverage,u*u);
        float inner=lerp(.95,.56,u)+coverage*pow(smoothstep(.57,1,travel),1.45);
        float zoom=smoothstep(.01,.22,travel);
        if(r<outer*1.14) {
            layer=passage(dir,r,a,travel,outer,inner)*zoom;
            float band=(r-outer)/max(1,.6*outer)+curl;
            if(abs(band)<.17) {
                float2 uv=.5+(.40+band*.85)*twist(dir,t*.27+travel*2.4);
                float4 lip=rim.SampleLevel(linearBorder,uv,0);
                layer=over(lip*(1-smoothstep(.123,.166,abs(band))),layer);
            }
            layer=over(tint(float3(.56,1,.1),.5*exp(-abs(band)*14)),layer);
        }
        return layer*(1-smoothstep(.87,1,travel));
    }

    // The surface briefly closes on a dial change, then opens from its center.
    float opening = reveal*(1-pulse*.87);
    float fluid = smoothstep(opening-.13,opening+.04,r+.018*sin(9*a+t*4));
    if (r<1.04 && fluid>.001) {
        float2 uv = .5+.452*twist(p,t*.55+1.8*fluid*(1-r)+pulse*.68);
        float4 swirl = pool.SampleLevel(linearBorder,uv,0);
        layer = over(swirl*fluid,layer);
    }
    float halo = exp(-abs(d)*8)*(.48+.16*pulse);
    layer = over(tint(float3(.26,1,.04),halo),layer);
    if (abs(d)<.169) {
        float k = .40 + d*.85;
        float2 uv = .5 + k*twist(dir,t*.27+.19*sin(4*a+t)*d+travel*1.25);
        float4 paint = rim.SampleLevel(linearBorder,uv,0);
        paint *= 1-smoothstep(.122,.16,abs(d));
        layer = over(paint,layer);
    }
    float shine = (.48+.23*sin(6*a+4*t))*exp(-abs(d+.068)*42);
    layer = over(tint(float3(.83,1,.52),shine),layer);
    layer*=strength*(1-smoothstep(1.045,1.107,r));
    if(impact>0) {
        float2 offset=pos.xy-center;
        float f=1-impact;
        float rad=length(offset)/(18+140*f);
        float burst=exp(-.66*rad*rad)*impact;
        float splash=pow(abs(cos(8*a+sin(a*13)*2.7)),18)*saturate(1-rad*.68);
        float wave=exp(-abs(rad-1)*14);
        layer=over(tint(float3(.84,1,.37),saturate(burst+impact*(.65*wave+splash))),layer);
    }
    return layer;
}
