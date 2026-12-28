#include <stdio.h>
#include <assert.h>
#include <string.h>
#define MAX_BOTS 64
#include "bot_skill.inc"
int main(void)
{
    char names[63][32];
    for(int i=0;i<63;i++) snprintf(names[i],32,"Crew member %d",i);
    for(int level=0;level<5;level++) {
        int counts[5]={0};
        BotSkill original[63];
        const Profile *base=kProfiles+level;
        for(int i=0;i<63;i++) {
            skill_update(i,names[i],level,1);
            original[i]=skills[i];
            counts[skills[i].style]++;
            const Profile *p=bot_skill(i);
            assert(p->detectRange==base->detectRange && p->engageRange==base->engageRange);
            assert(p->fov==base->fov && p->aimMargin==base->aimMargin);
            assert(p->reaction>=base->reaction*.83f && p->reaction<=base->reaction*1.17f);
            assert(p->strafe<=1 && p->strafe>=0 && p->coverBelow>0);
            assert(p->burstMs>=base->burstMs*.87f && p->burstMs<=base->burstMs*1.16f);
            if (skills[i].style==STYLE_MOBILE) assert(skills[i].flankDelay<900);
            if (skills[i].style==STYLE_SUPPORT) assert(skills[i].flankDelay>900);
        }
        for (int k=1;k<=4;k++) assert(counts[k]>5);
        for (int i=62;i>=0;i--) {
            int j=(i+4)%63;
            skill_update(j,names[i],level,1);
            assert(!memcmp(&original[i],&skills[j],sizeof(BotSkill)));
            skill_update(j,names[i],level,0);
            assert(!memcmp(base,bot_skill(j),sizeof *base) && !skills[j].style && skills[j].flankDelay==900);
        }
        if (!level) for (int k=1;k<=4;k++) printf("%s %d ",styleName[k],counts[k]);
    }
    assert(style_identity(NULL,2)==style_identity("",2));
    assert(style_identity("",2)!=style_identity("",1));
    puts("\nBot identity, skill bounds, roster changes and uniform mode passed on 5 difficulties");
    return 0;
}
