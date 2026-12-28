typedef struct Profile {
    float reaction;              // s from first sight to first shot
    int burstMs, pauseMs;
    float aimMargin;             // m: fire once the aim is this close to the aim point (scaled by distance)
    float turnGain;
    float engageRange, detectRange, fov;   // m, m, degrees
    float coverBelow;            // health below which a hurt bot looks for cover (before Aggression)
    float advanceStop;           // m: closer than this a bot stops walking and side-steps
    float coverHold;             // s in cover before peeking
    float strafe;                // side-step level (0 none)
    float farCrouch;             // m: beyond this a stationary shooter crouches (0 never)
} Profile;
// AltBotMod V34 difficulty table (enhanced.c kLevels), frames converted at 30 fps; ranges trimmed for Hardline's
// smaller urban maps (V34's elite 300 / 350 m was for Caspian Border).
static const Profile kProfiles[5] = {
    /* easy    */ { 0.80f, 270, 530, 0.30f, 1.5f,  60,  70,  60, 55, 15, 6.0f, 0.0f,  0 },
    /* normal  */ { 0.50f, 400, 330, 0.35f, 2.0f, 110, 140, 100, 40, 15, 6.0f, 0.4f,  0 },
    /* hard    */ { 0.30f, 470, 200, 0.40f, 3.0f, 150, 190, 130, 30, 12, 4.0f, 0.6f, 35 },   // (2026-10-23: engage / detect / fov widened - the tester)
    /* veteran */ { 0.15f, 600, 130, 0.42f, 4.0f, 150, 170, 130, 20, 10, 3.0f, 0.8f, 28 },
    /* elite   */ { 0.05f, 870,  70, 0.45f, 6.0f, 180, 200, 170, 10,  8, 2.0f, 1.0f, 22 },
};
enum { STYLE_UNIFORM, STYLE_CAUTIOUS, STYLE_ASSAULT, STYLE_SUPPORT, STYLE_MOBILE };
static const char *styleName[]={"Uniform","Cautious","Assault","Support","Mobile"};
typedef struct BotSkill {
    Profile profile;
    unsigned identity;
    int style, level, varied, flankDelay;
} BotSkill;
static BotSkill skills[MAX_BOTS];

// Mix the displayed name only. Addresses, team swaps, deaths and tick order
// must not change the same bot's style. Unnamed slots get a stable fallback.
static unsigned style_identity(const char *name,int slot)
{
    unsigned x=2166136261u;
    if (!name || !*name) x^=1u+slot;
    else for (int j=0;j<31 && name[j];j++) x=(x^(unsigned char)name[j])*16777619u;
    x^=x>>16; x*=0x7feb352du; x^=x>>15;
    return x?x:1;
}

static void skill_update(int i,const char *name,int level,int varied)
{
    BotSkill *s=&skills[i];
    unsigned x=style_identity(name,i);
    if (s->identity==x && s->level==level && s->varied==varied) return;
    s->identity=x; s->level=level; s->varied=varied;
    s->style=varied?1+(int)(x%4):STYLE_UNIFORM;
    s->profile=kProfiles[level];
    s->flankDelay=900;
    if (!varied) return;
    Profile *p=&s->profile;
    float tempo=((int)((x>>8)%201)-100)*.001f;
    float pace=1+tempo, burst=1, pause=1, stride=1;
    switch (s->style) {
    case STYLE_CAUTIOUS:
        pace+=.06f; burst=.90f; pause=1.1f;
        p->advanceStop+=2; p->coverBelow+=7; p->coverHold*=1.15f;
        s->flankDelay=1550; break;
    case STYLE_ASSAULT:
        pace-=.06f; pause=.9f; stride=1.08f;
        p->advanceStop-=2; p->coverBelow-=4; p->coverHold*=.85f;
        s->flankDelay=720; break;
    case STYLE_SUPPORT:
        burst=1.15f; stride=.86f;
        p->advanceStop+=3; p->coverBelow+=3;
        s->flankDelay=1800; break;
    case STYLE_MOBILE:
        stride=1.20f; burst=.88f;
        p->advanceStop-=1; p->coverHold*=.90f;
        s->flankDelay=560; break;
    }
    p->reaction*=pace;
    p->burstMs=(int)(p->burstMs*burst+.5f);
    p->pauseMs=(int)(p->pauseMs*pause+.5f);
    p->strafe*=stride;
    if (p->strafe>1) p->strafe=1;
    p->turnGain*=1-tempo*.65f;
}

static const Profile *bot_skill(int i)
{
    return &skills[i].profile;
}
