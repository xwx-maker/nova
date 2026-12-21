#pragma once
static inline int gx9_supported_model(const volatile unsigned char *m){
    if(m[0]!='D'||m[1]!='C'||m[2]!='-'||m[3]!='G'||m[4]!='X')return 0;
    if(m[5]=='9')return !m[6];
    return m[5]=='7'&&m[6]=='M'&&m[7]=='K'&&m[8]=='3'&&!m[9];
}
