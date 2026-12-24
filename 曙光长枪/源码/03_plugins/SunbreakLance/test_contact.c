#include <assert.h>
#include <math.h>
#include "contact.inc"
int main(void) {
    float v[4] = {11,22,33,1}, out[4];
    struct PartPose a = {{10,20,30},{1,0,0},2}, b = {{17,18,19},{0,1,0},2};
    follow_point(out,v,&a,&b);
    assert(out[0]==15 && out[1]==19 && out[2]==22 && out[3]==1);
    for(int i=-179;i<180;i++){
        float x=cosf(i*.017453293f),y=sinf(i*.017453293f);
        b.axis[0]=x;b.axis[1]=y;
        follow_point(out,v,&a,&b);
        assert(fabsf(out[0]-17-x+2*y)<.003f && fabsf(out[1]-18-y-2*x)<.003f);
    }
    b.axis[0]=b.axis[1]=0;
    follow_point(out,v,&a,&b);
    assert(out[0]==18 && out[1]==20 && out[2]==22);
    a.axis[0]=0;
    b.axis[0]=1;
    follow_point(out,v,&a,&b);
    assert(out[0]==18 && out[1]==20 && out[2]==22);
    b.axis[0]=0;
    follow_point(out,v,&a,&b);
    assert(out[0]==18 && out[1]==20 && out[2]==22);
    return 0;
}