// Run actual per-frame dispatch and Sunbreak tracks against a mock GU actor.
#include <stdbool.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
static unsigned char memory[0x10000];
static int drains, rolls;
static bool sprint, menu;
#include "mock_plugin.c"
void forge_log(int level, const char *fmt, ...) {}
bool forge_graphics_isMenuOpen(void) { return menu; }
static Word collision(Word a,Word b,Word c,Word d) { return 0; }
static void tick(void) {
    update_before_ground_collision(local_hunter,0,0,0);
    update_medicine(local_hunter);
}
static struct FieldTrackValue identity(struct FieldTrackCursor *c,float f) {
    return (struct FieldTrackValue){{0,0,0,1}};
}
static float arm, chest;
static Word inspect_pose(Word a,Word b,Word c,Word d) {
    float upper[4];
    Word hip=FIELD(Word,0x7800,0), spine=FIELD(Word,0x7800,FIELD_JOINT_CACHE_SIZE);
    Word hand=FIELD(Word,0x7800,5*FIELD_JOINT_CACHE_SIZE);
    arm=hand>=0x9000 ? FIELD(struct FieldSlopeRow,hand,0).value.axes[1] : 0;
    struct FieldTrackValue q=spine>=0x9000 ? FIELD(struct FieldSlopeRow,spine,0).value : identity(NULL,0);
    drink_quat_mul(upper,FIELD(struct FieldSlopeRow,hip,0).value.axes,q.axes);
    chest=fabsf(upper[3]);
    return 0;
}

static void test_throw(Word a) {
    // Walking shoulder rotated 60 degrees. GU binds an identity pose before the throw.
    FIELD(Word,a,FIELD_SKELETON_CACHE)=0x7800;
    FIELD(Word,a,0xf04)=0x8100;
    FIELD(Word,0x8100,0x64)=0x8200;
    FIELD(uint16_t,0x8200,6)=1;
    FIELD(Word,0x8200,8)=0x8300;
    FIELD(Word,0x8300,0)=0x8400;
    FIELD(Word,0x8300,4)=3;
    unsigned joints[]={0,1,5};
    for (unsigned i=0;i<3;i++){
        FIELD(Word,0x7800,joints[i]*FIELD_JOINT_CACHE_SIZE)=0x8400+36*i;
        FIELD(Word,0x8400,36*i)=joints[i]<<24;
    }
    sample_field_track=identity;
    unsigned shoulder=0x6000+5*DRINK_JOINT_SIZE+DRINK_JOINT_ROTATION;
    FIELD(float,shoulder,4)=.5f;
    FIELD(float,shoulder,12)=.8660254f;
    FIELD(uint16_t,a,ACTION_GROUP)=2;
    FIELD(uint16_t,a,ACTION_NO)=FIELD_DASH_ACTION;
    FIELD(float,a,MAIN_FRAME)=21;
    sprint=true; tick();
    FIELD(float,shoulder,4)=0;
    FIELD(float,shoulder,12)=1;
    FIELD(uint16_t,a,ACTION_GROUP)=1;
    FIELD(uint16_t,a,ACTION_NO)=15;
    FIELD(uint16_t,a,MEDICINE_ITEM)=71;
    tick();
    float last=.5f;
    for (int i=0;i<8;i++){
        evaluate_drink_pose(inspect_pose,a,0,0,0);
        assert(FIELD(Word,0x7800,5*FIELD_JOINT_CACHE_SIZE)==0x8448);
        assert(arm<=last+.001f && arm>=last-.16f);
        if (i==0) assert(arm>.43f);
        if (i>=6) assert(fabsf(arm)<.001f && chest>.9999f);
        last=arm;
        tick();
    }
    puts("PASS: throw shoulder continuity, spine compensation, cursor restoration");
}

static Word sound(Word m,Word a,Word r,Word t,Word u,Word p,Word b) { return 7; }
static void test_powder(Word a) {
    native_medicine_sound=sound;
    medicine.actor=a;
    medicine.area=5;
    medicine.drink_pose=true;
    FIELD(uint16_t,a,ACTION_GROUP)=1;
    FIELD(uint16_t,a,ACTION_NO)=MEDICINE_START;
    FIELD(uint16_t,a,MAIN_MOTION)=MEDICINE_RAISE_MOTION;
    unsigned ids[]={31,32,1725,1726};
    for(unsigned i=0;i<4;i++){
        medicine.dose=medicine_dose(ids[i]);
        assert(medicine.dose && medicine.dose->sprinkle);
        assert(queue_medicine_sound(1,a,0x19,3,0,0,-1)==1);
        FIELD(uint16_t,a,MAIN_MOTION)=MEDICINE_USE_MOTION;
        assert(queue_medicine_sound(1,a,0x19,3,0,0,-1)==1);
        FIELD(uint16_t,a,MAIN_MOTION)=MEDICINE_RAISE_MOTION;
        assert(queue_medicine_sound(1,a,0x20,3,0,0,-1)==7);
        assert(queue_medicine_sound(1,a+1,0x19,3,0,0,-1)==7);
    }
    medicine.actor=0;
    medicine.drink_pose=false;
    medicine.dose=NULL;
    FIELD(uint16_t,a,MAIN_MOTION)=0;
}

static int charges, exits;
static bool fast;
static void prepare(Word a) {
    FIELD(uint8_t,a,5)=1;
    FIELD(float,a,0x14b0)=fast?2.f:1.f;
}
static Word place(Word a,Word mode) {
    assert(!mode && !FIELD(uint8_t,a,5));
    prepare(a);
    FIELD(Word,a,12968)=0xa000;
    charges++;
    return 1;
}
static Word leave(Word a,Word b,Word c,Word d,Word e) {
    assert(!b && c==10 && !d && !e);
    FIELD(uint16_t,a,ACTION_NO)=0;
    exits++;
    return 1;
}
static Word deploy(Word obj) {
    FIELD(float,obj,4984)+=FIELD(float,obj,0x1c);
    return 1;
}
static Word inspect_placement(Word a,Word b,Word c,Word d) {
    assert(FIELD(Word,0x7800,0)==0x9000);
    for(unsigned k=0;k<4;k++)
        assert(fabsf(FIELD(struct FieldSlopeRow,0x9000,0).value.axes[k]-
                     drink_put_trap_keys[84].track[0][k])<.001f);
    return 1;
}

static void test_placement(Word a) {
    native_trap_start=prepare;
    native_trap_set=place;
    native_trap_update=deploy;
    native_medicine_finish=leave;
    FIELD(Word,a,0xf04+4*7)=0x8100;
    FIELD(uint16_t,0x8200,6)=256;
    FIELD(Word,0x8200,8+4*(2010&255))=0x8300;
    FIELD(uint16_t,a,MAIN_MOTION)=2010;
    drink_boundary.age=10;
    unsigned ids[]={83,84,1721,1727};
    for(unsigned i=0;i<16;i++){
        fast=i&1;
        unsigned step=(i&2)?2:1;
        FIELD(float,a,0x1c)=step;
        FIELD(uint16_t,a,MEDICINE_ITEM)=ids[i/4];
        FIELD(uint16_t,a,ACTION_NO)=79;
        FIELD(uint8_t,a,5)=0;
        charges=exits=0;
        trap_start(a);
        assert(FIELD(float,a,0x14b0)==1);
        for(unsigned f=0;f<84;f+=step){
            assert(is_action(a,1,79) && trap_pose.frame==f);
            trap_start(a);
        }
        assert(is_action(a,1,80) && !charges);
        trap_set(a,0);
        assert(FIELD(float,a,0x14b0)==1);
        assert(evaluate_drink_pose(inspect_placement,a,0,0,0)==1);
        assert(FIELD(Word,0x7800,0)==0x8400);
        for(unsigned f=84;f<160;f+=step){
            assert(is_action(a,1,80) && trap_pose.frame==f);
            trap_set(a,0);
        }
        assert(charges==1 && exits==1 && !owns_trap_pose(a));
        Word obj=0xa000;
        FIELD(float,obj,0x1c)=step;
        for(unsigned phase=0;phase<=3;phase++){
            FIELD(uint8_t,obj,4)=phase;
            FIELD(float,obj,4984)=0;
            trap_update(obj);
            assert(FIELD(float,obj,4984)==step*((fast && (phase==1 || phase==2))?2:1));
        }
    }
    FIELD(float,a,0x1c)=1;
    FIELD(uint16_t,a,ACTION_NO)=79;
    FIELD(uint8_t,a,5)=0;
    trap_start(a);
    FIELD(uint16_t,a,ACTION_NO)=6;
    tick();
    assert(!owns_trap_pose(a) && !trap_pose.actor);
    FIELD(uint16_t,a,ACTION_NO)=79;
    FIELD(uint8_t,a,PHYSICS_MODE)=2;
    FIELD(uint8_t,a,5)=0;
    trap_start(a);
    assert(!trap_pose.actor);
    FIELD(uint8_t,a,PHYSICS_MODE)=0;
    FIELD(uint16_t,a,MAIN_MOTION)=0;
    FIELD(uint8_t,a,5)=0;
    FIELD(uint16_t,a,ACTION_NO)=0;
    puts("PASS: trap 84/160, 30/60, charge once, skill only on deployment, interruption, air");
}

// GU 0x950f50 blends the already evaluated joints with the previous motion.
static unsigned first_leg;
static float shown_leg[4];
static Word mock_final_blend(Word a) {
    Word table=FIELD(Word,a,0xf00);
    assert(FIELD(Word,table,8*64)==0); // shoulder keeps its ordinary transition
    assert(FIELD(Word,table,7*64)==1); // secondary layer is untouched
    if(FIELD(Word,table,first_leg*64)==0)
        drink_blend(shown_leg,shown_leg,drink_run_keys[43].track[2],FIELD(float,a,0x510),true);
    return 17;
}

static Word inspect_stride(Word a,Word frame,Word c,Word d) {
    Word leg=FIELD(Word,0x7800,first_leg*FIELD_JOINT_CACHE_SIZE);
    for(unsigned i=19;i<FIELD(Word,a,FIELD_SKELETON_JOINTS);i++)assert(FIELD(Word,0x7800,i*FIELD_JOINT_CACHE_SIZE)==0x8400);
    assert(leg==0x9000+14*36);
    for(unsigned k=0;k<4;k++) shown_leg[k]=FIELD(struct FieldSlopeRow,leg,0).value.axes[k];
    for(unsigned k=0;k<4;k++)
        assert(fabsf(FIELD(struct FieldSlopeRow,leg,0).value.axes[k]-
                     drink_run_keys[frame].track[2][k])<.001f);
    return 1;
}
static void test_stride(Word a, bool golden) {
    FIELD(Word,a,0xf04+2*4)=0x8100;
    FIELD(Word,0x8200,8+6*4)=0x8300;
    // Live mask 0x7f covers pelvis + legs. Test a right-leg-first layout.
    FIELD(Word,a,0x498)=0x8800;
    FIELD(Word,0x8300,4)=9;
    FIELD(Word,0x7800,7*FIELD_JOINT_CACHE_SIZE)=0x8400+36;
    FIELD(Word,0x7800,8*FIELD_JOINT_CACHE_SIZE)=0x8400+72;
    unsigned slots[]={4,5,6,1,2,3};
    if(golden){
        const unsigned char map[]={0,7,8,17,18,9,10,11,12,13,14,15,16,255,1,2,3,4,5,6,19,20,21};
        for(unsigned i=0;i<sizeof map;i++)FIELD(uint8_t,0x8800,i)=map[i];
        FIELD(Word,a,FIELD_SKELETON_JOINTS)=22;
        assert(drink_has_skeleton(a));
        FIELD(uint8_t,0x8800,3)=22;
        assert(!drink_has_skeleton(a));
        FIELD(uint8_t,0x8800,3)=17;
        for(unsigned i=0;i<6;i++)slots[i]=map[14+i];
        for(unsigned i=19;i<22;i++)FIELD(Word,0x7800,i*FIELD_JOINT_CACHE_SIZE)=0x8400;
    }
    first_leg=slots[0];
    for(unsigned j=0;j<6;j++){
        FIELD(uint8_t,0x8800,14+j)=slots[j];
        FIELD(Word,0x7800,slots[j]*FIELD_JOINT_CACHE_SIZE)=0x8400+36*(3+j);
        FIELD(Word,0x8400,36*(3+j))=(14+j)<<24;
    }
    unsigned actions[]={15,86,85,85,85,85}, ids[]={71,49,10,31,303,304};
    single_drink_ready=true;
    for(unsigned i=0;i<sizeof ids/sizeof *ids;i++) for(unsigned step=1;step<=2;step++) {
        sprint=true;
        FIELD(float,a,0x1c)=step;
        FIELD(uint16_t,a,ACTION_GROUP)=2;
        FIELD(uint16_t,a,ACTION_NO)=FIELD_DASH_ACTION;
        FIELD(float,a,MAIN_FRAME)=18;
        FIELD(float,a,0x1008)=100;
        FIELD(float,a,0x48)=100+4*step;
        // GU F18, but the visible legs correspond to the other half of the run.
        for(unsigned j=0;j<6;j++) for(unsigned k=0;k<4;k++)
            FIELD(float,0x6000+slots[j]*DRINK_JOINT_SIZE,DRINK_JOINT_ROTATION+4*k)=
                drink_run_keys[43].track[2+j][k];
        tick();
        FIELD(uint16_t,a,ACTION_GROUP)=1;
        FIELD(uint16_t,a,ACTION_NO)=actions[i];
        FIELD(uint16_t,a,MEDICINE_ITEM)=ids[i];
        FIELD(uint16_t,a,MAIN_MOTION)=actions[i]==85?MEDICINE_RAISE_MOTION:0;
        FIELD(float,a,MAIN_FRAME)=0;
        FIELD(float,a,0x1008)=100;
        FIELD(float,a,0x48)=100+3*step;
        tick();
        fprintf(stderr,"stride id=%u step=%u gait=%u frame=%.1f\n",ids[i],step,drink_gait.gait,drink_gait.frame);
        assert(drink_gait.gait==DRINK_RUN && drink_gait.frame==43+step);
        FIELD(Word,a,0xf00)=0xb000;
        FIELD(Word,0xb000,7*64)=1;
        FIELD(float,a,0x510)=1.f;
        assert(evaluate_drink_pose(inspect_stride,a,43+step,0,0)==1);
        assert(stride_joints==0x7f);
        native_final_blend=mock_final_blend;
        assert(final_item_blend(a)==17);
        assert(stride_blend_logged);
        assert(FIELD(Word,0xb000,first_leg*64)==0 && FIELD(float,a,0x510)==1.f);
        for(unsigned k=0;k<4;k++)
            assert(fabsf(shown_leg[k]-drink_run_keys[43+step].track[2][k])<.001f);
        assert(FIELD(Word,0x7800,first_leg*FIELD_JOINT_CACHE_SIZE)==0x8400+36*3);
        assert(fabsf(FIELD(float,a,0x48)-(100+4*step))<1.2f);
        float leg[4];
        sample_drink_gait_pose(leg,2);
        for(unsigned k=0;k<4;k++) assert(fabsf(leg[k]-drink_run_keys[43+step].track[2][k])<.001f);
        assert(drink_boundary.actor==a && drink_boundary.drinking);
        if(ids[i]==303 || ids[i]==304) {
            assert(medicine.seed_pose_logged && medicine.rate==1.f && !medicine.unneeded);
            struct FieldSlopeRow rows[DRINK_POSE_TRACKS]={0};
            for(unsigned end=0;end<2;end++) {
                medicine.sip_started=end;
                medicine.raise_elapsed=medicine.elapsed=35;
                build_drink_pose(a,rows);
                const struct DrinkPose *clip=end?drink_take_finish_keys:drink_take_start_keys;
                for(unsigned j=3;j<DRINK_FIRST_LEG;j++) for(unsigned k=0;k<4;k++)
                    assert(fabsf(rows[j].value.axes[k]-clip[35].track[j][k])<.001f);
            }
        }
    }
    assert(!stride_joints);
    stride_joints=1u<<4;
    FIELD(uint16_t,a,ACTION_NO)=6;
    assert(final_item_blend(a)==17 && !stride_joints);
    for(unsigned k=0;k<4;k++) assert(fabsf(shown_leg[k]-drink_run_keys[43].track[2][k])<.001f);
    puts("PASS: final GU blend, layer isolation, cursor restoration, interrupt fallback");
    puts("PASS: opposite phase at sprint entry, food, throw, potion and powder at 30/60");
}

static void test_joint_map(Word a) {
    float stride[DRINK_SLOT_COUNT][2][4]={0};
    unsigned layouts[][6]={{1,2,3,4,5,6},{4,5,6,1,2,3},{13,14,15,16,17,18}};
    const struct DrinkGaitClip *clips[]={&drink_gaits[DRINK_RUN],&drink_gaits[DRINK_WALK]};
    Word map=FIELD(Word,a,DRINK_JOINT_MAP);
    for(unsigned m=0;m<3;m++) for(unsigned i=0;i<2;i++) {
        const struct DrinkGaitClip *clip=clips[i];
        for(unsigned f=0;f<clip->end;f++){
            for(unsigned j=0;j<6;j++){
                unsigned slot=layouts[m][j];
                FIELD(uint8_t,map,14+j)=slot;
                for(unsigned k=0;k<4;k++) stride[slot][0][k]=clip->pose[f].track[2+j][k];
            }
            assert(stride_phase(a,clip,99,stride)==f);
        }
    }
    FIELD(uint8_t,map,14)=14;
    assert(stride_phase(a,clips[0],7,stride)==7);
    FIELD(uint8_t,map,14)=255;
    assert(stride_phase(a,clips[0],7,stride)==7);
    FIELD(Word,a,DRINK_JOINT_MAP)=0;
    assert(stride_phase(a,clips[0],7,stride)==7);
    puts("PASS: walk and run cycles, both leg orders, legacy slots, invalid map fallback");
}

static Word inspect_body(Word a,Word mask,Word c,Word d) {
    for(unsigned j=0;j<FIELD(Word,a,FIELD_SKELETON_JOINTS);j++){
        Word row=FIELD(Word,0x7800,j*FIELD_JOINT_CACHE_SIZE);
        if(mask & (1u<<j))assert(row>=0x9000 && row<0x9000+20*36);
        else assert(row==0x8400);
    }
    return 1;
}

static void test_chest_layouts(Word a) {
    static const struct { unsigned n,mask,models; unsigned char map[20]; } layouts[]={
#include "test_bodies.h"
    };
    unsigned models=0;
    FIELD(Word,0x8300,4)=19;
    FIELD(uint16_t,a,ACTION_GROUP)=1;
    FIELD(uint16_t,a,ACTION_NO)=MEDICINE_START;
    FIELD(uint16_t,a,MAIN_MOTION)=MEDICINE_RAISE_MOTION;
    medicine.actor=a;
    medicine.area=FIELD(uint8_t,a,ROLL_AREA);
    medicine.item=10;
    medicine.dose=medicine_dose(10);
    medicine.drink_pose=true;
    stride_sampled=false;
    drink_boundary.actor=0;
    FIELD(Word,a,DRINK_JOINT_MAP)=0x8800;
    for(unsigned k=0;k<sizeof layouts/sizeof *layouts;k++){
        FIELD(Word,a,FIELD_SKELETON_JOINTS)=layouts[k].n;
        for(unsigned j=0;j<20;j++)FIELD(uint8_t,0x8800,j)=layouts[k].map[j];
        assert(drink_has_skeleton(a));
        assert(drink_body_mask(a)==layouts[k].mask);
        float pose[DRINK_SLOT_COUNT][2][4]={0};
        for(unsigned j=0;j<layouts[k].n;j++)
            FIELD(float,0x6000+j*DRINK_JOINT_SIZE,DRINK_JOINT_ROTATION)=j+1;
        assert(sample_drink_locals(a,pose));
        for(unsigned j=0;j<layouts[k].n;j++)
            assert(pose[j][0][0]==((layouts[k].mask & (1u<<j))?j+1:0));
        Word rows[DRINK_SLOT_COUNT];
        for(unsigned j=0;j<layouts[k].n;j++)rows[j]=0x8400;
        for(unsigned t=0;t<DRINK_POSE_TRACKS;t++){
            if(t==DRINK_PELVIS_POSITION)continue;
            Word row=0x8400+36*(t?t-1:0);
            FIELD(Word,row,0)=drink_track_ids[t]<<8;
            rows[layouts[k].map[drink_track_ids[t]>>16]]=row;
        }
        for(unsigned j=0;j<layouts[k].n;j++)FIELD(Word,0x7800,j*FIELD_JOINT_CACHE_SIZE)=rows[j];
        assert(evaluate_drink_pose(inspect_body,a,layouts[k].mask,0,0)==1);
        for(unsigned j=0;j<layouts[k].n;j++)assert(FIELD(Word,0x7800,j*FIELD_JOINT_CACHE_SIZE)==rows[j]);
        models+=layouts[k].models;
    }
    FIELD(uint8_t,0x8800,3)=0;
    assert(!drink_has_skeleton(a));
    FIELD(Word,a,FIELD_SKELETON_JOINTS)=33;
    assert(!drink_has_skeleton(a));
    assert(models==1079);
    puts("PASS: 1079 chest models, 45 layouts");
}

static unsigned hp;
static Word hp_delta(Word actor,Word amount,Word c,Word d) {
    hp+=amount;
    if(hp>150)hp=150;
    return 0;
}
static Word powder_total(Word manager,Word e,Word amount,Word a,Word scope){return amount;}
static void check_recovery(void) {
    native_medicine_delta=hp_delta;
    native_powder_share=powder_total;
    const unsigned ids[]={9,10,1716,1717,292};
    for(unsigned k=0;k<5;k++) {
        unsigned id=ids[k],total=k==1||k==3?50:30;
        medicine.item=id;medicine.dose=medicine_dose(id);
        assert(medicine.dose->gradual);
        for(unsigned n=0;n<3;n++) {
            unsigned amount=n==1?total+total/4:total;
            hp=n==2?147:1;
            medicine.applied=medicine.gradual=0;
            medicine.preend_start=-1;
            medicine_effect_actor=1;
            apply_medicine_delta(1,amount,0,0);
            medicine_effect_actor=0;
            if(!n)assert(hp==(total==30?16:21));
            medicine.elapsed=id==292?33:91;
            apply_gradual_recovery(1,id==292);
            unsigned partial=hp;
            if(n!=2)assert(partial<1+amount);
            apply_gradual_recovery(1,id==292);
            assert(hp==partial);
            medicine.elapsed=200;
            apply_gradual_recovery(1,id==292);
            apply_gradual_recovery(1,id==292);
            assert(hp==(n==2?150:1+amount));
        }
    }
    native_powder_hunter_check=0;
    const unsigned others[]={27,28,29,31,32,1724,1725,1726,298,297};
    for(unsigned i=0;i<sizeof others/sizeof *others;i++) {
        medicine.item=others[i];medicine.dose=medicine_dose(medicine.item);
        assert(!medicine.dose->gradual);
        hp=1;medicine.gradual=0;medicine_effect_actor=1;
        apply_medicine_delta(1,10,0,0);
        assert(hp==11&&!medicine.gradual);
        if(medicine.dose->sprinkle) {
            assert(share_life_powder(0,10,80,1,16)==80);
            assert(share_life_powder(0,10,50,1,16)==50);
        }
    }
    assert(medicine_dose(303)->take&&medicine_dose(304)->take);
    medicine_effect_actor=0;medicine.dose=0;medicine.item=0;medicine.applied=0;
    puts("PASS GU dose totals, first sip, partial progress, skill rounding, caps, powders and seed routing");
}
int main(void) {
    check_recovery();
    Word a=local_hunter=0x100;
    native_before_ground_collision=collision;
    medicine_ready=drink_pose_ready=true;
    FIELD(Word,a,FIELD_SKELETON_JOINTS)=DRINK_JOINT_COUNT;
    FIELD(Word,a,FIELD_SKELETON_CACHE)=1;
    FIELD(Word,a,DRINK_JOINT_RECORDS)=0x6000;
    for (unsigned j=0;j<DRINK_JOINT_COUNT;j++)
        FIELD(float,0x6000+j*DRINK_JOINT_SIZE,DRINK_JOINT_ROTATION+12)=1.f;
    FIELD(uint16_t,a,STICK_MAGNITUDE)=127;
    FIELD(float,a,ROLL_STAMINA)=600;
    FIELD(float,a,0x1c)=1;
    FIELD(uint8_t,a,ROLL_AREA)=5;
    test_powder(a);
    test_throw(a);
    test_placement(a);
    unsigned ids[]={71,72,73,78,1722,1723,63,64,65,66,67,68,70,74,75,76,251,317,
                    49,50,51,52,53,359,360,361,371,372};
    for (unsigned i=0;i<sizeof(ids)/sizeof(*ids);i++) {
        sprint=true;
        FIELD(uint16_t,a,ACTION_GROUP)=2;
        FIELD(uint16_t,a,ACTION_NO)=FIELD_DASH_ACTION;
        FIELD(float,a,MAIN_FRAME)=21;
        FIELD(float,a,0x1008)=96;
        FIELD(float,a,0x48)=100;
        tick();
        FIELD(uint16_t,a,ACTION_GROUP)=1;
        FIELD(uint16_t,a,ACTION_NO)=mobile_native_item(86,ids[i])?86:((ids[i]>=74 && ids[i]<=76)||ids[i]==251?16:15);
        FIELD(uint16_t,a,MEDICINE_ITEM)=ids[i];
        FIELD(float,a,0x1008)=100;
        FIELD(float,a,0x48)=103; // residual native locomotion
        drains=0;
        tick();
        printf("id=%u gait=%u phase=%.1f z=%.3f drains=%d\n",ids[i],drink_gait.gait,drink_gait.frame,FIELD(float,a,0x48),drains);
        fflush(stdout);
        assert(drink_gait.gait==DRINK_RUN && drink_gait.frame>20 && drains==1);
        assert(fabsf(FIELD(float,a,0x48)-104)<.6f);
        assert(drink_boundary.actor==a && drink_boundary.pose[15][0][3]==1.f);
        float leg[4]; sample_drink_gait_pose(leg,2);
        assert(fabsf(leg[0]-drink_run_keys[22].track[2][0])<.001f);
        FIELD(float,a,ROLL_STAMINA)=100;
        tick(); assert(drink_gait.gait==DRINK_TIRED);
        FIELD(float,a,ROLL_STAMINA)=0;
        tick(); assert(drink_gait.gait==DRINK_WALK);
        FIELD(float,a,ROLL_STAMINA)=600;
        tick(); assert(drink_gait.gait==DRINK_RUN);
        sprint=false; tick();
        assert(drink_gait.gait==DRINK_SLOW_LEFT || drink_gait.gait==DRINK_SLOW_RIGHT);
        FIELD(Word,0x5000,PAD_PRESSED)=PAD_B;
        rolls=0; menu=true; tick(); assert(!rolls);
        menu=false; FIELD(Word,0x5000,PAD_PRESSED)=0; tick();
        FIELD(Word,0x5000,PAD_PRESSED)=PAD_B; tick(); assert(rolls==1);
        FIELD(Word,0x5000,PAD_PRESSED)=0;
    }

    FIELD(uint16_t,a,ACTION_GROUP)=2;
    FIELD(uint16_t,a,ACTION_NO)=FIELD_LIGHT_WALK_ACTION;
    FIELD(float,a,MAIN_FRAME)=32;
    FIELD(float,a,0x1008)=98;
    FIELD(float,a,0x48)=100;
    sprint=false; tick();
    FIELD(uint16_t,a,ACTION_GROUP)=1;
    FIELD(uint16_t,a,ACTION_NO)=15;
    FIELD(uint16_t,a,MEDICINE_ITEM)=71;
    FIELD(float,a,0x1008)=100;
    FIELD(float,a,0x48)=101;
    drains=0; tick();
    assert(drink_gait.gait==DRINK_WALK && drink_gait.frame==33 && drains==0);
    assert(fabsf(FIELD(float,a,0x48)-102)<.4f);
    sprint=true; tick(); assert(drink_gait.gait==DRINK_RUN && drains==1);
    FIELD(uint16_t,a,ACTION_NO)=0; tick(); assert(!mobile.actor);
    FIELD(uint16_t,a,STICK_MAGNITUDE)=0;
    FIELD(uint16_t,a,ACTION_NO)=15;
    FIELD(Word,0x5000,PAD_PRESSED)=PAD_B;
    rolls=0; tick(); assert(!mobile.actor && rolls==1);
    FIELD(float,a,ROLL_STAMINA)=120; tick(); assert(rolls==1);
    FIELD(float,a,ROLL_STAMINA)=600;
    FIELD(uint8_t,a,PHYSICS_MODE)=2; tick(); assert(rolls==1);
    FIELD(uint8_t,a,PHYSICS_MODE)=0;
    FIELD(uint16_t,a,STICK_MAGNITUDE)=127;
    test_stride(a,false);
    test_stride(a,true);
    puts("PASS golden knight 741, 22 joints, accessory cursors untouched");
    test_joint_map(a);
    test_chest_layouts(a);
    puts("PASS: walking entry, walk to sprint, idle roll, low stamina and air guards");
}
