// Scan the player's drawings. The route files are inputs only.
#include <assert.h>
#include <windows.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
static float dist2d(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static float wrap_pi(float a){return atan2f(sinf(a),cosf(a));}
#include "nav.h"
#include "drive_control.inc"
#include "drive_arc.inc"
static int checks;
static int clearance(const float *a,const float *b,float width,int deck)
{
    checks++;assert(deck);return width<1.85f;
}
int main(int argc,char **argv){
    int routes=0,seen[3]={0},tested=0,reviewed=0;
    DriveShape cars[]={drive_shape("MOTORCYCLE"),drive_shape("SEDAN"),drive_shape("TANKER")};
    for(int i=1;i<argc;i++){
        FILE *f=fopen(argv[i],"r");assert(f);
        static char line[256*1024];static float pts[10000][3];
        int lineNo=0;
        while(fgets(line,sizeof line,f)){
            lineNo++;
            if(strncmp(line,"route ",6))continue;
            routes++;
            int n,offset;
            assert(sscanf(line,"route %*f %*f %*f %*f %*f %*f %d%n",&n,&offset)==1 && n>1 && n<=10000);
            for(int j=0;j<n;j++){
                int used;assert(sscanf(line+offset,"%f%f%f%n",pts[j],pts[j]+1,pts[j]+2,&used)==3);offset+=used;
            }
            int flagged[3]={0};
            for(int j=1;j<n-1;j++){
                float *a=pts[j-1],*b=pts[j],*c=pts[j+1];
                if(dist2d(a,b)<2 || dist2d(b,c)<2)continue;
                tested++;
                for(int k=0;k<3;k++){
                    int sharp=turn_too_tight(cars[k],a,b,c);
                    assert(sharp==turn_too_tight(cars[k],c,b,a));
                    flagged[k]|=sharp;
                    if(k)assert(!turn_too_tight(cars[k-1],a,b,c) || sharp);
                    float yaw=atan2f(b[0]-a[0],b[2]-a[2]);
                    LocalArc out;checks=0;
                    int ok=pick_arc(a,yaw,cars[k],9,c,0,clearance,&out);
                    assert(checks<=4 && (!ok || (k!=2 && fabsf(out.steer)<=1 && dist2d(out.end,c)<dist2d(a,c))));
                }
            }
            if((strstr(argv[i],"xp3_highway.vroutes") && lineNo==16) ||
               (strstr(argv[i],"mp_offshore.vroutes") && lineNo==6)){
                assert(flagged[1] && flagged[2]);reviewed++;
            }
            for(int k=0;k<3;k++)seen[k]+=flagged[k];
        }
        fclose(f);
    }
    printf("%d drawings, %d corners both directions. Lines requiring turn checks: bike %d, sedan %d, tanker %d. Audit examples %d\n",routes,tested,seen[0],seen[1],seen[2],reviewed);
    return !(tested && routes);
}
